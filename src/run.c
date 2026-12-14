#include <unistd.h>
#include <time.h>
#include <fcntl.h>
#include <stdlib.h>
#include "spec.h"

int run_command(char* in_path, char* out_path, char* err_path, char* sandbox_path, test* t, res* ) {
    
    pid_t a = fork();
    if(a == 0) {
        int rc_child;
        int stdin_fd = open(in_path, O_RDONLY | O_CLOEXEC);
        if(stdin_fd == -1) {
            return -1;
        }
        int stdout_fd = open(out_path, O_RDONLY | O_CLOEXEC);
        if(stdout_fd == -1) {
            return -1;
        }
        int stderr_fd = open(err_path, O_RDONLY | O_CLOEXEC);
        if(stderr_fd == -1) {
            return -1;
        }
        rc_child = dup2(stdin_fd, 0);
        if(rc_child == -1) {
            return -1;
        }
        rc_child = dup2(stdout_fd, 1);
        if(rc_child == -1) {
            return -1;
        }
        dup2(stderr_fd, 2);
        close(stdin_fd);
        close(stdout_fd);
        close(stderr_fd);
        char * argv[] = {"sh", "-c", t->command, NULL};
        execvp(argv[0], argv);
        exit(-1);
    } else if (a == -1) {
        return -1;
    } else {
        
    }
}
