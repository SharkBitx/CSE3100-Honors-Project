#include <unistd.h>
#include <time.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <errno.h>
#include <signal.h>
#include <sys/resource.h>
#include "run.h"

static double current_time(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

int run_command(char* in_path, char* out_path, char* err_path, char* sandbox_path, char* command, int timeout_sec, res* result) {
    result->exited = 0;
    result->exit_code = 0;
    result->signal = 0;
    result->elapsed_sec = 0;
    result->timed_out = 0;
    double start = current_time();
    pid_t a = fork();
    if(a == 0) {
        int rc_child;
        rc_child = setpgid(0, 0);
        if(rc_child == -1) {
            _exit(126);
        }
        int stdin_fd = open(in_path, O_RDONLY);
        if(stdin_fd == -1) {
            _exit(126);
        }
        int stdout_fd = open(out_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if(stdout_fd == -1) {
            _exit(126);
        }
        int stderr_fd = open(err_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if(stderr_fd == -1) {
            _exit(126);
        }
        rc_child = chdir(sandbox_path);
        if(rc_child == -1) {
            _exit(126);
        }
        rc_child = dup2(stdin_fd, 0);
        if(rc_child == -1) {
            _exit(126);
        }
        rc_child = dup2(stdout_fd, 1);
        if(rc_child == -1) {
            _exit(126);
        }
        rc_child = dup2(stderr_fd, 2);
        if(rc_child == -1) {
            _exit(126);
        }
        rc_child = close(stdin_fd);
        if(rc_child == -1) {
            _exit(126);
        }
        rc_child = close(stdout_fd);
        if(rc_child == -1) {
            _exit(126);
        }
        rc_child = close(stderr_fd);
        if(rc_child == -1) {
            _exit(126);
        }
        char * argv[] = {"sh", "-c", command, NULL};
        struct rlimit lim;
        lim.rlim_cur = MAX_FILE_BYTES;
        lim.rlim_max = MAX_FILE_BYTES;
        rc_child = setrlimit(RLIMIT_FSIZE, &lim);
        if (rc_child == -1) {
            _exit(126);
        }
        execvp(argv[0], argv);
        _exit(127);
    } else if (a == -1) {
        return -1;
    } else {
        double deadline = start + (double)timeout_sec;
        int status;
        pid_t pid = a;
        int rc;
        setpgid(pid, pid);
        while(1) {
            rc = waitpid(pid, &status, WNOHANG);
            if (rc == pid) {
                break;
            } else if(rc == -1) {
                if (errno == EINTR) {
                    continue;
                }
                return -1;
            } else if (rc == 0) {
                if (current_time() >= deadline) {
                    kill(-pid, SIGKILL);
                    while (waitpid(pid, &status, 0) == -1 && errno == EINTR);
                    result->timed_out = 1;
                    break;
                }
                struct timespec wait_delay;
                wait_delay.tv_nsec = 5000000;
                wait_delay.tv_sec = 0;
                nanosleep(&wait_delay, NULL);
            }
        }
        result->elapsed_sec = current_time() - start;
        kill(-pid, SIGKILL);

        if(WIFEXITED(status)) {
            result->exited = 1;
            result->exit_code = WEXITSTATUS(status);
        } else if (WIFSIGNALED(status)) {
            result->signal = WTERMSIG(status);
        }
        return 0;
    }
}
