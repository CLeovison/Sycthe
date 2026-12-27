#ifndef SYCTHE_C_BACKEND_H
#define SYCTHE_C_BACKEND_H
#include "../frontend/ast.h"
#include <stdio.h>
void emit_program(FILE *out, const Program *program);
#endif
