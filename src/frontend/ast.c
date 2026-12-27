#include "ast.h"
#include <stdio.h>

void *ast_alloc(Program *program, size_t bytes)
{
    void *data = arena_push(program->arena, bytes);
    if (!data)
    {
        fputs("compiler arena exhausted\n", stderr);
        longjmp(program->failure, 1);
    }
    return data;
}

void diagnostic(Program *program, Module *module, const u8 *at, const char *fmt, ...)
{
    String source = module->source;
    const u8 *start = source.data, *end = start + source.length;
    size_t line = 1, column = 1;
    for (const u8 *it = start; it < at; it++)
        if (*it == '\n')
        {
            line++;
            start = it + 1;
        }
    if (line == 1 && at - start >= 3 &&
        string_match(string_prefix(source, 3), STRING_LITERAL("\xef\xbb\xbf")))
        start += 3;
    for (const u8 *it = start; it < at; it++)
        if ((*it & 0xc0) != 0x80)
            column++;
    fprintf(stderr, "%s:%zu:%zu: error: ", module->path, line, column);
    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fputc('\n', stderr);
    const u8 *stop = start;
    while (stop < end && *stop != '\n' && *stop != '\r')
        stop++;
    if (stop > start && stop - start <= 240 && at <= stop)
    {
        fprintf(stderr, "  %.*s\n  ", (int)(stop - start), (const char *)start);
        for (const u8 *it = start; it < at; it++)
            if ((*it & 0xc0) != 0x80)
                fputc(*it == '\t' ? '\t' : ' ', stderr);
        fputs("^\n", stderr);
    }
    longjmp(program->failure, 1);
}
