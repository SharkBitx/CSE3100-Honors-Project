#ifndef SANDBOX_H
#define SANDBOX_H

#define COPY_CHUNK_SIZE 4096

#include <stddef.h>

int create_root_dir(char* root_dir, size_t root_size);

int valid_filename(char* name); // returns false (0) for invalid, true (1) for valid

int copy_file(char* src_path, char* dst_path);

int make_test_dir(char* root_path, int n, char* test_dir, size_t test_dir_size, char* sandbox_dir, size_t sandbox_dir_size);

int remove_root (char* root_path);

#endif