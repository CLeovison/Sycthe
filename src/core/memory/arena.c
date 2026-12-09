#include "arena.h"
#include <stdlib.h>

Arena arena_init(void){

    Arena arena = {
        .start = NULL,
        .capacity = 0,
        .position = 0
    };
 
    if(arena.start == 0 || arena.capacity == 0 || arena.position == 0){
        return arena;
    }
    return arena;
}