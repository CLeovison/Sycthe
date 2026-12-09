#ifndef ARENA_H
#define ARENA_H

#include "datatype.h"

typedef struct{
     u8 *start;
     size_t capacity;
     size_t position;
}Arena;

Arena arena_init(void);
#endif 