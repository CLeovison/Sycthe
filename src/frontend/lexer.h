#ifndef LEXER_H
#define LEXER_H

#include "token.h"
#include "../core/string/strings.h"
#include <stddef.h>
/*
 * The lexer walks through the source as it looks for tokens.
 * `start` marks the token it's reading; `position` points to the next byte
 * to check.
 */
typedef struct
{
    const u8 *start;    /* Beginning of the token being scanned. */
    const u8 *position; /* Next byte the lexer will examine. */
    const u8 *end;      /* One byte past the end of the source. */
    size_t line;        /* Current line number, starting at 1. */
    const char *error;
    unsigned braces;
    unsigned interpolation[16];
    unsigned nesting;
} Lexer;

/*
 * A token is one piece of source code, like a name, number, or operator.
 * `text` borrows a slice of the source.
 */
typedef struct
{
    TokenType type; /* What kind of token this is, such as a name or number. */
    String text;
    size_t line; /* Line where this token starts. */
    u8 radix; /* Numeric base for integer literals. */
} Token;

bool lexer_init(Lexer *lexer, String source);
Token lexer_next(Lexer *lexer);

#endif
