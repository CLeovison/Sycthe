#ifndef ARENA_H
#define ARENA_H

#include "datatype.h"

typedef struct{
     void *data;
     size_t capacity;
     size_t position;
}Arena;



  
#endif 