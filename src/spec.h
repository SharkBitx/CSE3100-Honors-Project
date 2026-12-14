#define MAX_FILES 50

typedef struct setup_struct {
    char* all_file_names[MAX_FILES];
    char* commands;
} setup;

typedef struct test_struct {
    char* test_name;
    char* command;
    char* file_names[MAX_FILES];
    g_buf* stdin;
    char* expected_files[MAX_FILES];
    int points;
    int timeout;
    setup* test_setup; 
} test;

typedef struct result_struct {
    int exit_code;
    int signal;
    int timed_out;
    double elapsed;
    test* orig_test;
}res;

