#ifndef BUFFER_H
#define BUFFER_H

#include <stddef.h>

#define MIN_BUFFER_CAP 128 // starting buffer capacity
#define CHUNK_SIZE (32*1024) // chunk size for reading from fd

typedef struct growable_buffer {
    size_t len; // length
    size_t cap; // capacity
    char* buf_addr; // buffer pointer
} g_buf;

g_buf * init_buffer(void);

int append_byte(g_buf* buf1, char v);

int append_bytes(g_buf* buf1, char* bytes, size_t len);

int append_file_fd(g_buf* buf1, int fd);

int append_file_path(g_buf* buf1, char* file_path);

void free_buffer(g_buf* buf1);

#endif