#ifndef PARSER_H
#define PARSER_H

#include <stddef.h>
#include "spec.h"
#include "buffer.h"

int set_error_message(char* message_ptr, size_t message_size, int line_num, char* error_message);

size_t trim_trailing_whitespace(char* line, size_t len);

int validate_setup(setup *s, char *error_message, size_t message_size, int line_num);

int validate_test(test* t, char* error_message, size_t message_size, int line_num);

int parse_int(char* s, int min, int max, int* out);

int parse_names(char* value, f_list* list, char *error_message, size_t message_size, int line_num);

int validate_endtag(char* tag);

int start_heredoc(char* value, g_buf** target, char** tag, char* error_message, size_t message_size, int line_num);

void free_list(f_list *l);

void free_spec_contents(spec *s);

void split_key_value(char* line, char** key, char** value);

int parse_spec(char* path, spec* result_spec, char* error_message, size_t message_size);

#endif