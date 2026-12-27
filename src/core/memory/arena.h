#ifndef ARENA_H
#define ARENA_H

#include "../datatype.h"

typedef struct
{
     u64 reserve_size; /* Total mapping, including the header. */
     u64 commit_size;  /* Page-aligned growth increment. */

     u64 pos;
     u64 commit_pos;
} Arena;

u32 plat_get_pagesize(void);

Arena *arena_create(u64 commit_size, u64 reserve_size);
void *arena_push(Arena *arena, u64 size);
void arena_pop(Arena *arena, u64 position);

void arena_release(Arena *arena);
void arena_clear(Arena *arena);
#endif
