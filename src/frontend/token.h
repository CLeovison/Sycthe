#ifndef token_h
#define token_h

typedef enum
{
    // Modules

    TOKEN_ACCESS,
    TOKEN_SCOPE,

    /// Keyword
    TOKEN_PROC,
    TOKEN_IF,
    TOKEN_ELSE,
    TOKEN_FOR,
    TOKEN_RANGE,
    TOKEN_IN,
    TOKEN_SWITCH,
    TOKEN_CASE,
    TOKEN_BREAK,
    TOKEN_DEFAULT,
    TOKEN_RETURN,
    TOKEN_STRUCT,
    TOKEN_UNION,
    TOKEN_CONTRACT,
    TOKEN_ENUM,
    TOKEN_CONST,
    TOKEN_CONTINUE,

    // Data Type
    TOKEN_STRING,
    TOKEN_FLOAT,
    TOKEN_INT,
    TOKEN_BOOL,
    TOKEN_DECIMAL,
    TOKEN_DOUBLE,
    TOKEN_MAP,
    TOKEN_SIZED_INT,

    // Boolean
    TOKEN_TRUE,
    TOKEN_FALSE,

    // Refers to Defer in Some Language
    TOKEN_LATER,
    TOKEN_WHEN,

    // String Interpolation
    TOKEN_INTERP_START,
    TOKEN_STRING_CHUNK,
    TOKEN_STRING_LITERAL,
    TOKEN_INTERP_END,

    /// Literals
    /// Definition : a literal is a textual representation (notation) of a value as it is written in source code.
    TOKEN_IDENTIFIERS,

    TOKEN_NUMBER,
    TOKEN_FLOAT_LITERAL,
    TOKEN_DOUBLE_LITERAL,
    TOKEN_DECIMAL_LITERAL,

    // Single Character Token
    TOKEN_LEFT_PAREN,
    TOKEN_RIGHT_PAREN,
    TOKEN_RIGHT_BRACE,
    TOKEN_LEFT_BRACE,
    TOKEN_COMMA,
    TOKEN_DOT,
    TOKEN_PLUS,
    TOKEN_MINUS,
    TOKEN_STAR,
    TOKEN_SLASH,
    TOKEN_MODULO,
    TOKEN_SEMICOLON,
    TOKEN_AMP,
    TOKEN_BIT_OR,

    TOKEN_EQUAL,
    TOKEN_GREATER,
    TOKEN_LESS,
    TOKEN_COLON,
    TOKEN_DEFINE,
    TOKEN_RBRACKET,
    TOKEN_LBRACKET,

    // Comparison OPERATOR (Two Character Token)
    TOKEN_BANG_EQUAL,
    TOKEN_EQUAL_EQUAL,
    TOKEN_GREATER_EQUAL,
    TOKEN_LESS_EQUAL,
    TOKEN_MODULO_EQUAL,
    TOKEN_SLASH_EQUAL,
    TOKEN_STAR_EQUAL,
    TOKEN_MINUS_EQUAL,
    TOKEN_PLUS_EQUAL,

    // Logical Operator
    TOKEN_AND,
    TOKEN_OR,
    TOKEN_BANG,

    TOKEN_ERROR,
    TOKEN_EOF
} TokenType;

#endif
