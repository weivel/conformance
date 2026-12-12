#ifndef CONFORMANCE_BENCHMARKS_BENCHMARK_SAMPLES_H
#define CONFORMANCE_BENCHMARKS_BENCHMARK_SAMPLES_H

/**
 * How many times each row is measured in one run. A shared runner's noise only ever adds time, so a row reports its
 * fastest repetition (rev 52), and five is as many as keeps the slowest system measured well inside the watchdog.
 */
#define REPETITIONS 5

void samples_sort(double *samples, int count);

/** The lowest of `count` values. */
double samples_fastest(const double *values, int count);

/** The sample at `fraction` of sorted `samples`, by the nearest rank. */
double samples_percentile(const double *sorted, int count, double fraction);

#endif
