#include <stddef.h>

void sort(double *values, size_t size) {
    for (size_t i = 1; i < size; ++i) {
        double value = values[i];
        size_t j = i;
        while (j && values[j-1] > value) {
            values[j] = values[j-1];
            --j;
        }
        values[j] = value;
    }
}
