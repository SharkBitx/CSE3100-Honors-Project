#ifndef RUN_H
#define RUN_H

#define MAX_FILE_BYTES (10 * 1024 * 1024);

typedef struct command_result {
    int exited;
    int exit_code;
    int signal;
    int timed_out;
    double elapsed_sec;
} res;

int run_command(char* in_path, char* out_path, char* err_path, char* sandbox_path, char* command, int timeout_sec, res* result);

#endif