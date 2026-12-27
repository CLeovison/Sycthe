#ifndef SYCTHE_SEMANTIC_H
#define SYCTHE_SEMANTIC_H
#include "ast.h"

typedef enum
{
    TY_VOID,
    TY_SIGNED,
    TY_UNSIGNED,
    TY_BOOL,
    TY_STRING,
    TY_FLOAT,
    TY_DOUBLE,
    TY_DECIMAL,
    TY_ENUM,
    TY_STRUCT,
    TY_UNION,
    TY_CONTRACT,
    TY_ARRAY,
    TY_SLICE,
    TY_MAP
} TypeKind;

struct Type
{
    TypeKind kind;
    unsigned bits;
    const char *name;
    Node *decl;
    Type *key, *element, *next;
    u64 count;
};

bool analyze_program(Program *program);
TokenType assignment_operator(TokenType op);

#endif
