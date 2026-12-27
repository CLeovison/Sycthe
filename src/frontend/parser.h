#ifndef PARSER_H
#define PARSER_H

#include "ast.h"

bool parse_program(Arena *arena, const char *path, Program *program);

#endif
