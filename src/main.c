#include <stdio.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <sys/stat.h>
#include <stdlib.h>
#include "compare.h"
#include "spec.h"
#include "parser.h"
#include "sandbox.h"
#include "run.h"
#include "json.h"

#define OUTPUT_CAP 4096

static int join_path(char* output, size_t output_size, char* dir, char* name) {
    int rc = 0;
    rc = snprintf(output, output_size, "%s/%s", dir, name);
    if (rc < 0 || (size_t)rc >= output_size) {
        errno = ENAMETOOLONG;
        return -1;
    }
    return 0;
}

static int write_file(char* path, char* data, size_t len) {
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd == -1) {
        return -1;
    }
    size_t written = 0;
    while (written < len) {
        ssize_t w = write(fd, data + written, len - written);
        if (w == -1) {
            if (errno == EINTR) {
                continue;
            }
            int saved = errno;
            close(fd);
            errno = saved;
            return -1;
        }
        written += (size_t)w;
    }
    int rc = close(fd);
    if (rc == -1) {
        return -1;
    }
    return 0;
}

static int append_text(g_buf* buf, char* text) {
    return append_bytes(buf, text, strlen(text));
}

static int append_capped_file(g_buf* out, char* label, char* path) {
    if (append_text(out, label) == -1) {
        return -1;
    }
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    struct stat st;
    if (fd == -1 || fstat(fd, &st) == -1 || !S_ISREG(st.st_mode)) {
        if (fd != -1) {
            close(fd);
        }
        return append_text(out, "(file unavailable)\n");
    }
    g_buf* content = init_buffer();
    if (content == NULL || append_file_fd(content, fd) == -1) {
        free_buffer(content);
        close(fd);
        return append_text(out, "(file unreadable)\n");
    }
    close(fd);

    size_t shown;
    if (content->len < OUTPUT_CAP) {
        shown = content->len;
    } else {
        shown = OUTPUT_CAP;
    }
    int rc;
    rc = append_bytes(out, content->buf_addr, shown);
    if (rc == 0 && content->len > OUTPUT_CAP) {
        char note[100];
        snprintf(note, sizeof note, "\n...[truncated, %zu bytes total]\n", content->len);
        rc = append_text(out, note);
    }
    free_buffer(content);
    return rc;
}

static int run_setup(setup* setup, char* root, char* files_dir, g_buf* message) {
    char src_path[300];
    char dst_path[300];
    char line[500];
    int rc;

    for (int i = 0; i < setup->files.count; i++) {
        char* name = setup->files.file_names[i];
        rc = join_path(src_path, sizeof(src_path), ".", name);
        if(rc == -1) {
            snprintf(line, sizeof line, "Setup failed: could not copy '%s': %s\n", name, strerror(errno));
            append_text(message, line);
            return -1;
        }
        rc = join_path(dst_path, sizeof(dst_path), files_dir, name);
        if(rc == -1) {
            snprintf(line, sizeof line, "Setup failed: could not copy '%s': %s\n", name, strerror(errno));
            append_text(message, line);
            return -1;
        }
        rc = copy_file(src_path, dst_path);
        if(rc == -1) {
            snprintf(line, sizeof line, "Setup failed: could not copy '%s': %s\n", name, strerror(errno));
            append_text(message, line);
            return -1;
        }
    }

    if (setup->commands == NULL || setup->commands->len == 0) {
        return 0;
    }

    char* all = malloc(setup->commands->len + 1);
    if (all == NULL) {
        append_text(message, "Setup failed: failed commands string initialization\n");
        return -1;
    }
    memcpy(all, setup->commands->buf_addr, setup->commands->len);
    all[setup->commands->len] = '\0';

    char out_path[300];
    char err_path[300];
    rc = join_path(out_path, sizeof(out_path), root, "setup_stdout.txt");
    if(rc == -1) {
        free(all);
        append_text(message, "Setup failed: stdout path error\n");
        return -1;
    }
    rc = join_path(err_path, sizeof(err_path), root, "setup_stderr.txt");
    if(rc == -1) {
        free(all);
        append_text(message, "Setup failed: stderr path error\n");
        return -1;
    }

    rc = 0;
    char* save;
    for (char* command = strtok_r(all, "\n", &save); command != NULL; command = strtok_r(NULL, "\n", &save)) {
        res result;
        if (run_command("/dev/null", out_path, err_path, files_dir, command, setup->timeout, &result) == -1) {
            snprintf(line, sizeof line, "Setup failed: could not run '%s': %s\n", command, strerror(errno));
            append_text(message, line);
            rc = -1;
            break;
        }
        if (result.timed_out) {
            snprintf(line, sizeof line, "Setup failed: '%s' timed out after %d seconds\n", command, setup->timeout);
        } else if (result.signal != 0) {
            snprintf(line, sizeof line, "Setup failed: '%s' was killed by signal %d: %s\n", command, result.signal, strsignal(result.signal));
        } else if (result.exit_code != 0) {
            snprintf(line, sizeof line, "Setup failed: '%s' exited with code %d\n", command, result.exit_code);
        } else {
            continue;
        }
        append_text(message, line);
        append_capped_file(message, "   --- setup stderr ---   \n", err_path);
        rc = -1;
        break;
    }
    free(all);
    return rc;
}

static int run_test(test* test, int n, char* root_path, char* files_dir, test_output* result) {
    int rc;
    result->passed = 0;
    result->score = 0;
    char test_dir[300];
    char sandbox_dir[300];
    char error_message[500];
    rc = make_test_dir(root_path, n, test_dir, 300, sandbox_dir, 300);
    if(rc == -1) {
        snprintf(error_message, sizeof(error_message), "Error during test directory creation: %s\n", strerror(errno));
        append_text(result->output, error_message);
        return -1;
    }
    for(int i = 0; i < test->files.count; i++) {
        char file_path[300];
        char sandbox_path[300];
        rc = join_path(file_path, 300, files_dir, test->files.file_names[i]);
        if(rc == -1) {
            snprintf(error_message, sizeof(error_message), "Error during path joining: %s\n", strerror(errno));
            append_text(result->output, error_message);
            return -1;
        }
        rc = join_path(sandbox_path, 300, sandbox_dir, test->files.file_names[i]);
        if(rc == -1) {
            snprintf(error_message, sizeof(error_message), "Error during test directory creation: %s\n", strerror(errno));
            append_text(result->output, error_message);
            return -1;
        }
        rc = copy_file(file_path, sandbox_path);
        if(rc == -1) {
            snprintf(error_message, sizeof(error_message), "Required file '%s' is not available: %s",test->files.file_names[i], strerror(errno));
            append_text(result->output, error_message);
            return -1;
        }
    }
    char stdin_path[300];
    rc = join_path(stdin_path, 300, test_dir, "stdin.txt");
    if(rc == -1) {
        snprintf(error_message, sizeof(error_message), "Error during path joining: %s\n", strerror(errno));
        append_text(result->output, error_message);
        return -1;
    }
    if(test->input != NULL) {
        rc = write_file(stdin_path, test->input->buf_addr, test->input->len);
        if(rc == -1) {
            snprintf(error_message, sizeof(error_message), "Error writing %s: %s\n", stdin_path, strerror(errno));
            append_text(result->output, error_message);
            return -1;
        }
    } else if (test->input_file != NULL) {
        rc = join_path(stdin_path, 300, files_dir, test->input_file);
        if(rc == -1) {
            snprintf(error_message, sizeof(error_message), "Error joining path: %s\n", strerror(errno));
            append_text(result->output, error_message);
            return -1;
        }
    } else {
        snprintf(stdin_path, sizeof(stdin_path), "/dev/null");
    }
    char stdout_path[300];
    rc = join_path(stdout_path, 300, test_dir, "stdout.txt");
    if(rc == -1) {
        snprintf(error_message, sizeof(error_message), "Error joining path: %s\n", strerror(errno));
        append_text(result->output, error_message);
        return -1;
    }
    char stderr_path[300];
    rc = join_path(stderr_path, 300, test_dir, "stderr.txt");
    if(rc == -1) {
        snprintf(error_message, sizeof(error_message), "Error joining path: %s\n", strerror(errno));
        append_text(result->output, error_message);
        return -1;
    }
    res output;
    rc = run_command(stdin_path, stdout_path, stderr_path, sandbox_dir, test->command, test->timeout, &output);
    if(rc == -1) {
        char text[] = "Internal error.";
        append_bytes(result->output, text, strlen(text));
        return -1;
    }
    char pass_fail_reason[500];
    int pass_fail = compare_result(test, &output, stdout_path, files_dir, sandbox_dir, pass_fail_reason, sizeof(pass_fail_reason));
    if(pass_fail == 1) {
        result->passed = 1;
        result->score = test->points;
        rc = append_capped_file(result->output, "   --- stdout ---   \n", stdout_path);
        if(rc == -1) {
            return -1;
        }
    } else if (pass_fail == 0 || pass_fail == -1) {
        rc = append_text(result->output, pass_fail_reason);
        if(rc == -1) {
            return -1;
        }
        rc = append_text(result->output, "\n");
        if(pass_fail == -1) {
            rc = append_capped_file(result->output, "Internal error. \n\n   --- stdout ---   \n", stdout_path);
            if(rc == -1) {
                return -1;
            }
            rc = append_capped_file(result->output, "Internal error. \n\n   --- stderr ---   \n", stderr_path);
            if(rc == -1) {
                return -1;
            }
        } else {
            rc = append_capped_file(result->output, "   --- stdout ---   \n", stdout_path);
            if(rc == -1) {
                return -1;
            }
            rc = append_capped_file(result->output, "\n   --- stderr ---   \n", stderr_path);
            if(rc == -1) {
                return -1;
            }
        }
    }
    return 0;

}

int main(int argc, char* argv[]){
    if(argc != 2) {
        fprintf(stderr, "Usage: %s <spec_file>\n", argv[0]);
        return 2;
    }
    int rc;
    spec spec;
    char error_message[500];
    rc = parse_spec(argv[1], &spec, error_message, sizeof(error_message));
    if(rc == -1) {
        g_buf* spec_error = init_buffer();
        if (spec_error != NULL) {
            append_text(spec_error, error_message);
        } 
        test_output error_out;
        error_out.max_score = 0;
        error_out.score = 0;
        error_out.passed = 0;
        error_out.name = "Spec Error";
        error_out.output = spec_error;
        write_results_json("results.json", &error_out, 1);
        free_buffer(spec_error);
        return 1;
    }

    test_output* results = calloc(spec.test_count, sizeof(test_output));
    if(results == NULL) {
        fprintf(stderr, "Calloc failed for test result structures.\n");
        return 1;
    }
    for(int i = 0; i < spec.test_count; i++) {
        results[i].name = spec.tests[i].test_name;
        results[i].max_score = spec.tests[i].points;
        results[i].output = init_buffer();
        if(results[i].output == NULL) {
            fprintf(stderr, "Error allocating buffer.\n");
            return 1;
        }
    }
    
    char root_dir[300];
    rc = create_root_dir(root_dir, sizeof(root_dir));
    if(rc == -1) {
        remove_root(root_dir);
        fprintf(stderr, "Error creating temporary directory.\n");
        return 1;
    }
    char files_dir[300];
    rc = snprintf(files_dir, sizeof(files_dir), "%s/files", root_dir);
    if(rc < 0) {
        fprintf(stderr, "Error creating file directory path.\n");
        return 1;
    }
    g_buf* setup_message = init_buffer();
    if(setup_message == NULL) {
        fprintf(stderr, "Error initiating buffer.\n");
        return 1;
    }
    int valid_setup;
    valid_setup = run_setup(spec.spec_setup, root_dir, files_dir, setup_message);
    for(int i = 0; i < spec.test_count; i++) {
        if(valid_setup == -1){ 
            append_bytes(results[i].output, setup_message->buf_addr, setup_message->len);
        } else {
            rc = run_test(&spec.tests[i], i, root_dir, files_dir, &results[i]);
        }
    }
    rc = write_results_json("results.json", results, spec.test_count);
    remove_root(root_dir);  
    free_buffer(setup_message);
    for(int i = 0; i < spec.test_count; i++) {
        free_buffer(results[i].output);
    }
    free(results);
    free_spec_contents(&spec);
    if(rc == -1) {
        fprintf(stderr, "results.json file failed to generate.\n");
        return 1;
    }
    return 0;
}






