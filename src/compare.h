#ifndef COMPARE_H
#define COMPARE_H

#include <stddef.h>
#include "buffer.h"
#include "spec.h"
#include "run.h"

int compare_result(test* t, res* r, char* stdout_path, char* files_dir, char* sandbox_dir, char* pass_fail_reason, size_t reason_size);

#endif