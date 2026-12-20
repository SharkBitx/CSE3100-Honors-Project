#ifndef SPEC_H
#define SPEC_H

#include "buffer.h"
#include "run.h"

#define MAX_FILES 50

typedef struct setup_struct {
    char* all_file_names[MAX_FILES];
    char* commands;
} setup;

typedef struct test_struct {
    setup* test_setup;
    res* result;
    g_buf* input;
    char* test_name;
    char* command;
    char* file_names[MAX_FILES];
    int num_files;
    char* input_file_name;
    char* expected_output_files[MAX_FILES];
    int num_expected_output_files;
    char* expected_text;
    int expected_exit;
    int points;
    int timeout;

} test;

#endif