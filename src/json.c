#include <stdio.h>
#include <errno.h>
#include <string.h>
#include "json.h"

static void add_json_string(FILE* file, char* str, size_t len) {
    fputc('"', file);
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char) str[i];
        switch (c) {
            case '"': 
                fputs("\\\"", file);
                break;
            case '\\':
                fputs("\\\\", file);
                break;
            case '\n':
                fputs("\\n", file);
                break;
            case '\r':
                fputs("\\r", file);
                break;
            case '\t':
                fputs("\\t", file);
                break;
            default:
                if(c < 32 || c >= 127) {
                    fprintf(file, "\\u%04x", c);
                } else {
                    fputc(c, file);
                }
        }
    }
    fputc('"', file);
}

int write_results_json(char* path, test_output* results, int count) {
    int rc;
    FILE* file = fopen(path, "we");
    if (file == NULL) {
        return -1;
    }

    fprintf(file, "{\"tests\": [\n");
    for (int i = 0; i < count; i++) {
        test_output* test = &results[i];
        fprintf(file, " {\"name\": ");
        add_json_string(file, test->name, strlen(test->name));
        fprintf(file, ", \"score\": %d, \"max_score\": %d, \"status\": \"%s\", \"output\": ", test->score, test->max_score, (test->passed ? "passed" : "failed"));
        if(test->output != NULL) {
            add_json_string(file, test->output->buf_addr, test->output->len);
        } else {
            fputs("\"\"", file);
        }
        if(i < count - 1) {
            fprintf(file, "},\n");
        } else {
            fprintf(file, "}\n");
        }
    }
    fprintf(file, "]}\n");

    int failed = ferror(file);
    int saved = errno;
    rc = fclose(file);
    if (rc != 0) {
        failed = 1;
        saved = errno;
    }
    if (failed != 0) {
        errno = saved;
        return -1;
    }
    return 0;
}