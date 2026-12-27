#include "arena.h"
#include <stdlib.h>

/*
To breakdown the implementation of arena, let's start on how to create an arena implementation

So arena create function would allocate get the allocated size for the arena
*/



Arena *arena_create(u64 commit_size, u64 reserve_size)
{
    Arena *arena = plat_get_pagesize();



    commit_size = ;
    reserve_size = ;
    
    arena->reserve_size = reserve_size;
    arena->commit_size = commit_size;

}
