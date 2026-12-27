#ifndef ARENA_H
#define ARENA_H

#include "datatype.h"

typedef struct
{
     /*The reserve size represents the */
     u64 reserve_size;
     /*
     Commit size represents the fixed value or the size of the memory that you really or someone wants to allocate/use. 
     So let's say for example 1gb then when you create an arena then the whole memory size that you can use is 1gb.
     */
     u64 commit_size; 

     u64 pos;
     u64 commit_pos;
} Arena;

u32 plat_get_pagesize(void);

Arena *arena_create(u64 commit_size, u64 reserve_size);
void *arena_push(Arena *arena, u64 size);
void arena_pop();

void arena_release(Arena *arena);
void arena_clear(Arena *arena);
#endif