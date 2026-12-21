#include <stddef.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include "spec.h"
#include "buffer.h"
#include "run.h"
#include "compare.h"

static int join_path(char* output, size_t output_size, char* dir, char* name) {
    int rc = 0;
    rc = snprintf(output, output_size, "%s/%s", dir, name);
    if (rc < 0 || (size_t)rc >= output_size) {
        errno = ENAMETOOLONG;
        return -1;
    }
    return 0;
}

static int buffers_equal(g_buf* buf1, g_buf* buf2) {
    if(buf1->len != buf2->len) {
        return -1;
    }
    if(memcmp(buf1->buf_addr, buf2->buf_addr, buf1->len) != 0) {
        return -1;
    }
    return 0;
}

static g_buf* read_trusted(char* path) {
    int rc;
    g_buf* buf = init_buffer();
    if(buf == NULL) {
        return NULL;
    }
    rc = append_file_path(buf, path);
    if (rc == -1) {
        int saved = errno;
        free_buffer(buf);
        errno = saved;
        return NULL;
    }
    return buf;
}

static g_buf* read_untrusted(char* path) {
    int rc;
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd == -1) {
        return NULL;
    }
    struct stat st;
    rc = fstat(fd, &st);
    if (rc == -1) {
        int saved = errno;
        close(fd);
        errno = saved;
        return NULL;
    }
    if(S_ISREG(st.st_mode) == 0) {
        close(fd);
        errno = EINVAL;
        return NULL;
    }
    g_buf* buf = init_buffer();
    if(buf == NULL) {
        int saved = errno;
        free_buffer(buf);
        close(fd);
        errno = saved;
        return NULL;
    }
    rc = append_file_fd(buf, fd);
    if (rc == -1) {
        int saved = errno;
        free_buffer(buf);
        close(fd);
        errno = saved;
        return NULL;
    }
    close(fd);
    return buf;
}

int compare_result(test* t, res* r, char* stdout_path, char* files_dir, char* sandbox_dir, char* pass_fail_reason, size_t reason_size) {
    int rc;
    int sig = 0;
    pass_fail_reason[0] = '\0';
    if (r->timed_out == 1) {
        rc = snprintf(pass_fail_reason, reason_size, "Timed out after %lf seconds.", r->elapsed_sec);
        return 0;
    }

    if(r->signal != 0) {
        sig = r->signal;
    } else if(r->exit_code >= 129 && r->exit_code <= 192) {
        if(!(t->check_expected_exit == 1 && r->exit_code == t->expected_exit_code)) {
            sig = r->exit_code - 128;
        }
    }
    if(sig != 0) {
        rc = snprintf(pass_fail_reason, reason_size, "Crashed due to signal: %s", strsignal(sig));
        return 0;
    }
    if(t->check_expected_exit == 1 && r->exit_code != t->expected_exit_code) {
        rc = snprintf(pass_fail_reason, reason_size, "Gave exit code %d, expected %d", r->exit_code, t->expected_exit_code);
        return 0;
    }
    if(t->expected != NULL || t->expected_output_file != NULL) {
        g_buf* produced_stdout = read_untrusted(stdout_path);
        if(produced_stdout == NULL) {
            rc = snprintf(pass_fail_reason, reason_size, "Program output could not be read.");
            free_buffer(produced_stdout);
            return 0;
        }
        if(t->expected) {
            rc = buffers_equal(produced_stdout, t->expected);
            if(rc == -1) {
                rc = snprintf(pass_fail_reason, reason_size, "Program output does not match expected output.");
                free_buffer(produced_stdout);
                return 0;
            }
            free_buffer(produced_stdout);
        } else if (t->expected_output_file) {
            char expected_path[300];
            rc = join_path(expected_path, 300, files_dir, t->expected_output_file);
            if(rc == -1) {
                rc = snprintf(pass_fail_reason, reason_size, "Internal error.");
                free_buffer(produced_stdout);
                return -1;
            }
            g_buf* expected_output = read_trusted(expected_path);
            if(expected_output == NULL) {
                rc = snprintf(pass_fail_reason, reason_size, "Internal error.");
                free_buffer(produced_stdout);
                free_buffer(expected_output);
                return -1;
            }
            rc = buffers_equal(produced_stdout, expected_output);
            if(rc == -1) {
                rc = snprintf(pass_fail_reason, reason_size, "Program output does not match expected output.");
                free_buffer(produced_stdout);
                free_buffer(expected_output);
                return 0;
            }
            free_buffer(produced_stdout);
            free_buffer(expected_output);
        }
    }
    if(t->expected_produced_files.count != 0) {
        for(int i = 0; i< t->expected_produced_files.count; i++) {
            char expected_path[300];
            rc = join_path(expected_path, 300, files_dir, t->expected_produced_files.file_names[i]);
            if(rc == -1) {
                snprintf(pass_fail_reason, reason_size, "Path too long for %s.", t->expected_produced_files.file_names[i]);
                return -1;
            }
            g_buf* expected_file = read_trusted(expected_path);
            if(expected_file == NULL) {
                rc = snprintf(pass_fail_reason, reason_size, "Internal error.");
                free_buffer(expected_file);
                return -1;
            }
            char produced_path[300];
            rc = join_path(produced_path, 300, sandbox_dir, t->expected_produced_files.file_names[i]);
            if(rc == -1) {
                snprintf(pass_fail_reason, reason_size, "Path too long for %s.", t->expected_produced_files.file_names[i]);
                return -1;
            }
            g_buf* produced_file = read_untrusted(produced_path);
            if(produced_file == NULL) {
                rc = snprintf(pass_fail_reason, reason_size, "Expected file %s was not created or not the correct file type.", t->expected_produced_files.file_names[i]);
                free_buffer(expected_file);
                free_buffer(produced_file);
                return 0;
            } 
            rc = buffers_equal(produced_file, expected_file);
            if(rc == -1) {
                rc = snprintf(pass_fail_reason, reason_size, "Produced file %s does not match expected file.", t->expected_produced_files.file_names[i]);
                free_buffer(produced_file);
                free_buffer(expected_file);
                return 0;
            }
            free_buffer(produced_file);
            free_buffer(expected_file);
        }
    }

    return 1;
}