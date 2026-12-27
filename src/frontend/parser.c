#include "parser.h"
#include <stdio.h>

static bool read_source(Arena *arena, const char *path, String *source)
{
    FILE *file = fopen(path, "rb");
    if (!file)
    {
        perror(path);
        return false;
    }
    long length;
    if (fseek(file, 0, SEEK_END) || (length = ftell(file)) < 0 || fseek(file, 0, SEEK_SET))
    {
        perror(path);
        fclose(file);
        return false;
    }
    u8 *data = arena_push(arena, (u64)length + 1);
    if (!data)
    {
        fprintf(stderr, "%s: source exceeds available arena memory\n", path);
        fclose(file);
        return false;
    }
    size_t count = fread(data, 1, length, file);
    if (fclose(file) || count != (size_t)length)
    {
        fprintf(stderr, "%s: could not read source\n", path);
        return false;
    }
    data[count] = 0;
    *source = string_view(data, count);
    return true;
}

typedef struct
{
    Program *program;
    Module *module;
    Lexer lexer;
    Token current;
    unsigned depth;
} Parser;

static void error(Parser *p, const char *message)
{
    diagnostic(p->program, p->module, p->current.text.data, "%s", message);
}

static Token advance(Parser *p)
{
    Token old = p->current;
    p->current = lexer_next(&p->lexer);
    if (p->current.type == TOKEN_ERROR)
        error(p, p->lexer.error ? p->lexer.error : "invalid character");
    return old;
}

static bool at(Parser *p, TokenType type)
{
    return p->current.type == type;
}

static bool take(Parser *p, TokenType type)
{
    if (!at(p, type))
        return false;
    advance(p);
    return true;
}

static Token require(Parser *p, TokenType type, const char *message)
{
    if (!at(p, type))
        error(p, message);
    return advance(p);
}

static Token name(Parser *p)
{
    return require(p, TOKEN_IDENTIFIERS, "expected name");
}

static Node *node(Parser *p, NodeKind kind, Token token)
{
    Node *n = ast_alloc(p->program, sizeof(*n));
    *n = (Node){.kind = kind, .token = token, .op = token.type};
    return n;
}

static void enter(Parser *p)
{
    if (++p->depth > 128)
        error(p, "syntax nested too deeply");
}

static bool type_start(TokenType t)
{
    return t == TOKEN_IDENTIFIERS || t == TOKEN_LBRACKET || (t >= TOKEN_STRING && t <= TOKEN_SIZED_INT);
}

static Node *expression(Parser *p, int min);
static Node *statement(Parser *p);

// Array: left = length, right = element. Map: left = key, right = value.
static Node *type_node(Parser *p)
{
    enter(p);
    if (!type_start(p->current.type))
        error(p, "expected type");
    Node *t = node(p, A_TYPE, advance(p));
    if (t->op == TOKEN_MAP || t->op == TOKEN_LBRACKET)
    {
        if (t->op == TOKEN_MAP)
        {
            require(p, TOKEN_LBRACKET, "expected '[' after map");
            t->left = type_node(p);
        }
        else if (!at(p, TOKEN_RBRACKET))
            t->left = expression(p, 1);
        require(p, TOKEN_RBRACKET, "expected ']'");
        t->right = type_node(p);
    }
    else if (t->op == TOKEN_IDENTIFIERS && take(p, TOKEN_DOT))
        t->left = node(p, A_NAME, name(p));
    p->depth--;
    return t;
}

static int precedence(TokenType t)
{
    switch (t)
    {
    case TOKEN_OR:
        return 1;
    case TOKEN_AND:
        return 2;
    case TOKEN_EQUAL_EQUAL:
    case TOKEN_BANG_EQUAL:
        return 3;
    case TOKEN_LESS:
    case TOKEN_GREATER:
    case TOKEN_LESS_EQUAL:
    case TOKEN_GREATER_EQUAL:
        return 4;
    case TOKEN_PLUS:
    case TOKEN_MINUS:
        return 5;
    case TOKEN_STAR:
    case TOKEN_SLASH:
    case TOKEN_MODULO:
        return 6;
    default:
        return 0;
    }
}

static Node *composite(Parser *p, Node *type)
{
    Node *n = node(p, A_COMPOSITE, require(p, TOKEN_LEFT_BRACE, "expected literal body"));
    n->left = type;
    Node **tail = &n->items;
    while (!at(p, TOKEN_RIGHT_BRACE))
    {
        Node *key = expression(p, 1);
        if (take(p, TOKEN_COLON))
        {
            Node *pair = node(p, A_PAIR, key->token);
            pair->left = key;
            pair->right = expression(p, 1);
            key = pair;
        }
        *tail = key;
        tail = &key->next;
        if (!take(p, TOKEN_COMMA))
            break;
    }
    require(p, TOKEN_RIGHT_BRACE, "expected '}' after initializer");
    return n;
}

static Node *primary(Parser *p)
{
    Token t = p->current;
    if (take(p, TOKEN_LEFT_PAREN))
    {
        Node *n = expression(p, 1);
        require(p, TOKEN_RIGHT_PAREN, "expected ')'");
        return n;
    }
    if (take(p, TOKEN_MINUS) || take(p, TOKEN_BANG))
    {
        Node *n = node(p, A_UNARY, t);
        n->left = expression(p, 7);
        return n;
    }
    if (at(p, TOKEN_LBRACKET) || at(p, TOKEN_MAP))
    {
        Node *t = type_node(p);
        return at(p, TOKEN_LEFT_BRACE) ? composite(p, t) : t;
    }
    if (take(p, TOKEN_INTERP_START))
    {
        Node *n = node(p, A_INTERPOLATE, t);
        Node **part = &n->items;
        for (;;)
        {
            *part = node(p, A_LITERAL, t);
            if (t.type == TOKEN_INTERP_END)
                break;
            if (at(p, TOKEN_STRING_CHUNK) || at(p, TOKEN_INTERP_END))
                error(p, "empty interpolation expression");
            (*part)->next = expression(p, 1);
            part = &(*part)->next->next;
            if (!at(p, TOKEN_STRING_CHUNK) && !at(p, TOKEN_INTERP_END))
                error(p, "expected '}' after interpolation expression");
            t = advance(p);
        }
        return n;
    }
    if (type_start(t.type))
        return node(p, A_NAME, advance(p));
    if (take(p, TOKEN_NUMBER) || take(p, TOKEN_FLOAT_LITERAL) || take(p, TOKEN_DOUBLE_LITERAL) ||
        take(p, TOKEN_DECIMAL_LITERAL) || take(p, TOKEN_STRING_LITERAL) || take(p, TOKEN_TRUE) ||
        take(p, TOKEN_FALSE))
        return node(p, A_LITERAL, t);
    error(p, "expected expression");
    return NULL;
}

static Node *expression(Parser *p, int min)
{
    enter(p);
    Node *n = primary(p);
    for (unsigned chain = 0;; chain++)
    {
        if (chain > 256)
            error(p, "expression too long");
        Token t = p->current;
        Node *next;
        if (take(p, TOKEN_DOT))
            next = node(p, A_MEMBER, name(p));
        else if (take(p, TOKEN_LEFT_PAREN))
        {
            next = node(p, A_CALL, t);
            Node **tail = &next->items;
            while (!at(p, TOKEN_RIGHT_PAREN))
            {
                *tail = expression(p, 1);
                tail = &(*tail)->next;
                if (!take(p, TOKEN_COMMA))
                    break;
            }
            require(p, TOKEN_RIGHT_PAREN, "expected ')' after arguments");
        }
        else if (take(p, TOKEN_LBRACKET))
        {
            next = node(p, A_INDEX, t);
            if (!at(p, TOKEN_COLON))
                next->right = expression(p, 1);
            if (take(p, TOKEN_COLON))
            {
                next->kind = A_SLICE;
                if (!at(p, TOKEN_RBRACKET))
                    next->body = expression(p, 1);
            }
            require(p, TOKEN_RBRACKET, "expected ']'");
        }
        else if (at(p, TOKEN_LEFT_BRACE) && (n->kind == A_NAME || n->kind == A_MEMBER))
        {
            // A named record initializer starts with "field:", unlike a control-flow block.
            Lexer look = p->lexer;
            if (lexer_next(&look).type != TOKEN_IDENTIFIERS || lexer_next(&look).type != TOKEN_COLON)
                break;
            n = composite(p, n);
            continue;
        }
        else if (precedence(t.type) >= min)
        {
            next = node(p, A_BINARY, advance(p));
            next->right = expression(p, precedence(t.type) + 1);
        }
        else
            break;
        next->left = n;
        n = next;
    }
    p->depth--;
    return n;
}

static Node *block(Parser *p)
{
    Node *b = node(p, A_BLOCK, require(p, TOKEN_LEFT_BRACE, "expected '{'"));
    Node **tail = &b->items;
    while (!take(p, TOKEN_RIGHT_BRACE))
    {
        if (at(p, TOKEN_EOF))
            error(p, "unterminated block");
        *tail = statement(p);
        tail = &(*tail)->next;
    }
    return b;
}

static Node *selection(Parser *p, Token t)
{
    Node *n = node(p, A_SWITCH, t);
    n->left = expression(p, 1);
    require(p, TOKEN_LEFT_BRACE, "expected '{' after switch");
    Node **tail = &n->items;
    while (!take(p, TOKEN_RIGHT_BRACE))
    {
        Node *branch = node(p, A_CASE, p->current);
        if (take(p, TOKEN_CASE))
        {
            Node **label = &branch->items;
            do
            {
                *label = expression(p, 1);
                label = &(*label)->next;
            } while (take(p, TOKEN_COMMA));
        }
        else
            require(p, TOKEN_DEFAULT, "expected case or default");
        branch->body = node(p, A_BLOCK, require(p, TOKEN_COLON, "expected ':'"));
        Node **stmt = &branch->body->items;
        while (!at(p, TOKEN_CASE) && !at(p, TOKEN_DEFAULT) && !at(p, TOKEN_RIGHT_BRACE))
        {
            *stmt = statement(p);
            stmt = &(*stmt)->next;
        }
        *tail = branch;
        tail = &branch->next;
    }
    return n;
}

static Node *statement(Parser *p)
{
    enter(p);
    Token t = p->current;
    Node *n;
    if (at(p, TOKEN_LEFT_BRACE))
        n = block(p);
    else if (take(p, TOKEN_IF))
    {
        n = node(p, A_IF, t);
        n->left = expression(p, 1);
        n->body = block(p);
        if (take(p, TOKEN_ELSE))
            n->right = at(p, TOKEN_IF) ? statement(p) : block(p);
    }
    else if (take(p, TOKEN_FOR))
    {
        n = node(p, A_LOOP, t);
        Lexer look = p->lexer;
        if (at(p, TOKEN_IDENTIFIERS) && lexer_next(&look).type == TOKEN_IN)
        {
            n->right = node(p, A_NAME, name(p));
            advance(p);
            if (!at(p, TOKEN_RANGE))
                error(p, "expected range");
        }
        if (take(p, TOKEN_RANGE))
            n->op = TOKEN_RANGE;
        if (n->op == TOKEN_RANGE || !at(p, TOKEN_LEFT_BRACE))
            n->left = expression(p, 1);
        n->body = block(p);
    }
    else if (take(p, TOKEN_SWITCH))
        n = selection(p, t);
    else if (take(p, TOKEN_LATER))
    {
        n = node(p, A_LATER, t);
        n->body = statement(p);
    }
    else if (take(p, TOKEN_WHEN))
    {
        n = node(p, A_WHEN, t);
        require(p, TOKEN_LEFT_PAREN, "expected '('");
        Node **tail = &n->items;
        do
        {
            *tail = node(p, A_NAME, name(p));
            tail = &(*tail)->next;
        } while (take(p, TOKEN_COMMA));
        require(p, TOKEN_RIGHT_PAREN, "expected ')'");
        n->body = block(p);
    }
    else
    {
        if (take(p, TOKEN_RETURN))
        {
            n = node(p, A_RETURN, t);
            if (!at(p, TOKEN_SEMICOLON))
                n->left = expression(p, 1);
        }
        else if (take(p, TOKEN_BREAK) || take(p, TOKEN_CONTINUE))
            n = node(p, A_JUMP, t);
        else if (take(p, TOKEN_CONST))
        {
            n = node(p, A_BIND, name(p));
            n->op = TOKEN_CONST;
            require(p, TOKEN_EQUAL, "expected '='");
            n->right = expression(p, 1);
        }
        else
        {
            Node *lhs = expression(p, 1);
            Token op = p->current;
            if (take(p, TOKEN_DEFINE))
            {
                if (lhs->kind != A_NAME || lhs->op != TOKEN_IDENTIFIERS)
                    error(p, "expected local name");
                n = node(p, A_BIND, lhs->token);
                n->op = TOKEN_DEFINE;
                n->right = expression(p, 1);
            }
            else if (take(p, TOKEN_EQUAL) || take(p, TOKEN_PLUS_EQUAL) || take(p, TOKEN_MINUS_EQUAL) ||
                     take(p, TOKEN_STAR_EQUAL) || take(p, TOKEN_SLASH_EQUAL) || take(p, TOKEN_MODULO_EQUAL))
            {
                n = node(p, A_ASSIGN, op);
                n->left = lhs;
                n->right = expression(p, 1);
            }
            else
            {
                n = node(p, A_STATEMENT, t);
                n->left = lhs;
            }
        }
        require(p, TOKEN_SEMICOLON, "expected ';'");
    }
    p->depth--;
    return n;
}

static Node *procedure(Parser *p, bool method)
{
    Node *n = node(p, A_PROC, name(p));
    require(p, TOKEN_LEFT_PAREN, "expected '('");
    Node **tail = &n->items;
    while (!at(p, TOKEN_RIGHT_PAREN))
    {
        *tail = node(p, A_PARAM, name(p));
        (*tail)->left = type_node(p);
        tail = &(*tail)->next;
        if (!take(p, TOKEN_COMMA))
            break;
    }
    require(p, TOKEN_RIGHT_PAREN, "expected ')'");
    if (type_start(p->current.type))
        n->left = type_node(p);
    if (!method)
        n->body = block(p);
    return n;
}

static Node *type_decl(Parser *p)
{
    Token role = advance(p);
    Node *n = node(p, A_TYPE_DECL, name(p));
    n->op = role.type;
    require(p, TOKEN_LEFT_BRACE, "expected '{'");
    Node **tail = &n->items;
    while (!take(p, TOKEN_RIGHT_BRACE))
    {
        if (n->op == TOKEN_CONTRACT)
        {
            require(p, TOKEN_PROC, "expected proc");
            *tail = procedure(p, true);
        }
        else if (n->op == TOKEN_UNION)
            *tail = type_node(p);
        else
        {
            *tail = node(p, A_FIELD, name(p));
            if (n->op == TOKEN_STRUCT)
                (*tail)->left = type_node(p);
        }
        tail = &(*tail)->next;
        if (!take(p, TOKEN_COMMA))
            take(p, TOKEN_SEMICOLON);
    }
    if (!n->items)
        error(p, "expected at least one member");
    take(p, TOKEN_SEMICOLON);
    return n;
}

typedef struct
{
    Program *program;
    String dir;
    Module *loaded, **tail;
} Loader;

static Module *load(Loader *l, const char *path, String expected, unsigned depth)
{
    Program *program = l->program;
    Module *m = ast_alloc(program, sizeof(*m));
    *m = (Module){.path = path, .loaded = l->loaded};
    l->loaded = m;
    Parser state = {.program = program, .module = m}, *p = &state;
    if (!read_source(program->arena, path, &m->source))
        longjmp(program->failure, 1);
    if (!lexer_init(&p->lexer, m->source))
        diagnostic(program, m, p->lexer.position, "invalid UTF-8 or embedded NUL in source");
    advance(p);
    Node **tail = &m->declarations;
    if (take(p, TOKEN_SCOPE))
    {
        *tail = node(p, A_SCOPE, name(p));
        m->name = (*tail)->token.text;
        tail = &(*tail)->next;
        require(p, TOKEN_SEMICOLON, "expected ';' after scope");
    }
    if (depth && !string_match(expected, m->name))
        error(p, "imported scope must match file name");
    while (take(p, TOKEN_ACCESS))
    {
        Node *import = node(p, A_ACCESS, name(p));
        String key = import->token.text;
        require(p, TOKEN_SEMICOLON, "expected ';' after access");
        Module *dep = l->loaded;
        while (dep && !string_match(dep->name, key))
            dep = dep->loaded;
        if (dep && !dep->ready)
            error(p, "cyclic access");
        if (!dep)
        {
            if (depth >= 64)
                error(p, "module nesting limit exceeded");
            String file = string_append(program->arena, l->dir, key.data, key.length);
            if (!file.data)
                error(p, "compiler arena exhausted");
            file = string_append(program->arena, file, (const u8 *)".syth", 5);
            if (!file.data)
                error(p, "compiler arena exhausted");
            dep = load(l, (const char *)file.data, key, depth + 1);
        }
        import->module = dep;
        *tail = import;
        tail = &import->next;
    }
    while (!at(p, TOKEN_EOF))
    {
        if (take(p, TOKEN_PROC))
            *tail = procedure(p, false);
        else if (at(p, TOKEN_CONST))
            *tail = statement(p);
        else if (at(p, TOKEN_STRUCT) || at(p, TOKEN_UNION) || at(p, TOKEN_ENUM) || at(p, TOKEN_CONTRACT))
            *tail = type_decl(p);
        else
            error(p, "expected a declaration");
        tail = &(*tail)->next;
    }
    m->ready = true;
    *l->tail = m;
    l->tail = &m->next;
    return m;
}

bool parse_program(Arena *arena, const char *path, Program *program)
{
    *program = (Program){.arena = arena};
    if (setjmp(program->failure))
        return false;
    Loader loader = {.program = program, .tail = &program->modules};
    for (size_t i = 0; path[i]; i++)
        if (path[i] == '/' || path[i] == '\\')
            loader.dir = string_view((const u8 *)path, i + 1);
    program->root = load(&loader, path, string_init(), 0);
    return true;
}
