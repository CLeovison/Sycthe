#ifndef DATATYPE_H
#define DATATYPE_H

#include <stdint.h>

typedef uint8_t u8; //Unsigned Integer that represents 0 - 255
typedef uint16_t u16; //Unsigned Integer that represents 0 - 65,535.
typedef uint32_t u32; //Unsigsned Integer that represents 0 - 4,294,967,295
typedef uint64_t u64; //Unsigned Integer that represents 0 - 18,446,744,073,709,551,615

typedef int8_t i8;
typedef int16_t i16;
typedef int32_t i32;
typedef int64_t i64;

typedef float f32;
typedef double f64;


#define KiB(n) ((u64)(n) << 10)
#define MiB(n) ((u64)(n) << 20)
#define GiB(n) ((u64)(n) << 30)

/*
References for defining the size of the Arena

https://en.wikipedia.org/wiki/Binary_prefix
https://en.wikipedia.org/wiki/Bitwise_operations_in_C
https://www.geeksforgeeks.org/cpp/left-shift-right-shift-operators-c-cpp/

Quick Summarization for this Implementation: 

Why this is written this way:
A binary prefix means multiplying by powers of 2 instead of powers of 10 
(e.g., 1 KiB is 2^10 = 1024 bytes, not 1000). Using KiB, MiB, and GiB 
avoids confusing decimal storage sizes with actual binary memory sizes 
when setting up the Arena.

- `<< 10`, `<< 20`, `<< 30` is just a clean way to multiply by 2^10, 2^20, and 2^30.
- `(u64)` stops 32-bit integers from overflowing if we allocate 2 GiB or more.
- The extra parentheses stop C from messing up the order of operations if we 
  pass math expressions like MiB(2 + 2).
*/
#define KiB(n) ((u64)(n) << 10)
#define MiB(n) ((u64)(n) << 20)
#define GiB(n) ((u64)(n) << 30)

#endif
