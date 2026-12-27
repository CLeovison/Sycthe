#include "c.h"
#include "../frontend/semantic.h"
#include "../runtime/native.h"

static const char *type(Type *t)
{
    switch (t->kind)
    {
    case TY_SIGNED:
        return t->bits == 8 ? "int8_t" : t->bits == 16 ? "int16_t" : t->bits == 32 ? "int32_t" : "I";
    case TY_UNSIGNED:
        return t->bits == 8 ? "uint8_t" : t->bits == 16 ? "uint16_t" : t->bits == 32 ? "uint32_t" : "U";
    case TY_STRING:
        return "SythString";
    case TY_DECIMAL:
        return "SythDecimal";
    case TY_BOOL:
        return "_Bool";
    default:
        return t->name;
    }
}

static void signature(FILE *out, Node *n, bool field)
{
    fprintf(out, field ? "%s (*s%u)(" : "static %s s%u(", type(n->type), n->id);
    if (!n->items)
        fputs("void", out);
    for (Node *a = n->items; a; a = a->next)
        fprintf(out, "%s s%u%s", type(a->type), a->id, a->next ? "," : "");
    fputc(')', out);
}

static bool copied(Type *t)
{
    return t->kind == TY_ARRAY || t->kind == TY_STRUCT || t->kind == TY_UNION;
}

static void sequence_type(FILE *out, Type *t)
{
    const char *name = t->name, *elem = type(t->element);
    fprintf(out, "typedef Sequence %s;\n", name);
    fprintf(out, "static %s *at_%s(Sequence a,I i){return ((%s*)a.data)+index_check(i,a.len);}\n", elem, name,
            elem);
    fprintf(out, "static Sequence make_%s(I len,const %s *src,I count){\n", name, elem);
    fprintf(out, "%s *data=allocate_values(len,sizeof(%s));\n", elem, elem);
    fputs("for(I i=0;i<count;i++)data[i]=src[i];\n", out);
    if (copied(t->element))
        fprintf(out, "for(I i=count;i<len;i++)data[i]=copy_%s((%s){0});\n", elem, elem);
    fputs("return (Sequence){data,len,len};}\n", out);
    if (t->kind == TY_ARRAY)
    {
        fprintf(out, "static Sequence copy_%s(Sequence a){Sequence r=make_%s(%u,a.data,a.len);", name, name,
                (unsigned)t->count);
        if (copied(t->element))
            fprintf(out, "for(I i=0;i<a.len;i++)*at_%s(r,i)=copy_%s(*at_%s(a,i));", name, elem, name);
        fputs("return r;}\n", out);
        fprintf(out,
                "static void assign_%s(Sequence *dst,Sequence src){"
                "if(!dst->data){*dst=src;return;}"
                "for(I i=0;i<dst->len;i++)",
                name);
        if (t->element->kind == TY_ARRAY)
            fprintf(out, "assign_%s(at_%s(*dst,i),*at_%s(src,i));}\n", elem, name, name);
        else
            fprintf(out, "*at_%s(*dst,i)=*at_%s(src,i);}\n", name, name);
    }
    else
    {
        fprintf(out,
                "static Sequence append_%s(Sequence a,%s item){Sequence r=a;"
                "if(a.len==a.capacity){r.capacity=a.len?2*a.len:1;"
                "r.data=allocate_values(r.capacity,sizeof(%s));",
                name, elem, elem);
        if (copied(t->element))
            fprintf(out, "for(I i=0;i<a.len;i++)*at_%s(r,i)=copy_%s(*at_%s(a,i));", name, elem, name);
        else
            fprintf(out, "for(I i=0;i<a.len;i++)*at_%s(r,i)=*at_%s(a,i);", name, name);
        fprintf(out, "}r.len++;*at_%s(r,a.len)=item;return r;}\n", name);
    }
}

static void map_type(FILE *out, Type *t)
{
    const char *name = t->name, *key = type(t->key), *val = type(t->element);
    fprintf(out, "typedef struct {%s key;%s value;} Pair%s;\n", key, val, name);
    fprintf(out, "typedef struct Entry%s {Pair%s item;struct Entry%s *next;} Entry%s;\n", name, name, name,
            name);
    fprintf(out, "typedef struct {Entry%s *first;I len;} *%s;\n", name, name);
    fprintf(out, "static %s *slot_%s(%s m,%s k,int create){\n", val, name, name, key);
    fputs("if(!m)fail(\"uninitialized map\");\n", out);
    const char *eq = t->key->kind == TY_STRING ? "equal(e->item.key,k)" : "e->item.key==k";
    fprintf(out, "for(Entry%s *e=m->first;e;e=e->next)if(%s)return &e->item.value;\n", name, eq);
    fputs("if(!create)fail(\"map key not found\");\n", out);
    fprintf(out,
            "Entry%s *e=allocate_values(1,sizeof(*e));e->item.key=k;e->next=m->first;"
            "m->first=e;m->len++;return &e->item.value;}\n",
            name);
    fprintf(out, "static void delete_%s(%s m,%s k){if(!m)return;Entry%s **link=&m->first;\n", name, name, key,
            name);
    fprintf(out, "while(*link){Entry%s *e=*link;if(%s){*link=e->next;m->len--;return;}link=&e->next;}}\n",
            name, eq);
    fprintf(out,
            "static %s make_%s(I len,Pair%s *pairs){%s m=allocate_values(1,sizeof(*m));"
            "for(I i=0;i<len;i++)*slot_%s(m,pairs[i].key,1)=pairs[i].value;return m;}\n",
            name, name, name, name, name);
    fprintf(out, "static I len_%s(%s m){return m?m->len:0;}\n", name, name);
}

static void declaration(FILE *out, Type *t)
{
    if (t->kind == TY_MAP)
    {
        map_type(out, t);
        return;
    }
    if (t->kind == TY_ARRAY || t->kind == TY_SLICE)
    {
        sequence_type(out, t);
        return;
    }
    if (t->kind == TY_ENUM)
    {
        fprintf(out, "typedef int32_t %s;\n", t->name);
        return;
    }
    bool tagged = t->kind == TY_UNION;
    fputs(tagged ? "typedef struct {unsigned kind;union {\n" : "typedef struct {\n", out);
    for (Node *a = t->decl->items; a; a = a->next)
    {
        if (t->kind == TY_CONTRACT)
            signature(out, a, true);
        else
            fprintf(out, "%s s%u", type(a->type), a->id);
        fputs(";\n", out);
    }
    if (tagged)
        fputs("}payload;", out);
    fprintf(out, "}%s;\n", t->name);
    if (tagged)
        for (Node *a = t->decl->items; a; a = a->next)
            fprintf(out, "static %s get%u(%s u){tag(u.kind,%u);return u.payload.s%u;}\n", type(a->type),
                    a->id, t->name, a->id, a->id);
    if (copied(t))
    {
        fprintf(out, "static %s copy_%s(%s v){", t->name, t->name, t->name);
        for (Node *a = t->decl->items; a; a = a->next)
        {
            if (!copied(a->type))
                continue;
            if (tagged)
                fprintf(out, "if(v.kind==%u)", a->id);
            const char *base = tagged ? "v.payload" : "v";
            fprintf(out, "%s.s%u=copy_%s(%s.s%u);", base, a->id, type(a->type), base, a->id);
        }
        fputs("return v;}\n", out);
    }
}

static void expression(FILE *out, Node *n);
static void value(FILE *out, Node *n)
{
    bool copy = !n->wrap && copied(n->type) && n->kind != A_COMPOSITE && n->kind != A_CALL;
    if (copy)
        fprintf(out, "copy_%s(", type(n->type));
    expression(out, n);
    if (copy)
        fputc(')', out);
}

static void conversion(FILE *out, Node *n)
{
    Node *arg = n->items;
    Type *src = arg->type, *dst = n->type;
    if (src == dst)
    {
        expression(out, arg);
        return;
    }
    bool real = src->kind == TY_DOUBLE || src->kind == TY_FLOAT;
    if (dst->kind == TY_FLOAT || dst->kind == TY_DOUBLE)
    {
        fputs(dst->kind == TY_FLOAT ? "narrow_float(" : "finite_d(", out);
        expression(out, arg);
        if (src->kind == TY_DECIMAL)
            fputs("/10000.0L", out);
        fputc(')', out);
        return;
    }
    if (dst->kind == TY_DECIMAL)
    {
        fputs("real_i((long double)(", out);
        expression(out, arg);
        fputs(")*10000.0L,32)", out);
        return;
    }
    bool uns = dst->kind == TY_UNSIGNED;
    const char *function = real                       ? (uns ? "real_u" : "real_i")
                           : src->kind == TY_UNSIGNED ? (uns ? "limit_u" : "to_i")
                                                      : (uns ? "to_u" : "limit_i");
    fprintf(out, "%s(", function);
    expression(out, arg);
    if (src->kind == TY_DECIMAL)
        fputs("/10000LL", out);
    fprintf(out, ",%u)", dst->bits);
}

static void call(FILE *out, Node *n)
{
    Node *arg = n->items, *fn = n->left;
    switch (n->builtin)
    {
    case B_CAST:
        conversion(out, n);
        return;
    case B_WRAP:
        value(out, arg);
        return;
    case B_IS:
        fputc('(', out);
        expression(out, fn->left);
        fprintf(out, ".kind==%u)", n->binding->id);
        return;
    case B_AS:
        fprintf(out, "get%u(", n->binding->id);
        expression(out, fn->left);
        fputc(')', out);
        return;
    case B_LEN:
        if (arg->type->kind == TY_MAP)
            fprintf(out, "len_%s(", type(arg->type));
        else
            fputc('(', out);
        expression(out, arg);
        fputs(arg->type->kind == TY_MAP ? ")" : arg->type->kind == TY_STRING ? ").length" : ").len", out);
        return;
    case B_APPEND:
    case B_DELETE:
        fprintf(out, "%s_%s(", n->builtin == B_APPEND ? "append" : "delete", type(arg->type));
        break;
    default:
        if (fn->kind == A_MEMBER && !n->binding->body)
        {
            expression(out, fn->left);
            fputc('.', out);
        }
        fprintf(out, "s%u(", n->binding->id);
    }
    for (; arg; arg = arg->next)
    {
        value(out, arg);
        if (arg->next)
            fputc(',', out);
    }
    fputc(')', out);
}

static void initializer(FILE *out, Node *n)
{
    Type *t = n->type;
    bool map = t->kind == TY_MAP, sequence = t->kind == TY_ARRAY || t->kind == TY_SLICE;
    if (map)
        fprintf(out, "make_%s(%u,", type(t), (unsigned)n->number);
    else if (sequence)
        fprintf(out, "make_%s(%u,", type(t), (unsigned)(t->kind == TY_ARRAY ? t->count : n->number));
    else
        fprintf(out, "((%s)", type(t));
    if (n->items)
    {
        if (map)
            fprintf(out, "(Pair%s[])", type(t));
        if (sequence)
            fprintf(out, "(%s[])", type(t->element));
        fputc('{', out);
        for (Node *a = n->items; a; a = a->next)
        {
            if (map)
            {
                fputc('{', out);
                value(out, a->left);
                fputc(',', out);
                value(out, a->right);
                fputc('}', out);
            }
            else if (sequence)
                value(out, a);
            else
            {
                fprintf(out, ".s%u=", a->binding->id);
                if (t->kind == TY_CONTRACT)
                    fprintf(out, "s%u", a->right->binding->id);
                else
                    value(out, a->right);
            }
            fputc(',', out);
        }
        fputc('}', out);
    }
    else
        fputs("NULL", out);
    if (sequence)
        fprintf(out, ",%u", (unsigned)n->number);
    fputc(')', out);
}

static void index_value(FILE *out, Node *n)
{
    Type *t = n->left->type;
    if (t->kind == TY_STRING)
        fputs("scalar_at(", out);
    else
        fprintf(out, t->kind == TY_MAP ? "(*slot_%s(" : "(*at_%s(", type(t));
    expression(out, n->left);
    fputc(',', out);
    expression(out, n->right);
    if (t->kind == TY_MAP)
        fputs(",0", out);
    fputs(t->kind == TY_STRING ? ")" : "))", out);
}

static const char *operator_text(TokenType op)
{
    switch (op)
    {
    case TOKEN_PLUS:
        return "+";
    case TOKEN_MINUS:
        return "-";
    case TOKEN_STAR:
        return "*";
    case TOKEN_SLASH:
        return "/";
    case TOKEN_MODULO:
        return "%";
    case TOKEN_LESS:
        return "<";
    case TOKEN_GREATER:
        return ">";
    case TOKEN_LESS_EQUAL:
        return "<=";
    case TOKEN_GREATER_EQUAL:
        return ">=";
    case TOKEN_EQUAL_EQUAL:
        return "==";
    case TOKEN_BANG_EQUAL:
        return "!=";
    case TOKEN_AND:
        return "&&";
    default:
        return "||";
    }
}

static void binary(FILE *out, Type *t, TokenType op, Node *l, Node *r, bool arithmetic)
{
    const char *symbol = operator_text(op);
    bool integer = t->kind == TY_SIGNED || t->kind == TY_UNSIGNED;
    bool checked = arithmetic && (integer || t->kind == TY_DECIMAL);
    if (checked)
        fprintf(out, "%s('%s',",
                t->kind == TY_SIGNED ? "signed_op"
                : integer            ? "unsigned_op"
                                     : "fixed_op",
                symbol);
    else if (t->kind == TY_STRING)
        fputs(op == TOKEN_EQUAL_EQUAL ? "equal(" : "(!equal(", out);
    else if (arithmetic)
        fputs(t->kind == TY_FLOAT ? "finite_f(" : "finite_d(", out);
    else
        fputc('(', out);
    if (l)
        expression(out, l);
    else
        fputs("*target", out);
    fputs(checked || t->kind == TY_STRING ? "," : symbol, out);
    bool divisor = !checked && op == TOKEN_SLASH;
    if (divisor)
        fputs(t->kind == TY_FLOAT ? "nonzero_f(" : "nonzero_d(", out);
    expression(out, r);
    if (divisor || (t->kind == TY_STRING && op == TOKEN_BANG_EQUAL))
        fputc(')', out);
    if (checked && integer)
        fprintf(out, ",%u", t->bits);
    fputc(')', out);
}

static void known(FILE *out, Node *n)
{
    if (n->type->kind == TY_STRING)
    {
        fputs("((SythString){\"", out);
        for (u64 i = 0; i < n->text.length; i++)
            fprintf(out, "\\%03o", (unsigned)n->text.data[i]);
        fprintf(out, "\",%u,%u})", (unsigned)n->text.length, (unsigned)n->number);
    }
    else if (n->type->kind == TY_FLOAT || n->type->kind == TY_DOUBLE)
    {
        if (n->kind == A_UNARY)
        {
            fputs("(-", out);
            expression(out, n->left);
            fputc(')', out);
            return;
        }
        if (n->binding)
        {
            expression(out, n->binding->right);
            return;
        }
        String s = n->token.text;
        bool single = n->type->kind == TY_FLOAT, dot = false;
        if (single)
            s.length--;
        for (u64 i = 0; i < s.length; i++)
            if (s.data[i] == '.')
                dot = true;
        fprintf(out, "(%.*s%s%s)", (int)s.length, (const char *)s.data, dot ? "" : ".0", single ? "f" : "");
    }
    else if (n->type->kind == TY_UNSIGNED)
        fprintf(out, "%lluULL", (unsigned long long)n->number);
    else if ((i64)n->number == INT64_MIN)
        fputs("INT64_MIN", out);
    else
        fprintf(out, "(%lldLL)", (long long)n->number);
}

static void expression(FILE *out, Node *n)
{
    Node *l = n->left, *r = n->right;
    Type *t = n->type;
    if (n->wrap)
    {
        fprintf(out, "((%s){.kind=%u,.payload.s%u=", type(n->wrap), n->id, n->id);
        if (copied(t))
            fprintf(out, "copy_%s(", type(t));
    }
    if (n->known)
        known(out, n);
    else
        switch (n->kind)
        {
        case A_NAME:
            fprintf(out, "s%u", n->binding->id);
            break;
        case A_MEMBER:
            expression(out, l);
            if (n->builtin == B_LENGTH || n->builtin == B_BYTES)
                fputs(n->builtin == B_LENGTH ? ".length" : ".bytes", out);
            else
                fprintf(out, ".s%u", n->binding->id);
            break;
        case A_CALL:
            call(out, n);
            break;
        case A_COMPOSITE:
            initializer(out, n);
            break;
        case A_INDEX:
            index_value(out, n);
            break;
        case A_SLICE:
            fputs("view(", out);
            expression(out, l);
            fputc(',', out);
            if (r)
                expression(out, r);
            else
                fputc('0', out);
            fputc(',', out);
            if (n->body)
                expression(out, n->body);
            else
                fputc('0', out);
            fprintf(out, ",%d,sizeof(%s))", !n->body, type(t->element));
            break;
        case A_UNARY:
            if (t->kind == TY_SIGNED || t->kind == TY_DECIMAL)
            {
                fputs("signed_op('-',0,", out);
                expression(out, l);
                fprintf(out, ",%u)", t->kind == TY_DECIMAL ? 32 : t->bits);
            }
            else
            {
                fputs(n->op == TOKEN_MINUS ? "(-" : "(!", out);
                expression(out, l);
                fputc(')', out);
            }
            break;
        case A_BINARY:
            binary(out, l->type, n->op, l, r, t->kind != TY_BOOL);
            break;
        case A_INTERPOLATE: {
            unsigned count = 0;
            fputs("join((SythString[]){", out);
            for (Node *a = n->items; a; a = a->next)
            {
                TypeKind k = a->type->kind;
                if (k != TY_STRING)
                    fprintf(out, "show_%s(",
                            k == TY_SIGNED     ? "int"
                            : k == TY_UNSIGNED ? "uint"
                            : k == TY_BOOL     ? "bool"
                            : k == TY_FLOAT    ? "float"
                            : k == TY_DOUBLE   ? "double"
                                               : "decimal");
                expression(out, a);
                if (k != TY_STRING)
                    fputc(')', out);
                fputc(',', out);
                count++;
            }
            fprintf(out, "},%u)", count);
            break;
        }
        default:
            fputs("\n#error invalid expression node\n", out);
        }
    if (n->wrap)
        fputs(copied(t) ? ")})" : "})", out);
}

typedef struct Frame Frame;
struct Frame
{
    Frame *parent;
    NodeKind role;
    Node *pending;
};
static void statement(FILE *out, Frame *frame, Node *n);

static void cleanup(FILE *out, Frame *frame, TokenType jump)
{
    for (; frame; frame = frame->parent)
    {
        for (Node *d = frame->pending; d; d = d->binding)
        {
            Frame deferred = {.parent = frame, .role = A_LATER};
            fputs("{\n", out);
            statement(out, &deferred, d->body);
            if (deferred.pending)
                cleanup(out, &deferred, TOKEN_EOF);
            fputs("}\n", out);
        }
        if (jump == TOKEN_EOF || (jump != TOKEN_RETURN && frame->role == A_LOOP) ||
            (jump == TOKEN_BREAK && frame->role == A_SWITCH))
            break;
    }
}

static void block(FILE *out, Frame *parent, Node *b, NodeKind role)
{
    Frame frame = {.parent = parent, .role = role};
    fputs("{\n", out);
    for (Node *s = b->items; s; s = s->next)
        statement(out, &frame, s);
    cleanup(out, &frame, TOKEN_EOF);
    fputs("}\n", out);
}

static void statement(FILE *out, Frame *frame, Node *n)
{
    Node *l = n->left, *r = n->right;
    switch (n->kind)
    {
    case A_BLOCK:
        block(out, frame, n, A_BLOCK);
        break;
    case A_LATER:
        frame->pending = n;
        break;
    case A_WHEN:
        block(out, frame, n->body, A_WHEN);
        break;
    case A_BIND:
        if (!n->known)
        {
            fprintf(out, "%s s%u=", type(n->type), n->id);
            value(out, r);
            fputs(";\n", out);
        }
        break;
    case A_ASSIGN:
        if (l->kind == A_INDEX && l->left->type->kind == TY_MAP && n->op == TOKEN_EQUAL)
        {
            // The RHS may read the same map. Insert the key only after evaluating it.
            Type *map = l->left->type;
            fprintf(out, "{%s m=", type(map));
            expression(out, l->left);
            fprintf(out, ";%s key=", type(map->key));
            expression(out, l->right);
            fprintf(out, ";%s item=", type(l->type));
            value(out, r);
            fprintf(out, ";*slot_%s(m,key,1)=item;}\n", type(map));
            break;
        }
        fprintf(out, "{%s *target=&", type(l->type));
        expression(out, l);
        if (l->type->kind == TY_ARRAY)
        {
            fprintf(out, ";assign_%s(target,", type(l->type));
            value(out, r);
            fputc(')', out);
        }
        else
        {
            fputs(";*target=", out);
            if (n->op == TOKEN_EQUAL)
                value(out, r);
            else
                binary(out, l->type, assignment_operator(n->op), NULL, r, true);
        }
        fputs(";}\n", out);
        break;
    case A_STATEMENT:
        fputs("(void)(", out);
        expression(out, l);
        fputs(");\n", out);
        break;
    case A_RETURN:
        if (l)
        {
            fprintf(out, "%s result%u=", type(l->wrap ? l->wrap : l->type), n->id);
            value(out, l);
            fputs(";\n", out);
        }
        cleanup(out, frame, TOKEN_RETURN);
        if (l)
            fprintf(out, "return result%u;\n", n->id);
        else
            fputs("return;\n", out);
        break;
    case A_JUMP:
        cleanup(out, frame, n->op);
        fputs(n->op == TOKEN_BREAK ? "break;\n" : "continue;\n", out);
        break;
    case A_IF:
        fputs("if(", out);
        expression(out, l);
        fputc(')', out);
        statement(out, frame, n->body);
        if (r)
        {
            fputs("else ", out);
            statement(out, frame, r);
        }
        break;
    case A_LOOP:
        if (n->op == TOKEN_RANGE)
        {
            unsigned i = r ? r->id : n->id;
            fprintf(out, "for(int32_t s%u=0,limit%u=", i, i);
            expression(out, l);
            fprintf(out, ";s%u<limit%u;++s%u)", i, i, i);
        }
        else if (l)
        {
            fputs("while(", out);
            expression(out, l);
            fputc(')', out);
        }
        else
            fputs("for(;;)", out);
        block(out, frame, n->body, A_LOOP);
        break;
    case A_SWITCH:
        fputs("switch(", out);
        expression(out, l);
        fputs("){\n", out);
        for (Node *b = n->items; b; b = b->next)
        {
            if (!b->items)
                fputs("default:\n", out);
            for (Node *a = b->items; a; a = a->next)
            {
                fputs("case ", out);
                expression(out, a);
                fputs(":\n", out);
            }
            block(out, frame, b->body, A_SWITCH);
            fputs("break;\n", out);
        }
        fputs("}\n", out);
        break;
    default:
        fputs("\n#error invalid statement node\n", out);
    }
}

void emit_program(FILE *out, const Program *program)
{
    emit_numbers(out);
    if (program->collections)
        emit_arena(out);
    for (Type *t = program->types; t; t = t->next)
        declaration(out, t);
    for (Module *m = program->modules; m; m = m->next)
    {
        for (Node *n = m->declarations; n; n = n->next)
            if (n->kind == A_PROC)
            {
                signature(out, n, false);
                fputs(";\n", out);
            }
        for (Node *n = m->declarations; n; n = n->next)
            if (n->kind == A_PROC)
            {
                signature(out, n, false);
                block(out, NULL, n->body, A_PROC);
            }
    }
}
