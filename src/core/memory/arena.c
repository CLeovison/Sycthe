#include "arena.h"
#include <stdlib.h>

/*
To breakdown the implementation of arena, let's start on how to create an arena implementation

So arena create function would allocate get the allocated size for the arena
*/


/*
(To Explore): This implementation is the fundamental level of arena allocation, now virtual memory comes into handy,
(To Do): Explore Virtual Memory, understand what it works and create an explanation how does it work and how it is useful 
for Arena Implementation.
*/

Arena *arena_create(u64 capacity)
{
    Arena *arena = (Arena *)malloc(capacity);
     
    arena->position = sizeof(Arena);
    arena->capacity = capacity;

    return arena;
}
