#define _POSIX_C_SOURCE 200809L

#include "gpui/scheduler.h"

#include <string.h>

#if defined(__wasm__)

extern double gpui_wasm_host_now_ms(void) __attribute__((import_module("env"), import_name("now_ms")));

typedef struct wasm_sched_task {
    uint64_t id;
    gpui_task_fn fn;
    void *arg;
    bool cancelled;
} wasm_sched_task_t;

struct gpui_scheduler {
    wasm_sched_task_t *ring;
    size_t capacity;
    size_t head;
    size_t tail;
    size_t pending;
    uint64_t next_id;
    bool shutting_down;
    gpui_scheduler_stats_t stats;
    gpui_allocator_t backing;
};

uint64_t gpui_time_now_ns(void) {
    double ms = gpui_wasm_host_now_ms();
    return ms > 0.0 ? (uint64_t)(ms * 1000000.0) : 0ULL;
}

uint64_t gpui_frame_budget_ns(uint32_t refresh_hz) {
    if (refresh_hz == 0U) { refresh_hz = 60U; }
    return 1000000000ULL / (uint64_t)refresh_hz;
}

gpui_scheduler_t *gpui_scheduler_create(uint32_t worker_threads, size_t queue_capacity_pow2, gpui_allocator_t backing) {
    (void)worker_threads;
    if (!gpui_is_power_of_two(queue_capacity_pow2) || queue_capacity_pow2 < 2U ||
        backing.alloc == nullptr || backing.free == nullptr) {
        return nullptr;
    }
    size_t rbytes = 0U;
    if (gpui_ckd_mul_size(&rbytes, queue_capacity_pow2, sizeof(wasm_sched_task_t))) {
        return nullptr;
    }
    gpui_scheduler_t *s = (gpui_scheduler_t *)backing.alloc(backing.ctx, sizeof(gpui_scheduler_t), alignof(gpui_scheduler_t));
    if (s == nullptr) { return nullptr; }
    memset(s, 0, sizeof(*s));
    s->backing = backing;
    s->capacity = queue_capacity_pow2;
    s->next_id = 1U;
    s->ring = (wasm_sched_task_t *)backing.alloc(backing.ctx, rbytes, alignof(wasm_sched_task_t));
    if (s->ring == nullptr) {
        backing.free(backing.ctx, s, sizeof(gpui_scheduler_t));
        return nullptr;
    }
    s->stats.worker_count = 1U;
    return s;
}

void gpui_scheduler_shutdown(gpui_scheduler_t *sched) {
    if (sched == nullptr) { return; }
    sched->shutting_down = true;
    sched->stats.tasks_cancelled += sched->pending;
    sched->pending = 0U;
    sched->head = sched->tail;
}

void gpui_scheduler_destroy(gpui_scheduler_t *sched) {
    if (sched == nullptr) { return; }
    gpui_scheduler_shutdown(sched);
    gpui_allocator_t b = sched->backing;
    b.free(b.ctx, sched->ring, sched->capacity * sizeof(wasm_sched_task_t));
    b.free(b.ctx, sched, sizeof(gpui_scheduler_t));
}

gpui_status_t gpui_scheduler_submit(gpui_scheduler_t *sched, gpui_task_fn fn, void *arg, gpui_task_handle_t *out_handle) {
    if (sched == nullptr || fn == nullptr) { return GPUI_ERR_INVALID_ARG; }
    if (sched->shutting_down) { return GPUI_ERR_CANCELLED; }
    if (sched->pending >= sched->capacity) { return GPUI_ERR_CAPACITY_EXCEEDED; }
    uint64_t id = sched->next_id++;
    sched->ring[sched->tail & (sched->capacity - 1U)] = (wasm_sched_task_t){id, fn, arg, false};
    sched->tail += 1U;
    sched->pending += 1U;
    sched->stats.tasks_submitted += 1U;
    if (out_handle != nullptr) { out_handle->id = id; }
    return GPUI_OK;
}

bool gpui_scheduler_cancel(gpui_scheduler_t *sched, gpui_task_handle_t handle) {
    if (sched == nullptr || handle.id == 0U) { return false; }
    for (size_t i = 0U; i < sched->pending; ++i) {
        wasm_sched_task_t *t = &sched->ring[(sched->head + i) & (sched->capacity - 1U)];
        if (t->id == handle.id && !t->cancelled) {
            t->cancelled = true;
            return true;
        }
    }
    return false;
}

gpui_status_t gpui_scheduler_wait_idle(gpui_scheduler_t *sched, uint32_t timeout_ms) {
    (void)timeout_ms;
    if (sched == nullptr) { return GPUI_ERR_INVALID_ARG; }
    if (sched->shutting_down) { return GPUI_ERR_CANCELLED; }
    while (sched->pending > 0U && !sched->shutting_down) {
        wasm_sched_task_t t = sched->ring[sched->head & (sched->capacity - 1U)];
        sched->head += 1U;
        sched->pending -= 1U;
        if (t.cancelled) {
            sched->stats.tasks_cancelled += 1U;
        } else if (t.fn != nullptr) {
            t.fn(t.arg);
            sched->stats.tasks_executed += 1U;
        }
    }
    return sched->shutting_down ? GPUI_ERR_CANCELLED : GPUI_OK;
}

gpui_scheduler_stats_t gpui_scheduler_stats(const gpui_scheduler_t *sched) {
    gpui_scheduler_stats_t empty = {0};
    return sched != nullptr ? sched->stats : empty;
}

#elif defined(_WIN32) /* Native Windows SRWLOCK + CONDITION_VARIABLE + QPC scheduler */

#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

typedef struct sched_task {
    uint64_t id;
    gpui_task_fn fn;
    void *arg;
    bool cancelled;
} sched_task_t;

struct gpui_scheduler {
    HANDLE *workers;
    uint32_t workers_cap;
    uint32_t worker_count;

    sched_task_t *ring;
    size_t capacity;
    size_t mask;
    size_t head;
    size_t tail;
    size_t pending;
    size_t active_workers;

    uint64_t next_id;
    bool shutting_down;
    bool stopped;

    SRWLOCK mu;
    CONDITION_VARIABLE cv_work;
    CONDITION_VARIABLE cv_idle;

    gpui_scheduler_stats_t stats;
    gpui_allocator_t backing;
};

uint64_t gpui_time_now_ns(void) {
    static LARGE_INTEGER freq = {0};
    if (freq.QuadPart == 0) {
        QueryPerformanceFrequency(&freq);
    }
    LARGE_INTEGER cnt = {0};
    QueryPerformanceCounter(&cnt);
    if (freq.QuadPart <= 0) {
        return 0ULL;
    }
    uint64_t sec = (uint64_t)(cnt.QuadPart / freq.QuadPart);
    uint64_t rem = (uint64_t)(cnt.QuadPart % freq.QuadPart);
    return sec * 1000000000ULL + (rem * 1000000000ULL) / (uint64_t)freq.QuadPart;
}

uint64_t gpui_frame_budget_ns(uint32_t refresh_hz) {
    if (refresh_hz == 0U) {
        refresh_hz = 60U;
    }
    return 1000000000ULL / (uint64_t)refresh_hz;
}

static DWORD WINAPI win32_worker_main(LPVOID arg) {
    gpui_scheduler_t *s = (gpui_scheduler_t *)arg;
    AcquireSRWLockExclusive(&s->mu);
    while (true) {
        while (s->pending == 0U && !s->shutting_down) {
            s->stats.idle_sleeps += 1U;
            SleepConditionVariableSRW(&s->cv_work, &s->mu, INFINITE, 0U);
        }
        if (s->shutting_down) {
            break;
        }
        sched_task_t task = s->ring[s->head & s->mask];
        s->head += 1U;
        s->pending -= 1U;
        if (task.cancelled) {
            s->stats.tasks_cancelled += 1U;
            if (s->pending == 0U && s->active_workers == 0U) {
                WakeAllConditionVariable(&s->cv_idle);
            }
            continue;
        }
        s->active_workers += 1U;
        ReleaseSRWLockExclusive(&s->mu);

        if (task.fn != nullptr) {
            task.fn(task.arg);
        }

        AcquireSRWLockExclusive(&s->mu);
        s->active_workers -= 1U;
        s->stats.tasks_executed += 1U;
        if (s->pending == 0U && s->active_workers == 0U) {
            WakeAllConditionVariable(&s->cv_idle);
        }
    }
    ReleaseSRWLockExclusive(&s->mu);
    return 0UL;
}

gpui_scheduler_t *gpui_scheduler_create(uint32_t worker_threads, size_t queue_capacity_pow2, gpui_allocator_t backing) {
    if (!gpui_is_power_of_two(queue_capacity_pow2) || queue_capacity_pow2 < 4U ||
        backing.alloc == nullptr || backing.free == nullptr) {
        return nullptr;
    }
    if (worker_threads == 0U) { worker_threads = 1U; }
    if (worker_threads > 32U) { worker_threads = 32U; }
    size_t ring_bytes = 0U, workers_bytes = 0U;
    if (gpui_ckd_mul_size(&ring_bytes, queue_capacity_pow2, sizeof(sched_task_t)) ||
        gpui_ckd_mul_size(&workers_bytes, (size_t)worker_threads, sizeof(HANDLE))) {
        return nullptr;
    }
    gpui_scheduler_t *s = (gpui_scheduler_t *)backing.alloc(backing.ctx, sizeof(gpui_scheduler_t), GPUI_CACHE_LINE_SIZE);
    if (s == nullptr) { return nullptr; }
    memset(s, 0, sizeof(*s));
    s->backing = backing;
    s->capacity = queue_capacity_pow2;
    s->mask = queue_capacity_pow2 - 1U;
    s->next_id = 1U;
    s->workers_cap = worker_threads;
    s->ring = (sched_task_t *)backing.alloc(backing.ctx, ring_bytes, GPUI_CACHE_LINE_SIZE);
    s->workers = (HANDLE *)backing.alloc(backing.ctx, workers_bytes, alignof(HANDLE));
    if (s->ring == nullptr || s->workers == nullptr) {
        if (s->ring != nullptr) { backing.free(backing.ctx, s->ring, ring_bytes); }
        if (s->workers != nullptr) { backing.free(backing.ctx, s->workers, workers_bytes); }
        backing.free(backing.ctx, s, sizeof(gpui_scheduler_t));
        return nullptr;
    }
    InitializeSRWLock(&s->mu);
    InitializeConditionVariable(&s->cv_work);
    InitializeConditionVariable(&s->cv_idle);
    uint32_t spawned = 0U;
    for (uint32_t i = 0U; i < worker_threads; ++i) {
        HANDLE h = CreateThread(nullptr, 0U, win32_worker_main, s, 0UL, nullptr);
        if (h != nullptr) { s->workers[spawned++] = h; }
    }
    s->worker_count = spawned;
    s->stats.worker_count = spawned;
    if (spawned == 0U) {
        backing.free(backing.ctx, s->ring, ring_bytes);
        backing.free(backing.ctx, s->workers, workers_bytes);
        backing.free(backing.ctx, s, sizeof(gpui_scheduler_t));
        return nullptr;
    }
    return s;
}

void gpui_scheduler_shutdown(gpui_scheduler_t *sched) {
    if (sched == nullptr) { return; }
    AcquireSRWLockExclusive(&sched->mu);
    if (sched->shutting_down || sched->stopped) {
        ReleaseSRWLockExclusive(&sched->mu);
        return;
    }
    sched->shutting_down = true;
    sched->stats.tasks_cancelled += sched->pending;
    sched->head = sched->tail;
    sched->pending = 0U;
    WakeAllConditionVariable(&sched->cv_work);
    WakeAllConditionVariable(&sched->cv_idle);
    ReleaseSRWLockExclusive(&sched->mu);
    for (uint32_t i = 0U; i < sched->worker_count; ++i) {
        WaitForSingleObject(sched->workers[i], INFINITE);
        CloseHandle(sched->workers[i]);
    }
    AcquireSRWLockExclusive(&sched->mu);
    sched->stopped = true;
    ReleaseSRWLockExclusive(&sched->mu);
}

void gpui_scheduler_destroy(gpui_scheduler_t *sched) {
    if (sched == nullptr) { return; }
    gpui_scheduler_shutdown(sched);
    gpui_allocator_t b = sched->backing;
    b.free(b.ctx, sched->ring, sched->capacity * sizeof(sched_task_t));
    b.free(b.ctx, sched->workers, (size_t)sched->workers_cap * sizeof(HANDLE));
    b.free(b.ctx, sched, sizeof(gpui_scheduler_t));
}

gpui_status_t gpui_scheduler_submit(gpui_scheduler_t *sched, gpui_task_fn fn, void *arg, gpui_task_handle_t *out_handle) {
    if (sched == nullptr || fn == nullptr) { return GPUI_ERR_INVALID_ARG; }
    AcquireSRWLockExclusive(&sched->mu);
    if (sched->shutting_down || sched->stopped) {
        ReleaseSRWLockExclusive(&sched->mu);
        return GPUI_ERR_INVALID_STATE;
    }
    if (sched->pending >= sched->capacity) {
        ReleaseSRWLockExclusive(&sched->mu);
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }
    uint64_t id = sched->next_id++;
    sched->ring[sched->tail & sched->mask] = (sched_task_t){.id = id, .fn = fn, .arg = arg, .cancelled = false};
    sched->tail += 1U;
    sched->pending += 1U;
    sched->stats.tasks_submitted += 1U;
    if (out_handle != nullptr) { out_handle->id = id; }
    WakeConditionVariable(&sched->cv_work);
    ReleaseSRWLockExclusive(&sched->mu);
    return GPUI_OK;
}

bool gpui_scheduler_cancel(gpui_scheduler_t *sched, gpui_task_handle_t handle) {
    if (sched == nullptr || handle.id == 0U) { return false; }
    bool found = false;
    AcquireSRWLockExclusive(&sched->mu);
    for (size_t i = 0U; i < sched->pending; ++i) {
        sched_task_t *t = &sched->ring[(sched->head + i) & sched->mask];
        if (t->id == handle.id && !t->cancelled) {
            t->cancelled = true;
            found = true;
            break;
        }
    }
    ReleaseSRWLockExclusive(&sched->mu);
    return found;
}

gpui_status_t gpui_scheduler_wait_idle(gpui_scheduler_t *sched, uint32_t timeout_ms) {
    if (sched == nullptr) { return GPUI_ERR_INVALID_ARG; }
    uint64_t deadline_ns = gpui_time_now_ns() + (uint64_t)timeout_ms * 1000000ULL;
    AcquireSRWLockExclusive(&sched->mu);
    gpui_status_t st = GPUI_OK;
    while ((sched->pending > 0U || sched->active_workers > 0U) && !sched->shutting_down) {
        uint64_t now = gpui_time_now_ns();
        if (now >= deadline_ns) { st = GPUI_ERR_TIMEOUT; break; }
        DWORD rem_ms = (DWORD)((deadline_ns - now) / 1000000ULL);
        if (rem_ms == 0UL) { rem_ms = 1UL; }
        if (!SleepConditionVariableSRW(&sched->cv_idle, &sched->mu, rem_ms, 0U)) {
            if (GetLastError() == ERROR_TIMEOUT) { st = GPUI_ERR_TIMEOUT; break; }
            st = GPUI_ERR_INVALID_STATE;
            break;
        }
    }
    if (st == GPUI_OK && sched->shutting_down) { st = GPUI_ERR_CANCELLED; }
    ReleaseSRWLockExclusive(&sched->mu);
    return st;
}

gpui_scheduler_stats_t gpui_scheduler_stats(const gpui_scheduler_t *sched) {
    gpui_scheduler_stats_t out = {0};
    if (sched == nullptr) { return out; }
    gpui_scheduler_t *mut = (gpui_scheduler_t *)(uintptr_t)sched;
    AcquireSRWLockExclusive(&mut->mu);
    out = mut->stats;
    ReleaseSRWLockExclusive(&mut->mu);
    return out;
}

#else /* Native POSIX scheduler (Linux, macOS, Android, iOS) */

#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>

typedef struct sched_task {
    uint64_t id;
    gpui_task_fn fn;
    void *arg;
    bool cancelled;
} sched_task_t;

struct gpui_scheduler {
    pthread_t *workers;
    uint32_t workers_cap;
    uint32_t worker_count;

    sched_task_t *ring;
    size_t capacity;
    size_t mask;
    size_t head;
    size_t tail;
    size_t pending;
    size_t active_workers;

    uint64_t next_id;
    bool shutting_down;
    bool stopped;

    pthread_mutex_t mu;
    pthread_cond_t cv_work;
    pthread_cond_t cv_idle;

    gpui_scheduler_stats_t stats;
    gpui_allocator_t backing;
};

uint64_t gpui_time_now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ((uint64_t)ts.tv_sec * 1000000000ULL) + (uint64_t)ts.tv_nsec;
}

uint64_t gpui_frame_budget_ns(uint32_t refresh_hz) {
    if (refresh_hz == 0U) {
        refresh_hz = 60U;
    }
    return 1000000000ULL / (uint64_t)refresh_hz;
}

static void *worker_main(void *arg) {
    gpui_scheduler_t *s = (gpui_scheduler_t *)arg;
    pthread_mutex_lock(&s->mu);
    while (true) {
        while (s->pending == 0U && !s->shutting_down) {
            s->stats.idle_sleeps += 1U;
            pthread_cond_wait(&s->cv_work, &s->mu);
        }
        if (s->shutting_down) {
            break;
        }
        sched_task_t task = s->ring[s->head & s->mask];
        s->head += 1U;
        s->pending -= 1U;
        if (task.cancelled) {
            s->stats.tasks_cancelled += 1U;
            if (s->pending == 0U && s->active_workers == 0U) {
                pthread_cond_broadcast(&s->cv_idle);
            }
            continue;
        }
        s->active_workers += 1U;
        pthread_mutex_unlock(&s->mu);

        if (task.fn != nullptr) {
            task.fn(task.arg);
        }

        pthread_mutex_lock(&s->mu);
        s->active_workers -= 1U;
        s->stats.tasks_executed += 1U;
        if (s->pending == 0U && s->active_workers == 0U) {
            pthread_cond_broadcast(&s->cv_idle);
        }
    }
    pthread_mutex_unlock(&s->mu);
    return nullptr;
}

gpui_scheduler_t *gpui_scheduler_create(uint32_t worker_threads, size_t queue_capacity_pow2, gpui_allocator_t backing) {
    if (!gpui_is_power_of_two(queue_capacity_pow2) || queue_capacity_pow2 < 4U ||
        backing.alloc == nullptr || backing.free == nullptr) {
        return nullptr;
    }
    if (worker_threads == 0U) {
        worker_threads = 1U;
    }
    if (worker_threads > 32U) {
        worker_threads = 32U;
    }

    size_t ring_bytes = 0U;
    size_t workers_bytes = 0U;
    if (gpui_ckd_mul_size(&ring_bytes, queue_capacity_pow2, sizeof(sched_task_t)) ||
        gpui_ckd_mul_size(&workers_bytes, (size_t)worker_threads, sizeof(pthread_t))) {
        return nullptr;
    }

    gpui_scheduler_t *s = (gpui_scheduler_t *)backing.alloc(
        backing.ctx, sizeof(gpui_scheduler_t), GPUI_CACHE_LINE_SIZE);
    if (s == nullptr) {
        return nullptr;
    }
    memset(s, 0, sizeof(*s));
    s->backing = backing;
    s->capacity = queue_capacity_pow2;
    s->mask = queue_capacity_pow2 - 1U;
    s->next_id = 1U;
    s->workers_cap = worker_threads;

    s->ring = (sched_task_t *)backing.alloc(backing.ctx, ring_bytes, GPUI_CACHE_LINE_SIZE);
    s->workers = (pthread_t *)backing.alloc(backing.ctx, workers_bytes, alignof(pthread_t));
    if (s->ring == nullptr || s->workers == nullptr) {
        if (s->ring != nullptr) { backing.free(backing.ctx, s->ring, ring_bytes); }
        if (s->workers != nullptr) { backing.free(backing.ctx, s->workers, workers_bytes); }
        backing.free(backing.ctx, s, sizeof(gpui_scheduler_t));
        return nullptr;
    }

    pthread_mutex_init(&s->mu, nullptr);
    pthread_cond_init(&s->cv_work, nullptr);

    pthread_condattr_t cattr;
    pthread_condattr_init(&cattr);
#if !defined(__APPLE__)
    (void)pthread_condattr_setclock(&cattr, CLOCK_MONOTONIC);
#endif
    pthread_cond_init(&s->cv_idle, &cattr);
    pthread_condattr_destroy(&cattr);

    uint32_t spawned = 0U;
    for (uint32_t i = 0U; i < worker_threads; ++i) {
        if (pthread_create(&s->workers[spawned], nullptr, worker_main, s) == 0) {
            spawned += 1U;
        }
    }
    s->worker_count = spawned;
    s->stats.worker_count = spawned;
    if (spawned == 0U) {
        pthread_cond_destroy(&s->cv_work);
        pthread_cond_destroy(&s->cv_idle);
        pthread_mutex_destroy(&s->mu);
        backing.free(backing.ctx, s->ring, ring_bytes);
        backing.free(backing.ctx, s->workers, workers_bytes);
        backing.free(backing.ctx, s, sizeof(gpui_scheduler_t));
        return nullptr;
    }
    return s;
}

void gpui_scheduler_shutdown(gpui_scheduler_t *sched) {
    if (sched == nullptr) {
        return;
    }
    pthread_mutex_lock(&sched->mu);
    if (sched->shutting_down || sched->stopped) {
        pthread_mutex_unlock(&sched->mu);
        return;
    }
    sched->shutting_down = true;
    /* Drain queued unstarted tasks as cancelled (matches EventLoopScheduler.tla DrainOnShutdown) */
    sched->stats.tasks_cancelled += sched->pending;
    sched->head = sched->tail;
    sched->pending = 0U;
    pthread_cond_broadcast(&sched->cv_work);
    pthread_cond_broadcast(&sched->cv_idle);
    pthread_mutex_unlock(&sched->mu);

    for (uint32_t i = 0U; i < sched->worker_count; ++i) {
        (void)pthread_join(sched->workers[i], nullptr);
    }

    pthread_mutex_lock(&sched->mu);
    sched->stopped = true;
    pthread_mutex_unlock(&sched->mu);
}

void gpui_scheduler_destroy(gpui_scheduler_t *sched) {
    if (sched == nullptr) {
        return;
    }
    gpui_scheduler_shutdown(sched);
    pthread_cond_destroy(&sched->cv_work);
    pthread_cond_destroy(&sched->cv_idle);
    pthread_mutex_destroy(&sched->mu);
    gpui_allocator_t b = sched->backing;
    b.free(b.ctx, sched->ring, sched->capacity * sizeof(sched_task_t));
    b.free(b.ctx, sched->workers, (size_t)sched->workers_cap * sizeof(pthread_t));
    b.free(b.ctx, sched, sizeof(gpui_scheduler_t));
}

gpui_status_t gpui_scheduler_submit(
    gpui_scheduler_t *sched,
    gpui_task_fn fn,
    void *arg,
    gpui_task_handle_t *out_handle) {
    if (sched == nullptr || fn == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
    pthread_mutex_lock(&sched->mu);
    if (sched->shutting_down || sched->stopped) {
        pthread_mutex_unlock(&sched->mu);
        return GPUI_ERR_INVALID_STATE;
    }
    if (sched->pending >= sched->capacity) {
        pthread_mutex_unlock(&sched->mu);
        return GPUI_ERR_CAPACITY_EXCEEDED;
    }
    uint64_t id = sched->next_id++;
    sched->ring[sched->tail & sched->mask] = (sched_task_t){
        .id = id,
        .fn = fn,
        .arg = arg,
        .cancelled = false,
    };
    sched->tail += 1U;
    sched->pending += 1U;
    sched->stats.tasks_submitted += 1U;
    if (out_handle != nullptr) {
        out_handle->id = id;
    }
    pthread_cond_signal(&sched->cv_work);
    pthread_mutex_unlock(&sched->mu);
    return GPUI_OK;
}

bool gpui_scheduler_cancel(gpui_scheduler_t *sched, gpui_task_handle_t handle) {
    if (sched == nullptr || handle.id == 0U) {
        return false;
    }
    bool found = false;
    pthread_mutex_lock(&sched->mu);
    for (size_t i = 0U; i < sched->pending; ++i) {
        sched_task_t *t = &sched->ring[(sched->head + i) & sched->mask];
        if (t->id == handle.id && !t->cancelled) {
            t->cancelled = true;
            found = true;
            break;
        }
    }
    pthread_mutex_unlock(&sched->mu);
    return found;
}

gpui_status_t gpui_scheduler_wait_idle(gpui_scheduler_t *sched, uint32_t timeout_ms) {
    if (sched == nullptr) {
        return GPUI_ERR_INVALID_ARG;
    }
#if defined(__APPLE__)
    uint64_t deadline_ns = gpui_time_now_ns() + (uint64_t)timeout_ms * 1000000ULL;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    uint64_t add_ns = (uint64_t)timeout_ms * 1000000ULL;
    uint64_t total_ns = (uint64_t)ts.tv_nsec + add_ns;
    ts.tv_sec += (time_t)(total_ns / 1000000000ULL);
    ts.tv_nsec = (long)(total_ns % 1000000000ULL);
#endif

    pthread_mutex_lock(&sched->mu);
    gpui_status_t st = GPUI_OK;
    while ((sched->pending > 0U || sched->active_workers > 0U) && !sched->shutting_down) {
#if defined(__APPLE__)
        uint64_t now = gpui_time_now_ns();
        if (now >= deadline_ns) {
            st = GPUI_ERR_TIMEOUT;
            break;
        }
        uint64_t rem = deadline_ns - now;
        struct timespec rel = {
            .tv_sec = (time_t)(rem / 1000000000ULL),
            .tv_nsec = (long)(rem % 1000000000ULL),
        };
        int rc = pthread_cond_timedwait_relative_np(&sched->cv_idle, &sched->mu, &rel);
#else
        int rc = pthread_cond_timedwait(&sched->cv_idle, &sched->mu, &ts);
#endif
        if (rc == ETIMEDOUT) {
            st = GPUI_ERR_TIMEOUT;
            break;
        }
        if (rc != 0) {
            st = GPUI_ERR_INVALID_STATE;
            break;
        }
    }
    if (st == GPUI_OK && sched->shutting_down) {
        st = GPUI_ERR_CANCELLED;
    }
    pthread_mutex_unlock(&sched->mu);
    return st;
}

gpui_scheduler_stats_t gpui_scheduler_stats(const gpui_scheduler_t *sched) {
    gpui_scheduler_stats_t out = {0};
    if (sched == nullptr) {
        return out;
    }
    gpui_scheduler_t *mut = (gpui_scheduler_t *)(uintptr_t)sched;
    pthread_mutex_lock(&mut->mu);
    out = mut->stats;
    pthread_mutex_unlock(&mut->mu);
    return out;
}
#endif /* __wasm__ */
