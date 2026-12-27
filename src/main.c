#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include "frontend/parser.h"
#include "frontend/semantic.h"
#include "backend/c.h"

#ifdef _WIN32
#define OUTPUT "program.exe"
#define popen _popen
#define pclose _pclose
#else
#include <signal.h>
#define OUTPUT "program"
#endif

static void emit_interpolation(FILE *out)
{
    fputs(
        "static char storage[64u*1024*1024];\n"
        "static size_t used;\n"
        "static char *reserve(size_t n){\n"
        "  if(n>sizeof(storage)-used)fail(\"interpolation arena exhausted\");\n"
        "  char *start=storage+used; used+=n; return start;\n"
        "}\n"
        "static SythString join(const SythString *parts,unsigned count){\n"
        "  SythString result={storage+used,0,0};\n"
        "  for(unsigned i=0;i<count;i++){\n"
        "    SythString s=parts[i]; char *dest=reserve(s.bytes);\n"
        "    for(long long j=0;j<s.bytes;j++)dest[j]=s.data[j];\n"
        "    result.bytes+=s.bytes; result.length+=s.length;\n"
        "  }\n"
        "  return result;\n"
        "}\n"
        "static SythString formatted(const char *buf,int n){\n"
        "  if(n<0||n>=64)fail(\"numeric formatting failed\");\n"
        "  char *dest=reserve(n); for(int i=0;i<n;i++)dest[i]=buf[i];\n"
        "  return (SythString){dest,n,n};\n"
        "}\n"
        "static SythString show_int(long long x){char b[64];return formatted(b,snprintf(b,64,\"%lld\",x));}\n"
        "static SythString show_uint(unsigned long long x){char b[64];return formatted(b,snprintf(b,64,\"%llu\",x));}\n"
        "static SythString show_bool(_Bool x){return x?(SythString){\"true\",4,4}:(SythString){\"false\",5,5};}\n"
        "static SythString show_float(float x){char b[64];return formatted(b,snprintf(b,64,\"%.9g\",x));}\n"
        "static SythString show_double(double x){char b[64];return formatted(b,snprintf(b,64,\"%.17g\",x));}\n"
        "static SythString show_decimal(SythDecimal x){\n"
        "  char b[64]; long long n=x<0?-x:x;\n"
        "  return formatted(b,snprintf(b,64,\"%s%lld.%04lld\",x<0?\"-\":\"\",n/10000,n%10000));\n"
        "}\n", out);
}

static bool generate_c(FILE *out, const Program *program)
{
    fputs("#define _DEFAULT_SOURCE\n#include <stdio.h>\n"
          "#include <stdint.h>\n#include <stdlib.h>\n#include <math.h>\n"
          "typedef long long SythDecimal;\n"
          "typedef struct {const char *data; long long bytes,length;} SythString;\n"
          "static _Bool equal(SythString a,SythString b){"
          "if(a.bytes!=b.bytes)return 0;"
          "for(long long i=0;i<a.bytes;i++)if(a.data[i]!=b.data[i])return 0;"
          "return 1;}\n"
          "static void fail(const char *s){fprintf(stderr,\"%s\\n\",s);exit(1);}\n"
          "static float finite_f(float n){if(!isfinite(n))fail(\"float overflow\");return n;}\n"
          "static double finite_d(double n){if(!isfinite(n))fail(\"double overflow\");return n;}\n"
          "static float nonzero_f(float n){if(!n)fail(\"division by zero\");return n;}\n"
          "static double nonzero_d(double n){if(!n)fail(\"division by zero\");return n;}\n"
          "static long long scalar_at(SythString s,long long index){\n"
          "  if(index<0||index>=s.length)fail(\"string index out of range\");\n"
          "  const unsigned char *p=(const unsigned char *)s.data;\n"
          "  for(;;){\n"
          "    unsigned lead=*p++,n=lead<128?0:lead<224?1:lead<240?2:3;\n"
          "    if(index--){p+=n;continue;}\n"
          "    unsigned cp=lead & (n?(63u>>n):127u);\n"
          "    while(n--)cp=(cp<<6)|(*p++ & 63u);\n"
          "    return cp;\n"
          "  }\n"
          "}\n"
          "static long long check(long long n){if(n<INT32_MIN||n>INT32_MAX)"
          "fail(\"integer overflow\");return n;}\n"
          "static long long divisor(long long n){if(!n)fail(\"division by zero\");return n;}\n"
          "static void tag(int got,int want){if(got!=want)fail(\"wrong union variant\");}\n", out);
    if (program->interpolation) emit_interpolation(out);
    emit_program(out, program);
    fputs("int main(int argc, char **argv) {\n", out);
    fprintf(out, "if (argc != %u) { fputs(\"expected %u integer arguments\\n\", stderr); return 1; }\n",
            program->parameter_count + 1, program->parameter_count);
    if (program->parameter_count)
    {
        fprintf(out, "long long args[%u];\n", program->parameter_count);
        fputs("for (int i = 1; i < argc; i++) {\n"
              "  const char *p = argv[i];\n"
              "  int negative = *p == '-';\n"
              "  if (negative || *p == '+') p++;\n"
              "  const char *start = p;\n"
              "  long long n = 0;\n"
              "  while (*p >= '0' && *p <= '9' && n <= INT32_MAX) n = n * 10 + (*p++ - '0');\n"
              "  if (negative) n = -n;\n"
              "  if (start == p || *p || n < INT32_MIN || n > INT32_MAX) {\n"
              "    fputs(\"expected a 32-bit integer\\n\", stderr); return 1;\n"
              "  }\n"
              "  args[i-1] = n;\n"
              "}\n", out);
    }

    fprintf(out, "printf(\"%%lld\\n\", (long long)s%u(", program->entry->id);
    for (u32 i = 0; i < program->parameter_count; i++)
        fprintf(out, "%sargs[%u]", i ? "," : "", i);
    fputs("));\nreturn 0;\n}\n", out);
    return !ferror(out) && fflush(out) == 0;
}

static bool compile_native(const Program *program)
{
#ifndef _WIN32
    signal(SIGPIPE, SIG_IGN);
#endif
    FILE *gcc = popen("gcc -std=c99 -pedantic-errors -Werror=return-type -Werror=overflow -x c - -o " OUTPUT, "w");
    if (!gcc)
    {
        perror("starting gcc");
        return false;
    }
    bool written = generate_c(gcc, program);
    int status = pclose(gcc);
    if (!written || status != 0)
    {
        fprintf(stderr, "native compilation failed (GCC status %d)\n", status);
        return false;
    }
    return true;
}

int main(int argc, char **argv)
{
    bool check = argc > 1 && string_match(string_from_cstr(argv[1]), STRING_LITERAL("--check"));
    int input = check ? 2 : 1;
    String path = argc == input + 1 ? string_from_cstr(argv[input]) : string_init();
    String extension = STRING_LITERAL(".syth");
    if (!string_ends_with(path, extension))
    {
        fprintf(stderr, "usage: sycthe [--check] source.syth\n");
        return 1;
    }
    Arena *arena = arena_create(KiB(64), MiB(64));
    if (!arena)
    {
        fprintf(stderr, "could not create compiler arena\n");
        return 1;
    }
    Program program;
    bool ok = parse_program(arena, argv[input], &program) && analyze_program(&program) &&
              (check || compile_native(&program));
    arena_release(arena);
    if (!ok)
        return 1;
    puts(check ? "Check passed" : "Built " OUTPUT);
    return 0;
}
