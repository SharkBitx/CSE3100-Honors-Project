#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <stddef.h>
#include <string.h>
#include <sys/types.h>
#include <stdint.h>
#include "buffer.h"

// #define MIN_BUFFER_CAP 128 // starting buffer capacity
// #define CHUNK_SIZE (32*1024) // chunk size for reading from fd

// typedef struct growable_buffer {
//     size_t len; // length
//     size_t cap; // capacity
//     char* buf_addr; // buffer pointer
// } g_buf;

g_buf * init_buffer(void) {
    // creates growable buffer instance, both the buffer and struct get malloced
    char* buffer_address = malloc(sizeof(char) * MIN_BUFFER_CAP);
    if(buffer_address == NULL) {
        return NULL;
    }
    g_buf * buf1 = malloc(sizeof(g_buf));
    if(buf1 == NULL) {
        free(buffer_address);
        return NULL;
    }
    buf1->buf_addr = buffer_address;
    buf1->len = 0;
    buf1->cap = MIN_BUFFER_CAP;
    return buf1;
}

static int double_buf(g_buf* buf1) {
    // doubles buffer capacity using realloc

    if(buf1->cap > SIZE_MAX / 2) {
        errno = EOVERFLOW;
        return -1;
    }
    char* test_buf = realloc(buf1->buf_addr, (buf1->cap * 2) * sizeof(char));
    if(test_buf == NULL) {
        return -1; // error
    }
    buf1->buf_addr = test_buf;
    buf1->cap = buf1->cap * 2;
    return 0;
}

static int ensure_capacity(g_buf* buf1, size_t chunk_len) {
    int rc;
    if(chunk_len > SIZE_MAX - buf1->len) {
        errno = EOVERFLOW;
        return -1;
    }
    while(chunk_len + buf1->len > buf1->cap) {

        rc = double_buf(buf1);
        if(rc) {
            return -1;
        }
    }
    return 0;
}

int append_byte(g_buf* buf1, char v) {
    // appends character to end of buffer
    int rc;
    if(buf1->cap == buf1->len) {
        rc = double_buf(buf1);
        if(rc) {
            return -1;
        }
    }
    buf1->buf_addr[buf1->len] = v;
    buf1->len+=1;
    return 0;
}

int append_bytes(g_buf* buf1, char* bytes, size_t len) {
    // appends bytes to buffer of size len

    int rc;
    rc = ensure_capacity(buf1, len);
    if(rc) {
        return -1;
    }

    memcpy(buf1->buf_addr + buf1->len, bytes, len);
    buf1->len += len;
    return 0;
}

int append_file_fd(g_buf* buf1, int fd) {
    // appends contents of file open at provided file descriptor

    int rc;
    size_t start_len = buf1->len;
    ssize_t bytes;
    do {
        rc = ensure_capacity(buf1, CHUNK_SIZE);
        if(rc) {
            buf1->len = start_len;
            return -1;
        }
        bytes = read(fd, buf1->buf_addr + buf1->len, CHUNK_SIZE);
        if(bytes == -1) {
            buf1->len = start_len;
            return -1;
        }
        buf1->len += bytes;
        
    } while (bytes != 0);

    return 0;
}

int append_file_path(g_buf* buf1, char* file_path) {
    // appends contents of file at given path

    int rc;
    int fd = open(file_path, O_RDONLY | O_CLOEXEC);
    if(fd == -1) {
        return -1;
    }
    rc = append_file_fd(buf1, fd);
    int saved = errno;
    close(fd);
    errno = saved;
    return rc;
}

void free_buffer(g_buf* buf1) {
    // frees buffer contents and struct

    if (buf1 == NULL) {
        return;
    }
    free(buf1->buf_addr);
    free(buf1);
}