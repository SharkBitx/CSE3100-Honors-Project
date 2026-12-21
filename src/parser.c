#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include "spec.h"
#include "parser.h"
#include "sandbox.h"

static int set_error_message(char* message_ptr, size_t message_size, int line_num, char* error_message) {
    snprintf(message_ptr, message_size, "line %d: %s", line_num, error_message);
    return -1;
}

static size_t trim_trailing_whitespace(char* line, size_t len) {
    while (len > 0 && (line[len - 1] == ' ' || line[len - 1] == '\t')) {
        len--;
    }
    line[len] = '\0';
    return len;
}

static int validate_setup(setup *s, char *error_message, size_t message_size, int line_num) {
    if (s->files.count == 0)
        return set_error_message(error_message, message_size, line_num, "Setup is missing files.");
    return 0;
}

static int validate_test(test* t, char* error_message, size_t message_size, int line_num) {
    if (t->test_name == NULL) {
        return set_error_message(error_message, message_size, line_num, "Test is missing test_name.");
    }
    if (t->command == NULL) {
        return set_error_message(error_message, message_size, line_num, "Test is missing command.");
    }
    if (t->files.count == 0) {
        return set_error_message(error_message, message_size, line_num, "Test is missing files.");
    }
    if (t->expected == NULL && t->expected_output_file == NULL && t->expected_produced_files.count == 0 && !t->check_expected_exit) {
        return set_error_message(error_message, message_size, line_num, "Test needs expected, expected_output, expected_files or expected_exit.");
    }
    if (t->expected != NULL && t->expected_output_file != NULL) {
        return set_error_message(error_message, message_size, line_num, "Test cannot have both expected and expected_output.");
    }
    if (t->input != NULL && t->input_file != NULL) {
        return set_error_message(error_message, message_size, line_num, "Test cannot have both input and input_file.");
    }
    return 0;
}

static int parse_int(char* s, int min, int max, int* out) {
    if (*s == '\0') {
        return -1;
    }
    char* end;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (errno == ERANGE || *end != '\0' || v < min || v > max) {
        return -1;
    }
    *out = (int)v;
    return 0;
}

static int parse_names(char* value, f_list* list, char *error_message, size_t message_size, int line_num) {
    if (list->count > 0) {
        return set_error_message(error_message, message_size, line_num, "Duplicate files field.");
    }
    if (*value == '\0') {
        return set_error_message(error_message, message_size, line_num, "Expected at least one file name.");
    }
    char* save;
    for (char *name = strtok_r(value, " \t", &save); name != NULL; name = strtok_r(NULL, " \t", &save)) {
        if (!valid_filename(name)) {
            return set_error_message(error_message, message_size, line_num, "Invalid file name, no '/', '.' or '..').");
        }
        for (int i = 0; i < list->count; i++) {
            if (strcmp(list->file_names[i], name) == 0) {
                return set_error_message(error_message, message_size, line_num, "File listed twice.");
            }
        }
        if (list->count == MAX_FILES) {
            return set_error_message(error_message, message_size, line_num, "Reached file limit.");
        }
        if ((list->file_names[list->count] = strdup(name)) == NULL) {
            return set_error_message(error_message, message_size, line_num, "Error during string memory allocation.");
        }
        list->count++;
    }
    return 0;
}

static int validate_endtag(char* tag) {
    if(*tag == '\0') return -1;
    while(*tag) {
        if(!((*tag >='A' && *tag <= 'Z') || (*tag >= 'a' && * tag <= 'z') || (*tag == '_'))) {
            return -1;
        }
        tag++;
    }
    return 0;
}

static int start_heredoc(char* value, g_buf** target, char** tag, char* error_message, size_t message_size, int line_num) {
    if (*target != NULL) {
        return set_error_message(error_message, message_size, line_num, "Duplicate field.");
    }
    if (strncmp(value, "<<", 2) != 0 || (validate_endtag(value + 2) == -1)) {
        return set_error_message(error_message, message_size, line_num, "Expected <<TAG (letters and underscores only).");
    }
    char* copy = strdup(value + 2);
    g_buf* b = init_buffer();
    if (copy == NULL || b == NULL) {
        free(copy); 
        free_buffer(b);
        return set_error_message(error_message, message_size, line_num, "Error during heredoc buffer initialization.");
    }
    free(*tag);
    *tag = copy;
    *target = b;
    return 0;
}


static void free_list(f_list *l) {
    for (int i = 0; i < l->count; i++) {
        free(l->file_names[i]);
    }
    l->count = 0;
}

void free_spec_contents(spec *s) {
    for (int i = 0; i < s->test_count; i++) {
        test *t = &s->tests[i];
        free(t->test_name);
        free(t->command);
        free(t->input_file);
        free(t->expected_output_file);
        free_list(&t->files);
        free_list(&t->expected_produced_files);
        free_buffer(t->input);
        free_buffer(t->expected);
    }
    free(s->tests);
    if (s->spec_setup != NULL) {
        free_list(&s->spec_setup->files);
        free_buffer(s->spec_setup->commands);
        free(s->spec_setup);
    }
    memset(s, 0, sizeof *s);
}

void split_key_value(char* line, char** key, char** value) {
    *key = line;
    char* separator = strpbrk(line, " \t");
    if (separator == NULL) {
        *value = line + strlen(line);
        return;
    }
    *separator = '\0';
    separator++;
    while(*separator == ' ' || *separator == '\t') {
        separator++;
    }
    *value = separator;
}

int parse_spec(char* path, spec* result_spec, char* error_message, size_t message_size) {
    int line_num = 0;
    int rc = 0;
    memset(result_spec, 0, sizeof(spec));
    FILE* spec_fp = fopen(path, "re");
    if(spec_fp == NULL) {
        set_error_message(error_message, message_size, line_num, "Spec file failed to open.");
        return -1;
    }
    enum states {OUT, SETUP, TEST};
    enum states state = OUT;
    test* cur_test = NULL;
    char* line = NULL;
    size_t line_size = 0;
    ssize_t len = 0;
    int heredoc = 0;
    char* tag = NULL;
    g_buf* heredoc_ptr = NULL;
    int heredoc_line = 0;

    while((len = getline(&line, &line_size, spec_fp)) != -1 ) {
        line_num++;
        if(len > 0 && line[len - 1] == '\n') {
            len--;
            line[len] = '\0';
        }
        if(len > 0 && line[len - 1] == '\r') {
            len--;
            line[len] = '\0';
        }

        if(strlen(line) < (size_t)len) {
            rc = set_error_message(error_message, message_size, line_num, "Line contains NULL byte before end of line");
            break;
        }

        if(heredoc) {
            size_t trimmed_length = (size_t) len;
            while (trimmed_length > 0 && (line[trimmed_length - 1] == ' ' || line[trimmed_length - 1] == '\t')) {
                trimmed_length--;
            }
            if(trimmed_length == strlen(tag) && memcmp(line, tag, trimmed_length) == 0) {
                heredoc = 0;
            } else {
                if(append_bytes(heredoc_ptr, line, len) == -1 || append_byte(heredoc_ptr, '\n') == -1) {
                    rc = set_error_message(error_message, message_size, line_num, "Out of memory when parsing");
                    break;
                }
            }
            continue;
        }
        
        size_t trimmed_length = trim_trailing_whitespace(line, len);
        if(trimmed_length == 0) {
            continue;
        }
        if(line[0] == ' ' || line[0] == '\t') {
            rc = set_error_message(error_message, message_size, line_num, "Line contains indentation");
            break;
        }
        
        char* key, *value;
        split_key_value(line, &key, &value);
        if(state == OUT) {
            if(strcmp(key, "setup") == 0) {                                                                                 //not in section
                if(*value != '\0') {
                    rc = set_error_message(error_message, message_size, line_num, "Setup keyword has no value.");
                    break;                    
                } else if(result_spec->spec_setup != NULL) {
                    rc = set_error_message(error_message, message_size, line_num, "Only one setup section allowed.");
                    break;                    
                }
                result_spec->spec_setup = calloc(1, sizeof(setup));
                if(result_spec->spec_setup == NULL) {
                    rc = set_error_message(error_message, message_size, line_num, "Calloc failed during test parsing.");
                    break;   
                }
                result_spec->spec_setup->timeout = 120;
                state = SETUP;
            } else if (strcmp(key, "test") == 0) {
                if(*value != '\0') {
                    rc = set_error_message(error_message, message_size, line_num, "Test keyword has no value.");
                    break;     
                } if (result_spec->test_count == result_spec->test_cap) {
                    int new_cap = 0;
                    if(result_spec->test_cap) {
                        new_cap = result_spec->test_cap * 2;
                    } else {
                        new_cap = 4;
                    }
                    test* new_test_array = realloc(result_spec->tests, new_cap * sizeof(test));
                    if(new_test_array == NULL) {
                        rc = set_error_message(error_message, message_size, line_num, "Realloc failed during test parsing.");
                        break;     
                    }
                    result_spec->tests = new_test_array;
                    result_spec->test_cap = new_cap;
                }
                cur_test = &result_spec->tests[result_spec->test_count];
                result_spec->test_count++;
                memset(cur_test, 0, sizeof(*cur_test));
                cur_test->timeout = 120;
                cur_test->spec_line = line_num;
                state = TEST;
            } else {
                rc = set_error_message(error_message, message_size, line_num, "Text outside of section.");
                break;   
            }
        } else if (state == SETUP) {                                                                                        //setup section
            if (strcmp(key, "setup_end") == 0) {
                rc = validate_setup(result_spec->spec_setup, error_message, message_size, line_num);
                if(rc == -1) {
                    break;
                }
                state = OUT;
            } else if(strcmp(key, "commands") == 0) {
                rc = start_heredoc(value, &result_spec->spec_setup->commands, &tag, error_message, message_size, line_num);
                if(rc == -1) {
                    break;
                }
                heredoc_ptr = result_spec->spec_setup->commands;
                heredoc = 1;
                heredoc_line = line_num;
            } else if(strcmp(key, "timeout") == 0) {
                int timeout = 0;
                rc = parse_int(value, 0, 100000, &timeout);
                if(rc == -1) {
                    rc = set_error_message(error_message, message_size, line_num, "Invalid timeout value.");
                }
                if(timeout == 0) {
                    rc = set_error_message(error_message, message_size, line_num, "Invalid timeout value.");
                    break;  
                } else {
                    result_spec->spec_setup->timeout = timeout;
                }
            } else if(strcmp(key, "files") == 0) {
                rc = parse_names(value, &result_spec->spec_setup->files, error_message, message_size, line_num);
                if(rc == -1) {
                    break;
                }
            } else {
                rc = set_error_message(error_message, message_size, line_num, "Unknown keyword in section.");
                break;
            }
        } else {                                                                                                    //test section
            if(strcmp(key, "test_end") == 0) {
                rc = validate_test(cur_test, error_message, message_size, line_num);
                if (rc == -1) {
                    break;
                }
                state = OUT;
            } else if(strcmp(key, "test_name") == 0) {
                if(cur_test->test_name) {
                    rc = set_error_message(error_message, message_size, line_num, "Test name already set.");
                    break;
                } else if(*value == '\0') {
                    rc = set_error_message(error_message, message_size, line_num, "Value is empty.");
                    break;
                }
                for(int i = 0; i<result_spec->test_count - 1; i++) {
                    if(strcmp(value, result_spec->tests[i].test_name) == 0) {
                        rc = set_error_message(error_message, message_size, line_num, "Duplicate test name.");
                    }
                }
                if(rc == -1) {
                    break;
                }
                cur_test->test_name = strdup(value);
                if(cur_test->test_name == NULL) {
                    rc = set_error_message(error_message, message_size, line_num, "Error during strdup of test name.");
                    break;
                }
            } else if (strcmp(key, "expected") == 0) {
                rc = start_heredoc(value, &cur_test->expected, &tag, error_message, message_size, line_num);
                if(rc == -1) {
                    break;
                }
                heredoc_ptr = cur_test->expected;
                heredoc=1;
                heredoc_line = line_num;
            } else if(strcmp(key, "timeout") == 0) {
                int timeout = 0;
                rc = parse_int(value, 0, 100000, &timeout);
                if(rc == -1) {
                    rc = set_error_message(error_message, message_size, line_num, "Invalid timeout value.");
                }
                if(timeout == 0) {
                    rc = set_error_message(error_message, message_size, line_num, "Invalid timeout value.");
                    break;  
                } else {
                    cur_test->timeout = timeout;
                }
            } else if(strcmp(key, "command") == 0) {
                if(*value == '\0') {
                    rc = set_error_message(error_message, message_size, line_num, "No command provided.");
                    break;
                }
                if(cur_test->command != NULL) {
                    rc = set_error_message(error_message, message_size, line_num, "Duplicate command.");
                    break;
                }
                cur_test->command = strdup(value);
                if (cur_test->command == NULL) {
                    rc = set_error_message(error_message, message_size, line_num, "Error during command string initialization.");
                    break;
                }
            } else if(strcmp(key, "files") == 0) {
                rc = parse_names(value, &cur_test->files, error_message, message_size, line_num);
                if(rc == -1) {
                    break;
                }
            } else if(strcmp(key, "expected_files") == 0) {
                rc = parse_names(value, &cur_test->expected_produced_files, error_message, message_size, line_num);
                if (rc == -1) {
                    break;
                }
            } else if (strcmp(key, "input") == 0) {
                rc = start_heredoc(value, &cur_test->input, &tag, error_message, message_size, line_num);
                if(rc == -1) {
                    break;
                }
                heredoc_ptr = cur_test->input;
                heredoc=1;
                heredoc_line = line_num; 
            } else if(strcmp(key, "points") == 0) {
                int points;
                rc = parse_int(value, 0, 100000, &points);
                if (rc == -1) {
                    rc = set_error_message(error_message, message_size, line_num, "Invalid points value.");
                    break;
                }
                cur_test->points = points;
            } else if(strcmp(key, "expected_exit") == 0) {
                int exit_code;
                if(cur_test->check_expected_exit == 1) {
                    rc = set_error_message(error_message, message_size, line_num, "Duplicate exit code.");
                    break;
                }
                rc = parse_int(value, 0, 255, &exit_code);
                if(rc == -1) {
                    rc = set_error_message(error_message, message_size, line_num, "Invalid exit code.");
                    break;    
                }
                cur_test->check_expected_exit = 1;
                cur_test->expected_exit_code = exit_code;
            } else if(strcmp(key, "input_file") == 0) {
                if(*value == '\0') {
                    rc = set_error_message(error_message, message_size, line_num, "No file provided.");
                    break;
                }
                if(cur_test->input_file != NULL) {
                    rc = set_error_message(error_message, message_size, line_num, "Duplicate input file.");
                    break;
                }
                if(!valid_filename(value)) {
                    rc = set_error_message(error_message, message_size, line_num, "Invalid filename.");
                    break;
                }
                cur_test->input_file = strdup(value);
                if (cur_test->input_file == NULL) {
                    rc = set_error_message(error_message, message_size, line_num, "Error during input file string initialization.");
                    break;
                }
            } else if(strcmp(key, "expected_output") == 0) {
                if(*value == '\0') {
                    rc = set_error_message(error_message, message_size, line_num, "No file provided.");
                    break;
                }
                if(cur_test->expected_output_file != NULL) {
                    rc = set_error_message(error_message, message_size, line_num, "Duplicate expected output file.");
                    break;
                }
                if(!valid_filename(value)) {
                    rc = set_error_message(error_message, message_size, line_num, "Invalid filename.");
                    break;
                }
                cur_test->expected_output_file = strdup(value);
                if (cur_test->expected_output_file == NULL) {
                    rc = set_error_message(error_message, message_size, line_num, "Error during expected output file string initialization.");
                    break;
                }
            } else {
                rc = set_error_message(error_message, message_size, line_num, "Unknown keyword in section.");
                break;
            }
        }
    }
    if(ferror(spec_fp) && rc == 0) {
        rc = set_error_message(error_message, message_size, line_num, "Error reading spec file.");
    }
    if(rc == 0) {
        if (heredoc == 1) {
            rc = set_error_message(error_message, message_size, heredoc_line, "Heredoc never reached end tag.");
        }
        else if (state == TEST)
            rc = set_error_message(error_message, message_size, cur_test->spec_line, "Test has no test_end.");
        else if (state == SETUP)
            rc = set_error_message(error_message, message_size, line_num, "Setup has no setup_end.");
        else if (result_spec->spec_setup == NULL)
            rc = set_error_message(error_message, message_size, line_num, "Spec has no setup section.");
        else if (result_spec->test_count == 0)
            rc = set_error_message(error_message, message_size, line_num, "Spec has no tests.");
    }

    free(line);
    free(tag);
    fclose(spec_fp);
    if(rc == -1) {
        free_spec_contents(result_spec);
        return -1;
    }
    return 0;
}

