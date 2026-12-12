#include "benchmark_samples.h"

#include <math.h>
#include <stdlib.h>

static int compare_doubles(const void *left, const void *right) {
    double difference = *(const double *)left - *(const double *)right;
    return (difference > 0) - (difference < 0);
}

void samples_sort(double *samples, int count) {
    qsort(samples, (size_t)count, sizeof samples[0], compare_doubles);
}

double samples_fastest(const double *values, int count) {
    double fastest = values[0];
    int at;
    for (at = 1; at < count; at++) {
        if (values[at] < fastest) {
            fastest = values[at];
        }
    }
    return fastest;
}

double samples_percentile(const double *sorted, int count, double fraction) {
    int index = (int)ceil(fraction * count) - 1;
    return sorted[index < 0 ? 0 : index];
}
