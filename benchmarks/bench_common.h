#ifndef GPUI_BENCH_COMMON_H
#define GPUI_BENCH_COMMON_H

#include "gpui/scheduler.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* Compiler barrier preventing dead-code elimination of benchmark outputs */
static inline void bench_do_not_optimize_u64(uint64_t val) {
    __asm__ volatile("" : : "r,m"(val) : "memory");
}

static inline void bench_do_not_optimize_ptr(const void *p) {
    __asm__ volatile("" : : "r,m"(p) : "memory");
}

typedef struct bench_stats {
    double min_us;
    double max_us;
    double mean_us;
    double median_us;
    double p90_us;
    double p95_us;
    double p99_us;
    double p999_us;
    double stddev_us;
    double ci95_us;
    size_t samples;
} bench_stats_t;

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da > db) - (da < db);
}

static double percentile_sorted(const double *sorted, size_t n, double p) {
    if (n == 0U) { return 0.0; }
    double idx = p * (double)(n - 1U);
    size_t lo = (size_t)floor(idx);
    size_t hi = (size_t)ceil(idx);
    if (hi >= n) { hi = n - 1U; }
    double frac = idx - (double)lo;
    return sorted[lo] * (1.0 - frac) + sorted[hi] * frac;
}

static bench_stats_t bench_compute_stats(double *samples_us, size_t n) {
    bench_stats_t st = {0};
    if (n == 0U) { return st; }
    qsort(samples_us, n, sizeof(double), cmp_double);

    double sum = 0.0;
    for (size_t i = 0U; i < n; ++i) { sum += samples_us[i]; }
    double mean = sum / (double)n;

    double var = 0.0;
    for (size_t i = 0U; i < n; ++i) {
        double d = samples_us[i] - mean;
        var += d * d;
    }
    double stddev = (n > 1U) ? sqrt(var / (double)(n - 1U)) : 0.0;

    st.samples = n;
    st.min_us = samples_us[0];
    st.max_us = samples_us[n - 1U];
    st.mean_us = mean;
    st.median_us = percentile_sorted(samples_us, n, 0.50);
    st.p90_us = percentile_sorted(samples_us, n, 0.90);
    st.p95_us = percentile_sorted(samples_us, n, 0.95);
    st.p99_us = percentile_sorted(samples_us, n, 0.99);
    st.p999_us = percentile_sorted(samples_us, n, 0.999);
    st.stddev_us = stddev;
    st.ci95_us = 1.96 * stddev / sqrt((double)n);
    return st;
}

static void bench_print(const char *name, bench_stats_t s) {
    printf("%-38s | n=%4zu | min=%8.2f | med=%8.2f | mean=%8.2f +/-%6.2f | P90=%8.2f | P95=%8.2f | P99=%8.2f | P99.9=%8.2f | max=%8.2f us\n",
           name, s.samples, s.min_us, s.median_us, s.mean_us, s.ci95_us,
           s.p90_us, s.p95_us, s.p99_us, s.p999_us, s.max_us);
}

#endif /* GPUI_BENCH_COMMON_H */
