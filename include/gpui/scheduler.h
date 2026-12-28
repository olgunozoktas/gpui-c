#ifndef GPUI_SCHEDULER_H
#define GPUI_SCHEDULER_H

#include "gpui/config.h"
#include "gpui/error.h"
#include "gpui/memory.h"

GPUI_EXTERN_C_BEGIN

typedef void (*gpui_task_fn)(void *arg);

typedef struct gpui_task_handle {
    uint64_t id;
} gpui_task_handle_t;

typedef struct gpui_scheduler_stats {
    uint64_t tasks_submitted;
    uint64_t tasks_executed;
    uint64_t tasks_cancelled;
    uint64_t idle_sleeps;
    uint32_t worker_count;
} gpui_scheduler_stats_t;

typedef struct gpui_scheduler gpui_scheduler_t;

/* Matches specs/tla/EventLoopScheduler.tla: lock-free MPSC queue + condvar zero-CPU idle sleep + cancellation + graceful drain */
GPUI_API gpui_scheduler_t *gpui_scheduler_create(uint32_t worker_threads, size_t queue_capacity_pow2, gpui_allocator_t backing);
GPUI_API void gpui_scheduler_destroy(gpui_scheduler_t *sched);

GPUI_API gpui_status_t gpui_scheduler_submit(
    gpui_scheduler_t *sched,
    gpui_task_fn fn,
    void *arg,
    gpui_task_handle_t *out_handle);

GPUI_API bool gpui_scheduler_cancel(gpui_scheduler_t *sched, gpui_task_handle_t handle);
GPUI_API gpui_status_t gpui_scheduler_wait_idle(gpui_scheduler_t *sched, uint32_t timeout_ms);
GPUI_API void gpui_scheduler_shutdown(gpui_scheduler_t *sched);
GPUI_API gpui_scheduler_stats_t gpui_scheduler_stats(const gpui_scheduler_t *sched);

/* Monotonic nanosecond clock & frame pacing */
GPUI_API uint64_t gpui_time_now_ns(void);
GPUI_API uint64_t gpui_frame_budget_ns(uint32_t refresh_hz);

GPUI_EXTERN_C_END

#endif /* GPUI_SCHEDULER_H */
