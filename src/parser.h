#ifndef PARSER_H
#define PARSER_H

#include <stddef.h>
#include "spec.h"

void free_spec_contents(spec *s);

int parse_spec(char* path, spec* result_spec, char* error_message, size_t message_size);

#endif