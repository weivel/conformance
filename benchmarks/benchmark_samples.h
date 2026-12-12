#ifndef CONFORMANCE_BENCHMARKS_BENCHMARK_SAMPLES_H
#define CONFORMANCE_BENCHMARKS_BENCHMARK_SAMPLES_H

void samples_sort(double *samples, int count);

/** The sample at `fraction` of sorted `samples`, by the nearest rank. */
double samples_percentile(const double *sorted, int count, double fraction);

#endif
