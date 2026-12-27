#include "../src/frontend/lexer.h"
#include <assert.h>

int main(void)
{
    Lexer lexer;
    String source = STRING_LITERAL(
        "scope access proc if else for in range switch case break default return "
        "struct union contract enum const later when continue int bool true false "
        "string float double decimal v11 v2 v22 Float returnValue "
        "/* a\n /* ignored */\n */ 1 1.5 1.5f 1.5d [ ]");
    TokenType expected[] = {
        TOKEN_SCOPE, TOKEN_ACCESS, TOKEN_PROC, TOKEN_IF, TOKEN_ELSE, TOKEN_FOR,
        TOKEN_IN, TOKEN_RANGE, TOKEN_SWITCH, TOKEN_CASE, TOKEN_BREAK, TOKEN_DEFAULT,
        TOKEN_RETURN, TOKEN_STRUCT, TOKEN_UNION, TOKEN_CONTRACT, TOKEN_ENUM,
        TOKEN_CONST, TOKEN_LATER, TOKEN_WHEN, TOKEN_CONTINUE, TOKEN_INT,
        TOKEN_BOOL, TOKEN_TRUE, TOKEN_FALSE, TOKEN_STRING, TOKEN_FLOAT,
        TOKEN_DOUBLE, TOKEN_DECIMAL, TOKEN_IDENTIFIERS, TOKEN_IDENTIFIERS,
        TOKEN_IDENTIFIERS, TOKEN_IDENTIFIERS, TOKEN_IDENTIFIERS, TOKEN_NUMBER,
        TOKEN_DOUBLE_LITERAL, TOKEN_FLOAT_LITERAL, TOKEN_DECIMAL_LITERAL,
        TOKEN_LBRACKET, TOKEN_RBRACKET, TOKEN_EOF
    };
    assert(lexer_init(&lexer, source));
    for (size_t i = 0; i < sizeof(expected) / sizeof(*expected); i++)
    {
        Token t = lexer_next(&lexer);
        assert(t.type == expected[i]);
        if (t.type == TOKEN_NUMBER) assert(t.line == 3);
    }
    assert(lexer_init(&lexer, STRING_LITERAL("\n/* outer\n/* inner */")));
    Token bad = lexer_next(&lexer);
    assert(bad.type == TOKEN_ERROR && bad.line == 2);
    assert(lexer_init(&lexer, STRING_LITERAL(" // skip\n /* a /* b */\n */ 0Xfd/* gap */0B101")));
    Token hex = lexer_next(&lexer);
    assert(hex.type == TOKEN_NUMBER && hex.radix == 16 && hex.line == 3);
    assert(string_match(hex.text, STRING_LITERAL("0Xfd")));
    Token binary = lexer_next(&lexer);
    assert(binary.type == TOKEN_NUMBER && binary.radix == 2 && binary.line == 3);
    assert(lexer_next(&lexer).type == TOKEN_EOF);
}
