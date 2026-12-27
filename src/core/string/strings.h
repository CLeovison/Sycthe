#ifndef strings_h
#define strings_h

#include <stdbool.h>
#include <stdarg.h>
#include "../memory/arena.h"


typedef struct
{
    const u8 *data;
    u64 length;
} String;

typedef struct StringNode StringNode;
struct StringNode
{
    String value;
    StringNode *next;
};

typedef struct
{
    StringNode *first, *last;
    u64 bytes, count;
} StringList;

#define STRING_LITERAL(text) ((String){(const u8 *)(text), sizeof(text) - 1})

String string_init(void);
// Borrowed views use byte offsets and never allocate.
String string_view(const u8 *data, u64 length);
String string_slice(String s, u64 start, u64 end);
String string_skip(String s, u64 count);
String string_prefix(String s, u64 count);
bool string_ends_with(String s, String suffix);
String string_from_cstr(const char *text);
bool byte_is_space(u8 c);
bool byte_is_digit(u8 c);
u8 byte_digit_value(u8 c);
bool byte_is_alpha(u8 c);
String string_create(Arena *arena, const u8 *data, u64 length);
String string_append(Arena *arena, String s1, const u8 *data, u64 length);
String string_formatv(Arena *arena, const char *pattern, va_list args);
bool string_list_push(Arena *arena, StringList *list, String value);
String string_join(Arena *arena, const StringList *list, String separator);
u64 string_length(String s);
bool string_match(String s1, String s2);
String string_trim(String s1);



#endif
