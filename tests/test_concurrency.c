#define _POSIX_C_SOURCE 200809L

#include "gpui/collections.h"
#include "gpui/scheduler.h"
#include "test_framework.h"

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
typedef HANDLE test_thread_t;
#  define TEST_THREAD_RET DWORD WINAPI
#  define TEST_THREAD_RETURN return 0UL
static bool test_thread_start(test_thread_t *t, DWORD (WINAPI *fn)(LPVOID), void *arg) {
    *t = CreateThread(nullptr, 0U, fn, arg, 0UL, nullptr);
    return *t != nullptr;
}
static void test_thread_join(test_thread_t t) {
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
}
#else
#  include <pthread.h>
typedef pthread_t test_thread_t;
#  define TEST_THREAD_RET void *
#  define TEST_THREAD_RETURN return nullptr
static bool test_thread_start(test_thread_t *t, void *(*fn)(void *), void *arg) {
    return pthread_create(t, nullptr, fn, arg) == 0;
}
static void test_thread_join(test_thread_t t) {
    (void)pthread_join(t, nullptr);
}
#endif
#include <stdatomic.h>

typedef struct spsc_ctx {
    gpui_spsc_queue_t *q;
    uint64_t count;
} spsc_ctx_t;

static TEST_THREAD_RET spsc_producer(void *arg) {
    spsc_ctx_t *c = (spsc_ctx_t *)arg;
    for (uint64_t i = 1U; i <= c->count; ++i) {
        while (!gpui_spsc_push(c->q, (uintptr_t)i)) {
            /* spin briefly */
        }
    }
    TEST_THREAD_RETURN;
}

static void test_spsc_multithreaded_fifo(void) {
    gpui_spsc_queue_t *q = gpui_spsc_create(1024U, gpui_allocator_system());
    TEST_ASSERT(q != nullptr);

    spsc_ctx_t ctx = {.q = q, .count = 200000U};
    test_thread_t prod;
    TEST_ASSERT(test_thread_start(&prod, spsc_producer, &ctx));

    for (uint64_t expected = 1U; expected <= ctx.count; ++expected) {
        uintptr_t val = 0U;
        while (!gpui_spsc_pop(q, &val)) {
        }
        TEST_ASSERT_EQ_U64(val, expected);
    }
    test_thread_join(prod);
    gpui_spsc_destroy(q);
}

typedef struct mpsc_prod_ctx {
    gpui_mpsc_queue_t *q;
    uint64_t start;
    uint64_t count;
} mpsc_prod_ctx_t;

static TEST_THREAD_RET mpsc_producer(void *arg) {
    mpsc_prod_ctx_t *c = (mpsc_prod_ctx_t *)arg;
    for (uint64_t i = 0U; i < c->count; ++i) {
        while (!gpui_mpsc_push(c->q, (uintptr_t)(c->start + i))) {
        }
    }
    TEST_THREAD_RETURN;
}

static void test_mpsc_4_producers(void) {
    gpui_mpsc_queue_t *q = gpui_mpsc_create(2048U, gpui_allocator_system());
    TEST_ASSERT(q != nullptr);

    const uint64_t PER_THREAD = 25000U;
    test_thread_t threads[4];
    mpsc_prod_ctx_t ctxs[4];
    for (uint32_t t = 0U; t < 4U; ++t) {
        ctxs[t] = (mpsc_prod_ctx_t){.q = q, .start = (uint64_t)t * PER_THREAD + 1U, .count = PER_THREAD};
        TEST_ASSERT(test_thread_start(&threads[t], mpsc_producer, &ctxs[t]));
    }

    uint64_t sum = 0U;
    uint64_t total_items = 4U * PER_THREAD;
    for (uint64_t i = 0U; i < total_items; ++i) {
        uintptr_t v = 0U;
        while (!gpui_mpsc_pop(q, &v)) {
        }
        sum += (uint64_t)v;
    }
    for (uint32_t t = 0U; t < 4U; ++t) {
        test_thread_join(threads[t]);
    }

    uint64_t expected_sum = (total_items * (total_items + 1U)) / 2U;
    TEST_ASSERT_EQ_U64(sum, expected_sum);
    gpui_mpsc_destroy(q);
}

static void atomic_inc_task(void *arg) {
    _Atomic uint64_t *counter = (_Atomic uint64_t *)arg;
    atomic_fetch_add_explicit(counter, 1U, memory_order_relaxed);
}

static void test_scheduler_workers_and_shutdown(void) {
    gpui_debug_allocator_t *dbg = gpui_debug_allocator_create(0U);
    gpui_scheduler_t *sched = gpui_scheduler_create(4U, 2048U, gpui_debug_allocator_as_base(dbg));
    TEST_ASSERT(sched != nullptr);

    _Atomic uint64_t counter = 0U;
    for (uint32_t i = 0U; i < 1000U; ++i) {
        TEST_ASSERT(gpui_scheduler_submit(sched, atomic_inc_task, &counter, nullptr) == GPUI_OK);
    }
    TEST_ASSERT(gpui_scheduler_wait_idle(sched, 5000U) == GPUI_OK);
    TEST_ASSERT_EQ_U64(atomic_load_explicit(&counter, memory_order_acquire), 1000U);

    gpui_scheduler_shutdown(sched);
    /* Submitting after shutdown must fail cleanly (matches EventLoopScheduler.tla) */
    TEST_ASSERT(gpui_scheduler_submit(sched, atomic_inc_task, &counter, nullptr) == GPUI_ERR_INVALID_STATE);

    gpui_scheduler_destroy(sched);
    TEST_ASSERT_EQ_U64(gpui_debug_allocator_stats(dbg).live_allocs, 0U);
    gpui_debug_allocator_destroy(dbg);
}

int main(void) {
    printf("=== test_concurrency ===\n");
    RUN_TEST(test_spsc_multithreaded_fifo);
    RUN_TEST(test_mpsc_4_producers);
    RUN_TEST(test_scheduler_workers_and_shutdown);
    TEST_SUMMARY();
}
