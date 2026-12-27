#include "lexer.h"
#include "../core/utf8/utf8.h"

// Slots are the unsigned 32-bit polynomial hash modulo 127. Non-keywords can collide.
static const struct { const char *word; TokenType type; } keywords[127] = {
    [1] = {"false", TOKEN_FALSE}, [5] = {"break", TOKEN_BREAK},
    [9] = {"union", TOKEN_UNION}, [12] = {"when", TOKEN_WHEN},
    [17] = {"float", TOKEN_FLOAT}, [19] = {"for", TOKEN_FOR},
    [23] = {"bool", TOKEN_BOOL}, [25] = {"later", TOKEN_LATER},
    [26] = {"range", TOKEN_RANGE}, [33] = {"return", TOKEN_RETURN},
    [45] = {"continue", TOKEN_CONTINUE}, [47] = {"scope", TOKEN_SCOPE},
    [50] = {"true", TOKEN_TRUE}, [53] = {"switch", TOKEN_SWITCH},
    [59] = {"int", TOKEN_INT}, [63] = {"string", TOKEN_STRING},
    [64] = {"access", TOKEN_ACCESS}, [75] = {"decimal", TOKEN_DECIMAL},
    [83] = {"struct", TOKEN_STRUCT}, [93] = {"contract", TOKEN_CONTRACT},
    [103] = {"else", TOKEN_ELSE}, [104] = {"double", TOKEN_DOUBLE},
    [106] = {"proc", TOKEN_PROC}, [115] = {"default", TOKEN_DEFAULT},
    [116] = {"const", TOKEN_CONST}, [118] = {"if", TOKEN_IF},
    [119] = {"enum", TOKEN_ENUM}, [124] = {"case", TOKEN_CASE}, [126] = {"in", TOKEN_IN}
};

static TokenType keyword(String text)
{
    if (text.length > 8) return TOKEN_IDENTIFIERS;
    u32 hash = 0;
    for (u64 i = 0; i < text.length; i++)
        hash = hash * 57u + text.data[i];
    size_t slot = hash % (sizeof(keywords) / sizeof(*keywords));
    if (slot == 118 && string_match(text, STRING_LITERAL("map"))) return TOKEN_MAP;
    if ((text.data[0] == 'i' || text.data[0] == 'u') && (text.length == 2 || text.length == 3))
    {
        String width = string_skip(text, 1);
        if (string_match(width, STRING_LITERAL("8")) || string_match(width, STRING_LITERAL("16")) ||
            string_match(width, STRING_LITERAL("32")) || string_match(width, STRING_LITERAL("64")))
            return TOKEN_SIZED_INT;
    }
    const char *word = keywords[slot].word;
    return word && string_match(text, string_from_cstr(word)) ? keywords[slot].type : TOKEN_IDENTIFIERS;
}

bool lexer_init(Lexer *lexer, String source)
{
    if (string_match(string_prefix(source, 3), STRING_LITERAL("\xef\xbb\xbf")))
        source = string_skip(source, 3);
    if (!source.data) source = STRING_LITERAL("");
    *lexer = (Lexer){.start = source.data, .position = source.data,
                     .end = source.data + source.length, .line = 1};
    // Validate comments and skipped bodies too, before any token is consumed.
    for (u64 i = 0; i < source.length;)
    {
        UTF8 ch = utf8_decode(source.data + i, source.length - i);
        if (!ch.bytes || !ch.cp)
        {
            lexer->position = source.data + i;
            return false;
        }
        if (ch.cp == '\n') lexer->line++;
        i += ch.bytes;
    }
    lexer->line = 1;
    return true;
}

static Token token(Lexer *lexer, TokenType type)
{
    String text = string_view(lexer->start, lexer->position - lexer->start);
    return (Token){type, text, lexer->line, 10};
}

static Token paired(Lexer *lexer, u8 second, TokenType both, TokenType single)
{
    if (lexer->position < lexer->end && *lexer->position == second)
    {
        lexer->position++;
        return token(lexer, both);
    }
    return token(lexer, single);
}

static Token invalid(Lexer *lexer, const char *message)
{
    lexer->error = message;
    return token(lexer, TOKEN_ERROR);
}

static Token string_part(Lexer *lexer, bool resume)
{
    while (lexer->position < lexer->end)
    {
        u8 byte = *lexer->position++;
        if (byte == '"')
            return token(lexer, resume ? TOKEN_INTERP_END : TOKEN_STRING_LITERAL);
        if (byte == '$' && lexer->position < lexer->end && *lexer->position == '{')
        {
            if (lexer->nesting == sizeof(lexer->interpolation) / sizeof(*lexer->interpolation))
                return invalid(lexer, "interpolation nested too deeply");
            lexer->interpolation[lexer->nesting++] = lexer->braces;
            lexer->position++;
            return token(lexer, resume ? TOKEN_STRING_CHUNK : TOKEN_INTERP_START);
        }
        if (byte == '\\' && lexer->position < lexer->end)
            byte = *lexer->position++;
        if (byte == '\r' || byte == '\n')
            break;
    }
    return invalid(lexer, "unterminated string literal");
}

static bool identifier_byte(u8 c)
{
    return byte_is_alpha(c) || byte_is_digit(c) || c == '_' || c >= 0x80;
}

static Token number(Lexer *lexer)
{
    if (*lexer->start == '0' && lexer->position < lexer->end)
    {
        u8 prefix = *lexer->position;
        if (prefix == 'x' || prefix == 'X' || prefix == 'b' || prefix == 'B')
        {
            u8 radix = prefix == 'x' || prefix == 'X' ? 16 : 2;
            const u8 *first = ++lexer->position;
            while (lexer->position < lexer->end && byte_digit_value(*lexer->position) < radix)
                lexer->position++;
            if (lexer->position == first)
                return invalid(lexer, radix == 16 ? "expected hexadecimal digit" : "expected binary digit");
            if (lexer->position < lexer->end && identifier_byte(*lexer->position))
                return invalid(lexer, radix == 16 ? "invalid hexadecimal digit" : "invalid binary digit");
            Token result = token(lexer, TOKEN_NUMBER);
            result.radix = radix;
            return result;
        }
    }
    TokenType type = TOKEN_NUMBER;
    while (lexer->position < lexer->end && byte_is_digit(*lexer->position))
        lexer->position++;
    if (lexer->end - lexer->position >= 2 && lexer->position[0] == '.' && byte_is_digit(lexer->position[1]))
    {
        type = TOKEN_DOUBLE_LITERAL;
        lexer->position++;
        while (lexer->position < lexer->end && byte_is_digit(*lexer->position))
            lexer->position++;
    }
    if (lexer->position < lexer->end && (*lexer->position == 'f' || *lexer->position == 'd'))
        type = *lexer->position++ == 'f' ? TOKEN_FLOAT_LITERAL : TOKEN_DECIMAL_LITERAL;
    if (lexer->position < lexer->end && identifier_byte(*lexer->position))
        return invalid(lexer, "invalid numeric suffix");
    return token(lexer, type);
}

static bool skipCommentAndWhitespace(Lexer *lexer, Token *bad)
{
    while (lexer->position < lexer->end)
    {
        if (byte_is_space(*lexer->position))
        {
            if (*lexer->position++ == '\n')
                lexer->line++;
        }
        else if (lexer->end - lexer->position >= 2 &&
                 lexer->position[0] == '/' && lexer->position[1] == '/')
        {
            while (lexer->position < lexer->end && *lexer->position != '\n')
                lexer->position++;
        }
        else if (lexer->end - lexer->position >= 2 &&
                 lexer->position[0] == '/' && lexer->position[1] == '*')
        {
            lexer->start = lexer->position;
            size_t line = lexer->line;
            lexer->position += 2;
            unsigned depth = 1;
            while (depth && lexer->position < lexer->end)
            {
                u8 c = *lexer->position++;
                if (c == '\n') lexer->line++;
                if (lexer->position == lexer->end) break;
                if (c == '/' && *lexer->position == '*')
                {
                    depth++;
                    lexer->position++;
                }
                else if (c == '*' && *lexer->position == '/')
                {
                    depth--;
                    lexer->position++;
                }
            }
            if (depth)
            {
                *bad = invalid(lexer, "unterminated block comment");
                bad->line = line;
                return false;
            }
        }
        else
            break;
    }
    return true;
}

Token lexer_next(Lexer *lexer)
{
    Token bad;
    if (!skipCommentAndWhitespace(lexer, &bad))
        return bad;
    lexer->start = lexer->position;
    if (lexer->position == lexer->end && lexer->nesting)
        return invalid(lexer, "unterminated interpolation");
    if (lexer->position == lexer->end)
        return token(lexer, TOKEN_EOF);

    u8 c = *lexer->position++;
    if (c == '"') return string_part(lexer, false);
    if (c == '}' && lexer->nesting && lexer->interpolation[lexer->nesting - 1] == lexer->braces)
    {
        lexer->nesting--;
        return string_part(lexer, true);
    }
    if (byte_is_alpha(c) || c == '_' || c >= 0x80)
    {
        while (lexer->position < lexer->end && identifier_byte(*lexer->position))
            lexer->position++;
        Token name = token(lexer, TOKEN_IDENTIFIERS);
        name.type = keyword(name.text);
        return name;
    }
    if (byte_is_digit(c))
        return number(lexer);
    switch (c)
    {
        case '(': return token(lexer, TOKEN_LEFT_PAREN);
        case ')': return token(lexer, TOKEN_RIGHT_PAREN);
        case '{': lexer->braces++; return token(lexer, TOKEN_LEFT_BRACE);
        case '}':
            if (lexer->braces) lexer->braces--;
            return token(lexer, TOKEN_RIGHT_BRACE);
        case '[': return token(lexer, TOKEN_LBRACKET);
        case ']': return token(lexer, TOKEN_RBRACKET);
        case ',': return token(lexer, TOKEN_COMMA);
        case ';': return token(lexer, TOKEN_SEMICOLON);
        case '.': return token(lexer, TOKEN_DOT);
        case ':': return paired(lexer, '=', TOKEN_DEFINE, TOKEN_COLON);
        case '=': return paired(lexer, '=', TOKEN_EQUAL_EQUAL, TOKEN_EQUAL);
        case '!': return paired(lexer, '=', TOKEN_BANG_EQUAL, TOKEN_BANG);
        case '<': return paired(lexer, '=', TOKEN_LESS_EQUAL, TOKEN_LESS);
        case '>': return paired(lexer, '=', TOKEN_GREATER_EQUAL, TOKEN_GREATER);
        case '&': return paired(lexer, '&', TOKEN_AND, TOKEN_ERROR);
        case '|': return paired(lexer, '|', TOKEN_OR, TOKEN_ERROR);
        case '+': return paired(lexer, '=', TOKEN_PLUS_EQUAL, TOKEN_PLUS);
        case '-': return paired(lexer, '=', TOKEN_MINUS_EQUAL, TOKEN_MINUS);
        case '*': return paired(lexer, '=', TOKEN_STAR_EQUAL, TOKEN_STAR);
        case '/': return paired(lexer, '=', TOKEN_SLASH_EQUAL, TOKEN_SLASH);
        case '%': return paired(lexer, '=', TOKEN_MODULO_EQUAL, TOKEN_MODULO);
        default: return token(lexer, TOKEN_ERROR);
    }
}
