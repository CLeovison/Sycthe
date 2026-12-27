#include "strings.h"
#include <stdio.h>

bool byte_is_space(u8 c)
{
    return c == ' ' || (c >= '\t' && c <= '\r');
}

bool byte_is_digit(u8 c)
{
    return c >= '0' && c <= '9';
}

u8 byte_digit_value(u8 c)
{
    if (byte_is_digit(c)) return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return UINT8_MAX;
}

bool byte_is_alpha(u8 c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

String string_from_cstr(const char *text)
{
    u64 length = 0;
    while (text[length])
        length++;
    return (String){(const u8 *)text, length};
}

String string_init(void)
{
    return (String){0};
}

String string_view(const u8 *data, u64 length)
{
    return (String){data, length};
}

String string_slice(String s, u64 start, u64 end)
{
    if (end > s.length) end = s.length;
    if (start > end) start = end;
    return string_view(start ? s.data + start : s.data, end - start);
}

String string_skip(String s, u64 count)
{
    return string_slice(s, count, s.length);
}

String string_prefix(String s, u64 count)
{
    return string_slice(s, 0, count);
}

bool string_ends_with(String s, String suffix)
{
    return suffix.length <= s.length && string_match(string_skip(s, s.length - suffix.length), suffix);
}

String string_formatv(Arena *arena, const char *pattern, va_list args)
{
    va_list measure;
    va_copy(measure, args);
    int size = vsnprintf(NULL, 0, pattern, measure);
    va_end(measure);
    if (size < 0) return string_init();
    u8 *data = arena_push(arena, (u64)size + 1);
    if (!data || vsnprintf((char *)data, (size_t)size + 1, pattern, args) != size)
        return string_init();
    return string_view(data, size);
}

String string_create(Arena *arena, const u8 *data, u64 length)
{
    return string_append(arena, string_init(), data, length);
}

bool string_list_push(Arena *arena, StringList *list, String value)
{
    if (value.length > SIZE_MAX - list->bytes) return false;
    StringNode *node = arena_push(arena, sizeof(*node));
    if (!node) return false;
    *node = (StringNode){value, NULL};
    if (list->last) list->last->next = node;
    else list->first = node;
    list->last = node;
    list->bytes += value.length;
    list->count++;
    return true;
}

String string_join(Arena *arena, const StringList *list, String separator)
{
    u64 gaps = list->count ? list->count - 1 : 0;
    if (list->bytes >= SIZE_MAX || (gaps && separator.length > (SIZE_MAX - 1 - list->bytes) / gaps))
        return string_init();
    u8 *data = arena_push(arena, list->bytes + gaps * separator.length + 1);
    if (!data) return string_init();
    u64 pos = 0;
    for (StringNode *node = list->first; node; node = node->next)
    {
        if (node != list->first)
            for (u64 i = 0; i < separator.length; i++)
                data[pos++] = separator.data[i];
        for (u64 i = 0; i < node->value.length; i++)
            data[pos++] = node->value.data[i];
    }
    data[pos] = 0;
    return string_view(data, pos);
}

String string_append(Arena *arena, String s, const u8 *data, u64 length)
{
    if ((!data && length) || s.length >= SIZE_MAX || length >= SIZE_MAX - s.length)
        return string_init();
    u64 total = s.length + length;
    u8 *copy = arena_push(arena, total + 1);
    if (!copy)
        return string_init();
    for (u64 i = 0; i < s.length; i++)
        copy[i] = s.data[i];
    for (u64 i = 0; i < length; i++)
        copy[s.length + i] = data[i];
    copy[total] = 0;
    return (String){copy, total};
}

u64 string_length(String s)
{
    return s.length;
}

bool string_match(String a, String b)
{
    if (a.length != b.length)
        return false;
    for (u64 i = 0; i < a.length; i++)
        if (a.data[i] != b.data[i])
            return false;
    return true;
}

String string_trim(String s)
{
    while (s.length && byte_is_space(*s.data))
    {
        s.data++;
        s.length--;
    }
    while (s.length && byte_is_space(s.data[s.length - 1]))
        s.length--;
    return s;
}
