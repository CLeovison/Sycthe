#include "semantic.h"
#include "../core/utf8/utf8.h"
#include <stdio.h>

static Type types[] = {{.kind = TY_VOID, .name = "void"},
                       {.kind = TY_BOOL, .name = "bool"},
                       {.kind = TY_STRING, .name = "string"},
                       {.kind = TY_FLOAT, .name = "float"},
                       {.kind = TY_DOUBLE, .name = "double"},
                       {.kind = TY_DECIMAL, .name = "decimal"},
                       {.kind = TY_SIGNED, .bits = 32, .name = "int"},
                       {.kind = TY_SIGNED, .bits = 8, .name = "i8"},
                       {.kind = TY_SIGNED, .bits = 16, .name = "i16"},
                       {.kind = TY_SIGNED, .bits = 64, .name = "i64"},
                       {.kind = TY_UNSIGNED, .bits = 8, .name = "u8"},
                       {.kind = TY_UNSIGNED, .bits = 16, .name = "u16"},
                       {.kind = TY_UNSIGNED, .bits = 32, .name = "u32"},
                       {.kind = TY_UNSIGNED, .bits = 64, .name = "u64"}};
#define VOID (&types[0])
#define BOOL (&types[1])
#define STR (&types[2])
#define FLOAT (&types[3])
#define DOUBLE (&types[4])
#define DEC (&types[5])
#define INT (&types[6])

typedef struct Local Local;
struct Local
{
    Node *node;
    Local *next;
};
typedef struct Scope Scope;
struct Scope
{
    Scope *parent;
    Local *locals;
    NodeKind role;
    Node *deferred;
};
typedef struct
{
    Program *program;
    Module *module;
    Node *proc;
    Scope *scope;
    Type **tail;
    unsigned serial, depth;
    bool constant;
} Check;

#define fail(n, ...) diagnostic(c->program, c->module, (n)->token.text.data, __VA_ARGS__)
static bool named(Node *n, const char *name)
{
    return string_match(n->token.text, string_from_cstr(name));
}
static bool integral(Type *t)
{
    return t->kind == TY_SIGNED || t->kind == TY_UNSIGNED;
}
static bool numeric(Type *t)
{
    return integral(t) || t == FLOAT || t == DOUBLE || t == DEC;
}
static bool comparable(Type *t)
{
    return numeric(t) || t == STR || t == BOOL || t->kind == TY_ENUM;
}

static Type *primitive(Node *n)
{
    if (named(n, "i32"))
        return INT;
    for (size_t i = 1; i < sizeof(types) / sizeof(*types); i++)
        if (named(n, types[i].name))
            return types + i;
    return NULL;
}

static Node *find(Node *list, Node *name)
{
    for (Node *n = list; n; n = n->next)
        if (n->kind != A_SCOPE && string_match(n->token.text, name->token.text))
            return n;
    return NULL;
}

static Node *lookup(Check *c, Node *n)
{
    for (Scope *s = c->scope; s; s = s->parent)
    {
        for (Local *l = s->locals; l; l = l->next)
            if (string_match(l->node->token.text, n->token.text))
                return l->node;
        if (s->role == A_WHEN)
            break;
    }
    return find(c->module->declarations, n);
}

static Node *resolve(Check *c, Node *n)
{
    if (n->kind == A_MEMBER || (n->kind == A_TYPE && n->left))
    {
        Node *base = n->kind == A_MEMBER ? n->left : n;
        Node *key = n->kind == A_MEMBER ? n : n->left;
        if (base->kind != A_NAME && base->kind != A_TYPE)
            return NULL;
        Node *import = lookup(c, base);
        if (!import || import->kind != A_ACCESS)
            return NULL;
        Node *target = find(import->module->declarations, key);
        if (!target || target->kind == A_ACCESS)
            fail(key, "unknown module member");
        return target;
    }
    return n->kind == A_NAME || n->kind == A_TYPE ? lookup(c, n) : NULL;
}

static void local(Check *c, Node *n)
{
    for (Local *l = c->scope->locals; l; l = l->next)
        if (string_match(l->node->token.text, n->token.text))
            fail(n, "duplicate declaration");
    Local *l = ast_alloc(c->program, sizeof(*l));
    *l = (Local){n, c->scope->locals};
    c->scope->locals = l;
    if (!n->id)
        n->id = ++c->serial;
}

static Type *new_type(Check *c, TypeKind kind)
{
    Type *t = ast_alloc(c->program, sizeof(*t));
    char *name = ast_alloc(c->program, 24);
    snprintf(name, 24, "T%u", ++c->serial);
    *t = (Type){.kind = kind, .name = name};
    *c->tail = t;
    c->tail = &t->next;
    return t;
}

static Type *collection(Check *c, TypeKind kind, Type *key, Type *element, u64 count)
{
    for (Type *t = c->program->types; t; t = t->next)
        if (t->kind == kind && t->key == key && t->element == element && t->count == count)
            return t;
    Type *t = new_type(c, kind);
    t->key = key;
    t->element = element;
    t->count = count;
    c->program->collections = true;
    return t;
}

static Type *expr(Check *c, Node *n, Type *expected);
static Type *constant(Check *c, Node *n, Type *expected)
{
    bool old = c->constant;
    c->constant = true;
    Type *t = expr(c, n, expected);
    c->constant = old;
    if (!n->known)
        fail(n, "expected a compile-time constant");
    return t;
}

static Type *type_of(Check *c, Node *n)
{
    if (n->kind == A_TYPE && (n->op == TOKEN_MAP || n->op == TOKEN_LBRACKET))
    {
        Type *key = NULL;
        u64 count = 0;
        TypeKind kind = TY_SLICE;
        if (n->op == TOKEN_MAP)
        {
            kind = TY_MAP;
            key = type_of(c, n->left);
            if (!comparable(key))
                fail(n->left, "map key must be a scalar or string");
        }
        else if (n->left)
        {
            kind = TY_ARRAY;
            constant(c, n->left, INT);
            count = n->left->number;
            if (count > INT32_MAX)
                fail(n, "invalid array length");
        }
        Type *element = type_of(c, n->right);
        return n->type = collection(c, kind, key, element, count);
    }
    Type *t = primitive(n);
    if (!t)
    {
        Node *d = resolve(c, n);
        if (!d || d->kind != A_TYPE_DECL || !d->type)
            fail(n, "unknown or incomplete type '%.*s'", (int)n->token.text.length,
                 (const char *)n->token.text.data);
        t = d->type;
    }
    return n->type = t;
}

static Node *variant(Check *c, Node *n, Type *u, Type *t)
{
    for (Node *v = u->decl->items; v; v = v->next)
        if (v->type == t)
            return v;
    fail(n, "not a member of this type union");
    return NULL;
}

static void string_value(Check *c, Node *n)
{
    String s = n->token.text;
    bool more = n->op == TOKEN_INTERP_START || n->op == TOKEN_STRING_CHUNK;
    s = string_slice(s, 1, s.length - (more ? 2 : 1));
    u8 *data = ast_alloc(c->program, s.length + 1);
    u64 size = 0;
    for (u64 i = 0; i < s.length; i++)
    {
        u8 b = s.data[i];
        if (b == '\\')
        {
            if (++i == s.length)
                fail(n, "incomplete string escape");
            switch (s.data[i])
            {
            case 'n':
                b = '\n';
                break;
            case 'r':
                b = '\r';
                break;
            case 't':
                b = '\t';
                break;
            case '0':
                b = 0;
                break;
            case '"':
            case '$':
            case '\\':
                b = s.data[i];
                break;
            default:
                fail(n, "unknown string escape");
            }
        }
        data[size++] = b;
    }
    if (!utf8_count(data, size, &n->number))
        fail(n, "invalid UTF-8 string");
    n->text = string_view(data, size);
}

static u64 maximum(Type *t)
{
    if (t == DEC)
        return INT32_MAX;
    return UINT64_MAX >> (64 - t->bits + (t->kind == TY_SIGNED));
}

static Type *literal(Check *c, Node *n, Type *want, bool negative)
{
    n->known = true;
    if (n->op == TOKEN_TRUE || n->op == TOKEN_FALSE)
    {
        n->number = n->op == TOKEN_TRUE;
        return BOOL;
    }
    if (n->op == TOKEN_FLOAT_LITERAL || n->op == TOKEN_DOUBLE_LITERAL)
        return n->op == TOKEN_FLOAT_LITERAL ? FLOAT : DOUBLE;
    if (n->op != TOKEN_NUMBER && n->op != TOKEN_DECIMAL_LITERAL)
    {
        string_value(c, n);
        return STR;
    }
    Type *t = n->op == TOKEN_DECIMAL_LITERAL ? DEC : want && integral(want) ? want : INT;
    if (negative && t->kind == TY_UNSIGNED)
        fail(n, "negative unsigned integer");
    u64 limit = maximum(t) + negative, value = 0;
    String s = n->token.text;
    u8 radix = n->token.radix;
    unsigned places = 0;
    bool dot = false;
    for (u64 i = radix == 10 ? 0 : 2; i < s.length - (t == DEC); i++)
    {
        if (s.data[i] == '.')
        {
            dot = true;
            continue;
        }
        if (dot && ++places > 4)
            fail(n, "decimal accepts at most four fractional digits");
        u8 digit = byte_digit_value(s.data[i]);
        if (value > (limit - digit) / radix)
            fail(n, "numeric literal out of range for %s", t->name);
        value = value * radix + digit;
    }
    if (t == DEC)
        for (; places < 4; places++)
        {
            value *= 10;
            if (value > limit)
                fail(n, "decimal literal out of range");
        }
    n->number = negative ? 0 - value : value;
    return t;
}

TokenType assignment_operator(TokenType op)
{
    switch (op)
    {
    case TOKEN_PLUS_EQUAL:
        return TOKEN_PLUS;
    case TOKEN_MINUS_EQUAL:
        return TOKEN_MINUS;
    case TOKEN_STAR_EQUAL:
        return TOKEN_STAR;
    case TOKEN_SLASH_EQUAL:
        return TOKEN_SLASH;
    default:
        return TOKEN_MODULO;
    }
}

static Type *binary(Check *c, Node *n, TokenType op, Type *a, Type *b)
{
    if (a != b)
        fail(n, "incompatible operand types");
    if (op == TOKEN_EQUAL_EQUAL || op == TOKEN_BANG_EQUAL)
    {
        if (!comparable(a))
            fail(n, "uncomparable type");
        return BOOL;
    }
    if (op == TOKEN_AND || op == TOKEN_OR)
    {
        if (a != BOOL)
            fail(n, "logical operator requires bool");
        return BOOL;
    }
    if (!numeric(a) || (op == TOKEN_MODULO && !integral(a)))
        fail(n, "invalid numeric operands");
    if (op == TOKEN_LESS || op == TOKEN_LESS_EQUAL || op == TOKEN_GREATER || op == TOKEN_GREATER_EQUAL)
        return BOOL;
    return a;
}

static void fold(Check *c, Node *n, Type *t)
{
    Node *l = n->left, *r = n->right;
    if (!l->known || !r->known || t == FLOAT || t == DOUBLE)
        return;
    u64 a = l->number, b = r->number, result = 0;
    bool uns = t->kind == TY_UNSIGNED;
    i64 x = (i64)a, y = (i64)b, z = 0;
    bool less = uns ? a < b : x < y;
    bool same = t == STR ? string_match(l->text, r->text) : a == b;
    bool overflow = false;
    n->known = true;
    switch (n->op)
    {
    case TOKEN_EQUAL_EQUAL:
        n->number = same;
        return;
    case TOKEN_BANG_EQUAL:
        n->number = !same;
        return;
    case TOKEN_LESS:
        n->number = less;
        return;
    case TOKEN_LESS_EQUAL:
        n->number = less || same;
        return;
    case TOKEN_GREATER:
        n->number = !less && !same;
        return;
    case TOKEN_GREATER_EQUAL:
        n->number = !less;
        return;
    case TOKEN_AND:
        n->number = a && b;
        return;
    case TOKEN_OR:
        n->number = a || b;
        return;
    case TOKEN_PLUS:
        overflow = uns ? __builtin_add_overflow(a, b, &result) : __builtin_add_overflow(x, y, &z);
        break;
    case TOKEN_MINUS:
        overflow = uns ? __builtin_sub_overflow(a, b, &result) : __builtin_sub_overflow(x, y, &z);
        break;
    case TOKEN_STAR:
        overflow = uns ? __builtin_mul_overflow(a, b, &result) : __builtin_mul_overflow(x, y, &z);
        if (t == DEC)
            z /= 10000;
        break;
    default:
        if (!b)
            fail(n, "division by zero in constant");
        if (uns)
            result = n->op == TOKEN_SLASH ? a / b : a % b;
        else if (x == INT64_MIN && y == -1)
            overflow = n->op == TOKEN_SLASH;
        else
            z = n->op == TOKEN_SLASH ? (t == DEC ? x * 10000 : x) / y : x % y;
    }
    i64 max = (i64)maximum(t);
    if (overflow || (uns ? result > maximum(t) : z > max || z < -max - 1))
        fail(n, "constant overflow");
    n->number = uns ? result : (u64)z;
}

static void arity(Check *c, Node *n, unsigned count)
{
    Node *a = n->items;
    for (unsigned i = 0; i < count; i++)
    {
        if (!a)
            fail(n, "too few arguments");
        a = a->next;
    }
    if (a)
        fail(a, "too many arguments");
}

static Type *cast(Check *c, Node *n, Type *target)
{
    arity(c, n, 1);
    Node *arg = n->items;
    Type *source = expr(c, arg,
                        integral(target) && (arg->op == TOKEN_NUMBER ||
                                             (arg->kind == A_UNARY && arg->left->op == TOKEN_NUMBER))
                            ? target
                            : NULL);
    if (!numeric(source) || !numeric(target))
        fail(n, "conversion requires numeric types");
    n->builtin = B_CAST;
    if (arg->known && integral(source) && integral(target))
    {
        bool neg = source->kind == TY_SIGNED && (i64)arg->number < 0;
        if (neg ? target->kind == TY_UNSIGNED || 0 - arg->number > maximum(target) + 1
                : arg->number > maximum(target))
            fail(n, "integer conversion out of range");
        n->known = true;
        n->number = arg->number;
    }
    return target;
}

static Type *call(Check *c, Node *n)
{
    Node *fn = n->left, *arg = n->items;
    if (fn->kind == A_NAME)
    {
        Type *target = primitive(fn);
        if (target)
            return cast(c, n, target);
        if (!lookup(c, fn) && (named(fn, "len") || named(fn, "append") || named(fn, "delete")))
        {
            bool length = named(fn, "len"), append = named(fn, "append");
            arity(c, n, length ? 1 : 2);
            Type *t = expr(c, arg, NULL);
            if (length)
            {
                if (t != STR && t->kind != TY_ARRAY && t->kind != TY_SLICE && t->kind != TY_MAP)
                    fail(n, "len requires a collection or string");
                n->builtin = B_LEN;
                if (t == STR && arg->known)
                {
                    n->known = true;
                    n->number = arg->number;
                }
                return INT;
            }
            if (append ? t->kind != TY_SLICE : t->kind != TY_MAP)
                fail(n, append ? "append requires a slice" : "delete requires a map");
            expr(c, arg->next, append ? t->element : t->key);
            n->builtin = append ? B_APPEND : B_DELETE;
            return append ? t : VOID;
        }
    }
    Node *proc = resolve(c, fn);
    if (proc && proc->kind == A_TYPE_DECL && proc->type && proc->type->kind == TY_UNION)
    {
        arity(c, n, 1);
        expr(c, arg, proc->type);
        n->builtin = B_WRAP;
        return proc->type;
    }
    if (!proc && fn->kind == A_MEMBER)
    {
        Type *t = expr(c, fn->left, NULL);
        if (t->kind == TY_UNION && (named(fn, "is") || named(fn, "as")))
        {
            arity(c, n, 1);
            if (arg->kind != A_NAME && arg->kind != A_MEMBER && arg->kind != A_TYPE)
                fail(arg, "expected variant type");
            Type *v = type_of(c, arg);
            n->binding = variant(c, n, t, v);
            n->builtin = named(fn, "is") ? B_IS : B_AS;
            return n->builtin == B_IS ? BOOL : v;
        }
        if (t->kind == TY_CONTRACT)
            proc = find(t->decl->items, fn);
    }
    if (!proc || proc->kind != A_PROC || !proc->type)
        fail(fn, "expected a declared procedure");
    n->binding = proc;
    for (Node *a = proc->items; a; a = a->next)
    {
        if (!arg)
            fail(n, "too few arguments");
        expr(c, arg, a->type);
        arg = arg->next;
    }
    if (arg)
        fail(arg, "too many arguments");
    return proc->type;
}

static Type *composite(Check *c, Node *n)
{
    Type *t = type_of(c, n->left);
    u64 count = 0;
    for (Node *a = n->items; a; a = a->next)
    {
        count++;
        if (t->kind == TY_ARRAY || t->kind == TY_SLICE)
        {
            if (a->kind == A_PAIR)
                fail(a, "unexpected key");
            expr(c, a, t->element);
        }
        else if (t->kind == TY_MAP)
        {
            if (a->kind != A_PAIR)
                fail(a, "expected map key and value");
            expr(c, a->left, t->key);
            expr(c, a->right, t->element);
        }
        else if (t->kind == TY_STRUCT || t->kind == TY_CONTRACT)
        {
            if (a->kind != A_PAIR || a->left->kind != A_NAME)
                fail(a, "expected named field");
            Node *field = find(t->decl->items, a->left);
            if (!field)
                fail(a, "unknown field");
            for (Node *prev = n->items; prev != a; prev = prev->next)
                if (prev->binding == field)
                    fail(a, "duplicate field");
            a->binding = field;
            if (t->kind == TY_STRUCT)
                expr(c, a->right, field->type);
            else
            {
                Node *f = resolve(c, a->right);
                if (!f || f->kind != A_PROC || f->type != field->type)
                    fail(a, "contract signature mismatch");
                Node *x = f->items, *y = field->items;
                while (x && y && x->type == y->type)
                {
                    x = x->next;
                    y = y->next;
                }
                if (x || y)
                    fail(a, "contract signature mismatch");
                a->right->binding = f;
            }
        }
        else
            fail(n, "invalid initializer type");
    }
    if (t->kind == TY_ARRAY && count > t->count)
        fail(n, "too many array elements");
    if (t->kind == TY_STRUCT || t->kind == TY_CONTRACT)
        for (Node *f = t->decl->items; f; f = f->next)
            if (!count--)
                fail(n, "missing initializer");
    n->number = count;
    return t;
}

static Type *index_expr(Check *c, Node *n)
{
    Type *t = expr(c, n->left, NULL);
    if (t->kind == TY_MAP && n->kind == A_INDEX)
    {
        expr(c, n->right, t->key);
        n->writable = true;
        return t->element;
    }
    if (t->kind != TY_SLICE && t->kind != TY_ARRAY && t != STR)
        fail(n, "expected indexable value");
    if (n->kind == A_SLICE && t == STR)
        fail(n, "slicing requires an array or slice");
    if (n->right)
        expr(c, n->right, INT);
    if (n->body)
        expr(c, n->body, INT);
    bool bounded = t->kind == TY_ARRAY || (t == STR && n->left->known);
    u64 length = t == STR ? n->left->number : t->count;
    bool lo = !n->right || n->right->known, hi = n->body ? n->body->known : bounded;
    u64 start = n->right ? n->right->number : 0, end = n->body ? n->body->number : length;
    if (n->kind == A_SLICE)
    {
        if ((lo && start > INT32_MAX) || (hi && end > INT32_MAX) || (lo && hi && start > end) ||
            (bounded && ((lo && start > length) || (hi && end > length))))
            fail(n, "slice bounds out of range");
        return collection(c, TY_SLICE, NULL, t->element, 0);
    }
    if (lo && (start > INT32_MAX || (bounded && start >= length)))
        fail(n, t == STR ? "string index out of range" : "index out of range");
    if (t == STR)
    {
        if (bounded && lo)
        {
            String s = n->left->text;
            for (u64 i = 0; i <= start; i++)
            {
                UTF8 ch = utf8_decode(s.data, s.length);
                n->number = ch.cp;
                s = string_skip(s, ch.bytes);
            }
            n->known = true;
        }
        return INT;
    }
    n->writable = t->kind == TY_SLICE || n->left->writable;
    return t->element;
}

static Type *infer(Check *c, Node *n, Type *want)
{
    Node *l = n->left, *r = n->right;
    switch (n->kind)
    {
    case A_LITERAL:
        return literal(c, n, want, false);
    case A_COMPOSITE:
        return composite(c, n);
    case A_CALL:
        return call(c, n);
    case A_INDEX:
    case A_SLICE:
        return index_expr(c, n);
    case A_INTERPOLATE:
        c->program->interpolation = true;
        for (Node *a = n->items; a; a = a->next)
        {
            Type *t = expr(c, a, NULL);
            if (t != STR && t != BOOL && !numeric(t))
                fail(a, "invalid interpolation type");
        }
        return STR;
    case A_NAME:
    case A_MEMBER: {
        Node *s = resolve(c, n);
        if (!s && n->kind == A_MEMBER)
        {
            Node *owner = resolve(c, l);
            if (owner && owner->kind == A_TYPE_DECL && owner->type && owner->type->kind == TY_ENUM)
            {
                Node *item = find(owner->items, n);
                if (!item)
                    fail(n, "unknown enum member");
                n->known = true;
                n->number = item->number;
                return owner->type;
            }
            Type *t = expr(c, l, NULL);
            if (t == STR && (named(n, "length") || named(n, "bytes")))
            {
                n->builtin = named(n, "bytes") ? B_BYTES : B_LENGTH;
                n->known = l->known;
                n->number = n->builtin == B_BYTES ? l->text.length : l->number;
                return INT;
            }
            if (t->kind != TY_STRUCT)
                fail(n, "value has no fields");
            n->binding = find(t->decl->items, n);
            if (!n->binding)
                fail(n, "unknown field");
            n->writable = l->writable;
            return n->binding->type;
        }
        if (!s || !s->type || (s->kind != A_BIND && s->kind != A_PARAM && s->kind != A_NAME))
            fail(n, "unknown name '%.*s'", (int)n->token.text.length, (const char *)n->token.text.data);
        n->binding = s;
        n->writable = s->writable;
        n->known = s->known;
        n->number = s->number;
        n->text = s->text;
        return s->type;
    }
    case A_UNARY: {
        if (n->op == TOKEN_MINUS && (l->op == TOKEN_NUMBER || l->op == TOKEN_DECIMAL_LITERAL))
        {
            Type *t = literal(c, l, want, true);
            l->type = t;
            n->known = true;
            n->number = l->number;
            return t;
        }
        Type *t = expr(c, l, NULL);
        if (n->op == TOKEN_BANG ? t != BOOL : !numeric(t) || t->kind == TY_UNSIGNED)
            fail(n, "invalid unary operand");
        if (l->known && (t == FLOAT || t == DOUBLE))
            n->known = true;
        else if (l->known)
        {
            if (t != BOOL && l->number == 0 - (maximum(t) + 1))
                fail(n, "negation overflow");
            n->known = true;
            n->number = t == BOOL ? !l->number : 0 - l->number;
        }
        return t;
    }
    case A_BINARY: {
        Type *hint = want && integral(want) ? want : NULL;
        Type *a, *b;
        if (!hint && l->op == TOKEN_NUMBER && r->op != TOKEN_NUMBER)
        {
            b = expr(c, r, NULL);
            a = expr(c, l, integral(b) ? b : NULL);
        }
        else
        {
            a = expr(c, l, hint);
            b = expr(c, r, integral(a) ? a : NULL);
        }
        Type *t = binary(c, n, n->op, a, b);
        if (c->constant || a == STR)
            fold(c, n, a);
        return t;
    }
    default:
        fail(n, "expected expression");
        return NULL;
    }
}

static Type *expr(Check *c, Node *n, Type *expected)
{
    if (++c->depth > 256)
        fail(n, "expression nested too deeply");
    Type *t = n->type = infer(c, n, expected);
    c->depth--;
    if (expected && expected != t)
    {
        if (expected->kind == TY_UNION)
        {
            n->wrap = expected;
            n->id = variant(c, n, expected, t)->id;
            return expected;
        }
        fail(n, "expected %s, got %s", expected->name, t->name);
    }
    return t;
}

static void bind(Check *c, Node *n)
{
    Node *e = n->right;
    if (n->op == TOKEN_CONST)
    {
        n->type = constant(c, e, NULL);
        n->known = true;
        n->number = e->number;
        n->text = e->text;
    }
    else
    {
        n->type = expr(c, e, NULL);
        if (n->type == VOID)
            fail(n, "cannot bind a void value");
        n->writable = true;
    }
    if (c->scope)
        local(c, n);
}

enum
{
    STOP = 0,
    NEXT = 1,
    BREAK = 2,
    CONTINUE = 4
};
static unsigned statement(Check *c, Node *n);

static unsigned sequence(Check *c, Node *b, NodeKind role)
{
    Scope scope = {.parent = c->scope, .role = role};
    c->scope = &scope;
    if (role == A_PROC)
        for (Node *a = c->proc->items; a; a = a->next)
            local(c, a);
    unsigned flow = NEXT;
    for (Node *s = b->items; s; s = s->next)
    {
        unsigned exits = statement(c, s);
        if (flow & NEXT)
            flow = (flow & ~NEXT) | exits;
    }
    c->scope = scope.parent;
    return flow;
}

static unsigned statement(Check *c, Node *n)
{
    Node *l = n->left, *r = n->right;
    switch (n->kind)
    {
    case A_BLOCK:
        return sequence(c, n, A_BLOCK);
    case A_BIND:
        bind(c, n);
        break;
    case A_STATEMENT:
        expr(c, l, NULL);
        break;
    case A_ASSIGN: {
        Type *t = expr(c, l, NULL);
        if (!l->writable)
            fail(l, "assignment requires mutable storage");
        expr(c, r, t);
        if (n->op != TOKEN_EQUAL)
            binary(c, n, assignment_operator(n->op), t, t);
        break;
    }
    case A_IF: {
        expr(c, l, BOOL);
        unsigned yes = statement(c, n->body), no = r ? statement(c, r) : NEXT;
        return l->known ? (l->number ? yes : no) : yes | no;
    }
    case A_LOOP: {
        if (l)
            expr(c, l, n->op == TOKEN_RANGE ? INT : BOOL);
        Scope scope = {.parent = c->scope, .role = A_LOOP};
        c->scope = &scope;
        if (r)
        {
            r->type = INT;
            local(c, r);
        }
        n->id = ++c->serial;
        unsigned flow = statement(c, n->body);
        c->scope = scope.parent;
        return (flow & BREAK) || (l && (n->op == TOKEN_RANGE || !l->known || !l->number)) ? NEXT : STOP;
    }
    case A_SWITCH: {
        Type *t = expr(c, l, NULL);
        if (!integral(t) && t != BOOL && t->kind != TY_ENUM)
            fail(l, "invalid switch type");
        unsigned flow = STOP;
        bool def = false;
        for (Node *b = n->items; b; b = b->next)
        {
            if (!b->items && def)
                fail(b, "duplicate default");
            if (!b->items)
                def = true;
            for (Node *a = b->items; a; a = a->next)
            {
                constant(c, a, t);
                for (Node *prev = n->items;; prev = prev->next)
                {
                    for (Node *v = prev->items; v && v != a; v = v->next)
                        if (v->number == a->number)
                            fail(a, "duplicate case value");
                    if (prev == b)
                        break;
                }
            }
            flow |= sequence(c, b->body, A_SWITCH);
        }
        if (!def || (flow & BREAK))
            flow |= NEXT;
        return flow & ~BREAK;
    }
    case A_JUMP:
    case A_RETURN: {
        Scope *target = c->scope;
        for (; target; target = target->parent)
        {
            if (target->role == A_WHEN || target->role == A_LATER)
                fail(n, "cannot jump out of when or later");
            if (n->kind == A_RETURN
                    ? target->role == A_PROC
                    : target->role == A_LOOP || (target->role == A_SWITCH && n->op == TOKEN_BREAK))
                break;
        }
        if (!target)
            fail(n, "break or continue outside a valid block");
        if (n->kind == A_JUMP)
            return n->op == TOKEN_BREAK ? BREAK : CONTINUE;
        if (!l && c->proc->type != VOID)
            fail(n, "expected a return value");
        if (l && c->proc->type == VOID)
            fail(n, "procedure has no result type; use 'return;'");
        if (l)
            expr(c, l, c->proc->type);
        n->id = ++c->serial;
        return STOP;
    }
    case A_LATER:
    case A_WHEN: {
        if (n->kind == A_LATER)
        {
            n->binding = c->scope->deferred;
            c->scope->deferred = n;
        }
        Scope scope = {.parent = c->scope, .role = n->kind};
        for (Node *a = n->items; a; a = a->next)
        {
            a->type = expr(c, a, NULL);
            if (!a->writable)
                fail(a, "when requires mutable variables");
            a->id = a->binding->id;
        }
        c->scope = &scope;
        for (Node *a = n->items; a; a = a->next)
            local(c, a);
        statement(c, n->body);
        c->scope = scope.parent;
        break;
    }
    default:
        fail(n, "invalid statement");
    }
    return NEXT;
}

static void signature(Check *c, Node *n, bool main_proc)
{
    for (Node *a = n->items; a; a = a->next)
    {
        if (find(n->items, a) != a)
            fail(a, "duplicate parameter");
        a->type = type_of(c, a->left);
        a->id = ++c->serial;
        a->writable = true;
        if (main_proc)
        {
            if (a->type != INT)
                fail(a, "main parameters must be int");
            c->program->parameter_count++;
        }
    }
    n->type = n->left ? type_of(c, n->left) : main_proc ? INT : VOID;
    if (main_proc && n->type != INT)
        fail(n, "main must return int");
}

static void declaration(Check *c, Node *n)
{
    if (n->kind == A_SCOPE)
        return;
    if (find(c->module->declarations, n) != n)
        fail(n, "duplicate declaration");
    n->id = ++c->serial;
    if (n->kind == A_ACCESS)
        return;
    if (n->kind == A_BIND)
    {
        bind(c, n);
        return;
    }
    if (n->kind == A_PROC)
    {
        bool entry = c->module == c->program->root && named(n, "main");
        if (entry)
            c->program->entry = n;
        signature(c, n, entry);
        return;
    }
    unsigned count = 0;
    for (Node *a = n->items; a; a = a->next)
    {
        a->id = ++c->serial;
        if (n->op != TOKEN_UNION && find(n->items, a) != a)
            fail(a, "duplicate member");
        if (n->op == TOKEN_CONTRACT)
            signature(c, a, false);
        else if (n->op == TOKEN_ENUM)
            a->number = count;
        else if (n->op == TOKEN_STRUCT)
            a->type = type_of(c, a->left);
        else
        {
            type_of(c, a);
            for (Node *v = n->items; v != a; v = v->next)
                if (v->type == a->type)
                    fail(a, "duplicate variant");
        }
        count++;
    }
    n->type = new_type(c, n->op == TOKEN_ENUM       ? TY_ENUM
                          : n->op == TOKEN_STRUCT   ? TY_STRUCT
                          : n->op == TOKEN_CONTRACT ? TY_CONTRACT
                                                    : TY_UNION);
    n->type->decl = n;
}

bool analyze_program(Program *program)
{
    if (setjmp(program->failure))
        return false;
    Check state = {.program = program, .tail = &program->types}, *c = &state;
    for (Module *m = program->modules; m; m = m->next)
    {
        c->module = m;
        for (Node *n = m->declarations; n; n = n->next)
            declaration(c, n);
        for (Node *n = m->declarations; n; n = n->next)
        {
            if (n->kind != A_PROC)
                continue;
            c->proc = n;
            unsigned exits = sequence(c, n->body, A_PROC);
            if (n->type != VOID && (exits & NEXT))
                fail(n, "not all paths return a value");
        }
    }
    if (!program->entry)
        diagnostic(program, program->root, program->root->source.data, "missing proc main");
    return true;
}
