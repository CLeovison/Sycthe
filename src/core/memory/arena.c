#define _DEFAULT_SOURCE
#include "arena.h"
#include <stddef.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

u32 plat_get_pagesize(void)
{
#ifdef _WIN32
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    return info.dwPageSize;
#else
    long size = sysconf(_SC_PAGESIZE);
    return size > 0 ? (u32)size : 0;
#endif
}

static u64 round_up(u64 size, u64 step)
{
    u64 extra = (step - size % step) % step;
    return size > SIZE_MAX - extra ? 0 : size + extra;
}

static int commit(void *base, u64 size)
{
#ifdef _WIN32
    return VirtualAlloc(base, size, MEM_COMMIT, PAGE_READWRITE) != NULL;
#else
    return mprotect(base, size, PROT_READ | PROT_WRITE) == 0;
#endif
}

Arena *arena_create(u64 commit_size, u64 reserve_size)
{
    u32 page = plat_get_pagesize();
    if (!page || !commit_size || commit_size > reserve_size)
        return NULL;
    commit_size = round_up(commit_size, page);
    reserve_size = round_up(reserve_size, page);
    if (!commit_size || !reserve_size)
        return NULL;

#ifdef _WIN32
    Arena *arena = VirtualAlloc(NULL, reserve_size, MEM_RESERVE, PAGE_NOACCESS);
    if (!arena)
        return NULL;
#else
    Arena *arena = mmap(NULL, reserve_size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (arena == MAP_FAILED)
        return NULL;
#endif
    if (!commit(arena, commit_size))
    {
#ifdef _WIN32
        VirtualFree(arena, 0, MEM_RELEASE);
#else
        munmap(arena, reserve_size);
#endif
        return NULL;
    }
    *arena = (Arena){reserve_size, commit_size, sizeof(Arena), commit_size};
    return arena;
}

// C99 has no max_align_t. Use the padding required by the arena's scalar types.
typedef struct
{
    char prefix;
    union
    {
        long double real;
        u64 integer;
        void *pointer;
        void (*function)(void);
    } aligned;
} ArenaAlignment;

void *arena_push(Arena *arena, u64 size)
{
    u64 start = round_up(arena->pos, offsetof(ArenaAlignment, aligned));
    if (!size || !start || start > arena->reserve_size || size > arena->reserve_size - start)
        return NULL;
    u64 end = start + size;
    if (end > arena->commit_pos)
    {
        u64 next = round_up(end, arena->commit_size);
        if (!next || next > arena->reserve_size)
            next = arena->reserve_size;
        if (!commit((u8 *)arena + arena->commit_pos, next - arena->commit_pos))
            return NULL;
        arena->commit_pos = next;
    }
    arena->pos = end;
    return (u8 *)arena + start;
}

void arena_pop(Arena *arena, u64 position)
{
    if (position >= sizeof(Arena) && position <= arena->pos)
        arena->pos = position;
}

void arena_clear(Arena *arena)
{
    arena_pop(arena, sizeof(Arena));
}

void arena_release(Arena *arena)
{
#ifdef _WIN32
    VirtualFree(arena, 0, MEM_RELEASE);
#else
    munmap(arena, arena->reserve_size);
#endif
}
