#ifndef ARENA_H
#define ARENA_H

#include "datatype.h"

typedef struct
{
     u64 capacity;
     u64 position;
} Arena;

Arena *arena_create(u64 capacity);
#endif