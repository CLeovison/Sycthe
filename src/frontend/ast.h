#ifndef SYCTHE_AST_H
#define SYCTHE_AST_H

#include "lexer.h"
#include <setjmp.h>

typedef struct Node Node;
typedef struct Type Type;
typedef struct Module Module;

typedef enum
{
    A_SCOPE,
    A_ACCESS,
    A_PROC,
    A_PARAM,
    A_TYPE_DECL,
    A_FIELD,
    A_TYPE,
    A_BLOCK,
    A_BIND,
    A_ASSIGN,
    A_STATEMENT,
    A_RETURN,
    A_IF,
    A_LOOP,
    A_SWITCH,
    A_CASE,
    A_JUMP,
    A_LATER,
    A_WHEN,
    A_NAME,
    A_LITERAL,
    A_UNARY,
    A_BINARY,
    A_CALL,
    A_MEMBER,
    A_INDEX,
    A_SLICE,
    A_COMPOSITE,
    A_PAIR,
    A_INTERPOLATE
} NodeKind;

typedef enum
{
    B_NONE,
    B_CAST,
    B_LEN,
    B_APPEND,
    B_DELETE,
    B_IS,
    B_AS,
    B_WRAP,
    B_LENGTH,
    B_BYTES
} Builtin;

struct Node
{
    NodeKind kind;
    Token token;
    TokenType op;
    // items/next form ordered child lists. Procedures use items for parameters,
    // left for the result type and body for the block. Slices use left[ right : body ].
    Node *left, *right, *body, *items, *next;

    // Filled by semantic analysis. Syntax links remain available to the backend.
    Type *type, *wrap;
    Node *binding;
    Module *module;
    Builtin builtin;
    unsigned id;
    bool known, writable;
    u64 number;
    String text;
};

struct Module
{
    const char *path;
    String source, name;
    Node *declarations;
    Module *next, *loaded;
    bool ready;
};

typedef struct
{
    Arena *arena;
    Module *modules, *root;
    Type *types;
    Node *entry;
    unsigned parameter_count;
    bool interpolation, collections;
    jmp_buf failure;
} Program;

void *ast_alloc(Program *program, size_t bytes);
void diagnostic(Program *program, Module *module, const u8 *at, const char *fmt, ...);

#endif
