#ifndef ARENA_H
#define ARENA_H

#include "datatype.h"

typedef struct{
     size_t capacity;
     size_t position;
}Arena;

Arena arena_create(u64 size);
void arena_release(Arena *arena);

void *arena_push(Arena *arena, u64 size);
void arena_pop(Arena *arena);

void arena_clear(Arena *arena);
#endif 