#include "../src/core/string/strings.h"
#include "../src/core/utf8/utf8.h"
#include <assert.h>
#include <stddef.h>

int main(void)
{
    u64 page = plat_get_pagesize();
    Arena *arena = arena_create(page, 3 * page);
    assert(arena);
    u8 bytes[] = {'a', 0, 'b'};
    String s = string_create(arena, bytes, sizeof(bytes));
    bytes[0] = 'z';
    assert(string_match(s, STRING_LITERAL("a\0b")));
    assert(!string_match(s, STRING_LITERAL("a\0c")));
    String joined = string_append(arena, s, (const u8 *)" c ", 3);
    assert(string_match(string_trim(joined), STRING_LITERAL("a\0b c")));
    String slice = string_slice(joined, 2, 100);
    assert(slice.data == joined.data + 2 && string_match(slice, STRING_LITERAL("b c ")));
    assert(!string_skip(slice, UINT64_MAX).length);
    assert(string_ends_with(slice, STRING_LITERAL("c ")));
    StringList parts = {0};
    assert(string_list_push(arena, &parts, s));
    assert(string_list_push(arena, &parts, string_init()));
    assert(string_list_push(arena, &parts, slice));
    assert(string_match(string_join(arena, &parts, STRING_LITERAL(":")), STRING_LITERAL("a\0b::b c ")));
    String mixed = STRING_LITERAL("a\0\xc3\xa9\xe4\xb8\x96\xf0\x9f\x8c\x8d");
    u64 count;
    assert(utf8_count(mixed.data, mixed.length, &count) && count == 5);
    u8 buffer[4];
    assert(utf8_encode(buffer, 0x1f30d) == 4);
    assert(string_match(string_view(buffer, 4), string_skip(mixed, 7)));
    assert(utf8_decode(buffer, 4).cp == 0x1f30d);
    assert(!utf8_decode(buffer, 3).bytes);
    assert(!utf8_encode(buffer, 0xd800) && !utf8_encode(buffer, 0x110000));
    assert(!utf8_decode((const u8 *)"\xed\xa0\x80", 3).bytes);
    assert(!utf8_decode((const u8 *)"\xf4\x90\x80\x80", 4).bytes);
    assert(!utf8_decode((const u8 *)"\xe0\x80\x80", 3).bytes);
    assert(!utf8_decode((const u8 *)"\xc3\x41", 2).bytes);
    u64 mark = arena->pos;
    u8 *block = arena_push(arena, page);
    struct AlignmentProbe { char prefix; long double value; };
    assert(block && (uintptr_t)block % offsetof(struct AlignmentProbe, value) == 0);
    block[page - 1] = 1;
    assert(!arena_push(arena, UINT64_MAX));
    arena_pop(arena, mark);
    assert(arena_push(arena, page) == block);
    arena_clear(arena);
    assert(arena_push(arena, 1) == s.data);
    arena_release(arena);
}
