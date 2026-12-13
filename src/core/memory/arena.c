#include "arena.h"
#include <stdlib.h>

/*
To breakdown the implementation of arena, let's start on how to create an arena implementation

So arena create function would allocate get the allocated size for the arena
*/

Arena *arena_create(u64 capacity)
{
    Arena *arena = (Arena *)malloc(capacity);
     
    arena->position = sizeof(Arena);
    arena->capacity = capacity;

    return arena;
}
