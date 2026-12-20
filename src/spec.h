#ifndef SPEC_H
#define SPEC_H

#include "buffer.h"
#include "run.h"

#define MAX_FILES 50

typedef struct file_list {
    char* file_names[MAX_FILES];
    int count;
} f_list;

typedef struct setup_struct {
    f_list files;
    g_buf* commands;
    int timeout;
} setup;

typedef struct test_struct {
    int spec_line;
    char* test_name;
    char* command;
    int points;
    int timeout;
    f_list files;
    g_buf* input;
    char* input_file;
    g_buf* expected;
    char* expected_output_file;
    f_list expected_produced_files;
    int check_expected_exit;
    int expected_exit_code;
} test;

typedef struct spec_struct {
    int setup_completed;
    setup* spec_setup;
    test* tests;
    int test_count;
    int test_cap;
} spec;

#endif