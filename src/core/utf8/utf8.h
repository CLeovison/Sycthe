#ifndef UTF8_H
#define UTF8_H

#include "../datatype.h"
#include <stdbool.h>

typedef struct
{
    u32 cp;
    u8 bytes;
} UTF8;

// A zero width indicates invalid or incomplete input.
UTF8 utf8_decode(const u8 *data, u64 available);
u8 utf8_encode(u8 out[4], u32 cp);
bool utf8_count(const u8 *data, u64 length, u64 *count);

#endif
