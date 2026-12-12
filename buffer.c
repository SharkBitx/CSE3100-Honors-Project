#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>

#define MIN_BUFFER_CAP 64 // starting buffer capacity
#define CHUNK_SIZE 128 // chunk size for reading from fd

typedef struct growable_buffer {
    int len; // length
    int cap; // capacity
    char* buf_addr; // buffer pointer
} g_buf;

g_buf * init_buffer() {
    // creates growable buffer instance, both the buffer and struct get malloced

    char* buffer_address = malloc(sizeof(char) * MIN_BUFFER_CAP);
    g_buf * buf1 = malloc(sizeof(g_buf));
    buf1->buf_addr = buffer_address;
    buf1->len = 0;
    buf1->cap = MIN_BUFFER_CAP;
    return buf1;
}

int double_buf(g_buf* buf1) {
    // doubles buffer capacity using realloc

    char* test_buf = realloc(buf1->buf_addr, (buf1->cap * 2) * sizeof(char));
    if(test_buf == NULL) {
        return -1; // error
    }
    buf1->buf_addr = test_buf;
    buf1->cap = buf1->cap * 2;
    return 0;
}

int append_char(g_buf* buf1, char v) {
    // appends character to end of buffer

    if(buf1->cap == buf1->len) {
        double_buf(buf1);
    }
    buf1->buf_addr[buf1->len] = v;
    buf1->len+=1;
    return 0;
}

int append_str(g_buf* buf1, char* str, int len) {
    // appends string to buffer of size len

    for(int i = 0; i < len; i++) {
        append_char(buf1, str[i]); // append_char already checks if double_buf needed
    }
    return 0;
}

int ensure_capacity(g_buf* buf1, int chunk_len) {
    int rc;
    while(chunk_len + buf1->len > buf1->cap) {
        rc = double_buf(buf1);
        if(rc) {
            return rc;
        }
    }
    return 0;
}

int append_file_fd(g_buf* buf1, int fd) {
    // appends contents of file open at provided file descriptor

    int rc;
    int start_len = buf1->len;
    char read_buf[CHUNK_SIZE];
    int bytes;
    lseek(fd, 0, SEEK_SET);
    while((bytes = read(fd, read_buf, CHUNK_SIZE)) > 0) {
        rc = ensure_capacity(buf1, CHUNK_SIZE);
        if(rc) {
            buf1->len = start_len;
            return rc;
        }
        append_str(buf1, read_buf, bytes);
    }

    return 0;
}

int append_file_path(g_buf* buf1, char* file_path) {
    int rc;
    int fd = open(file_path, O_RDONLY | O_CLOEXEC);
    if(fd == -1) {
        return -1;
    }
    rc = append_file_fd(buf1, fd);
    close(fd);
    if(rc) {
        return rc;
    }
    return 0;
}