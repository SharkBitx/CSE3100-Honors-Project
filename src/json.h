#ifndef JSON_H
#define JSON_H

#include "buffer.h"

typedef struct test_outcome {
    char* name;
    int score;
    int max_score;
    int passed;
    g_buf* output;
} test_output;

int write_results_json(char* path, test_output* results, int count);

#endif