#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
#include <stdio.h>
#include "sandbox.h"
#include "run.h"

int create_root_dir(char* root_dir, size_t root_size) {
    int rc; 
    rc = snprintf(root_dir, root_size, "/tmp/tester-XXXXXX");
    if (rc < 0 || (size_t)rc >= root_size) {
        errno = ENAMETOOLONG;
        return -1;
    }
    char* temp_dir;
    temp_dir = mkdtemp(root_dir);
    if(temp_dir == NULL) {
        return -1;
    }
    char files_path[strlen(root_dir) + 6 + 1];
    snprintf(files_path, sizeof(files_path), "%s/files", root_dir);
    rc = mkdir(files_path, 0755);
    if(rc == -1) {
        int saved = errno;
        rmdir(root_dir);
        errno = saved;
        return -1;
    }
    return 0;
}

int valid_filename(char* name){ // returns false (0) for invalid, true (1) for valid
    if(strlen(name) == 0) {
        return 0;
    } else if(strchr(name, '/') != NULL) {
        return 0;
    } else if (strcmp(name, ".") == 0) {
        return 0;
    } else if (strcmp(name, "..") == 0) {
        return 0;
    } else {
        return 1;
    }
}

int copy_file(char* src_path, char* dst_path) {
    int saved;
    int rc;
    int src_fd = open(src_path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if(src_fd == -1) {
        return -1;
    }
    struct stat st;
    rc = fstat(src_fd, &st);
    if (rc == -1) {
        saved = errno;
        close(src_fd);
        errno = saved;
        return -1;
    }
    if(S_ISREG(st.st_mode) == 0) {
        close(src_fd);
        errno = EINVAL;
        return -1;
    }
    int dst_fd = open(dst_path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if(dst_fd == -1) {
        saved = errno;
        close(src_fd);
        errno = saved;
        return -1;
    }
    char chunk[COPY_CHUNK_SIZE];
    ssize_t bytes;
    ssize_t written = 0;
    ssize_t offset = 0;
    while(((bytes = read(src_fd, &chunk, COPY_CHUNK_SIZE)) > 0)) {
        offset = 0;
        while(offset < bytes) {
            written = write(dst_fd, chunk+offset, bytes - offset);
            if(written == -1) {
                break;
            }
            offset += written;
        }
        if(written == -1) {
            break;
        }
    }
    if(bytes == -1 || written == -1) {
        saved = errno;
        close(src_fd);
        close(dst_fd);
        unlink(dst_path);
        errno = saved;
        return -1;
    }
    rc = fchmod(dst_fd, st.st_mode & 0777);
    if(rc == -1) {
        saved = errno;
        close(src_fd);
        close(dst_fd);
        unlink(dst_path);
        errno = saved;
        return -1;
    }

    close(src_fd);
    rc = close(dst_fd);
    if(rc == -1) {
        saved = errno;
        unlink(dst_path);
        errno = saved;
        return -1;
    }
    return 0;
}

int make_test_dir(char* root_path, int n, char* test_dir, size_t test_dir_size, char* sandbox_dir, size_t sandbox_dir_size) {
    int rc;
    rc = snprintf(test_dir, test_dir_size, "%s/test-%03d", root_path, n);
    if (rc < 0 || (size_t)rc >= test_dir_size) {
        errno = ENAMETOOLONG;
        return -1;
    }
    rc = mkdir(test_dir, 0755);
    if(rc == -1) {
        return -1;
    }
    rc = snprintf(sandbox_dir, sandbox_dir_size, "%s/sandbox", test_dir);
    if (rc < 0 || (size_t)rc >= sandbox_dir_size) {
        errno = ENAMETOOLONG;
        return -1;
    }
    rc = mkdir(sandbox_dir, 0755);
    if(rc == -1) {
        return -1;
    }    
    return 0;
}

int remove_root (char* root_path) {
    int rc;
    int check_valid = strncmp(root_path, "/tmp/tester-", 12);
    if(check_valid != 0){
        errno = EINVAL;
        return -1;
    }
    int command_length = 300;
    char command[command_length];
    rc = snprintf(command, command_length, "chmod -R u+rwx %s; rm -rf %s", root_path, root_path);
    if (rc < 0 || rc >= command_length) {
        errno = ENAMETOOLONG;
        return -1;
    }
    res result;
    rc = run_command("/dev/null", "/dev/null", "/dev/null", "/tmp", command, 60, &result);
    if(rc == -1) {
        return -1;
    }
    if(result.exit_code == 0 && result.exited == 1) {
        return 0;
    } else {
        return -1;
    }
}