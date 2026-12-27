# Memory management

## Current implementation

Sycthe compiles to native executables through GCC. Compilation and runtime
memory management are separate decisions: native code can use regions,
explicit ownership, reference counting or a tracing collector.

- **Compiler:** one 64 MiB OS-backed arena per invocation, including
  `--check`. Source text, tokens' borrowed slices, the syntax tree and type
  records share this lifetime. The driver releases the arena on success or
  failure. This storage is never shared with the compiled program.
- **Executable:** scalar and aggregate values use normal C value semantics.
  String literals have static storage. Strings reference immutable bytes;
  copying a string copies its descriptor. Programs using interpolation have
  a separate 64 MiB process-lifetime buffer. Formatting and joining consume
  space, even when the resulting string goes out of scope. Exhaustion stops
  the program.
- **Collections:** [native runtime helpers](../src/runtime/native.h) allocate
  a separate 64 MiB OS-backed arena on first use. Arrays copy their values;
  slices share array storage, including across procedure returns. Appending
  can grow into a new buffer. Map copies share a mutable header; deleting
  entries unlinks them but does not release their storage. Nothing is reset
  at block or procedure exit. The OS reclaims the arena at process exit.
  No garbage collector runs.

## Proposed next step (not implemented)

Keep value semantics as the default. Measure peak interpolation storage in
loops and in procedures that return strings before choosing a heap policy.
An explicit arena owned by the caller is a reasonable first experiment for
variable-sized results. Reset temporary storage only when no references can
escape: a returned string, a struct or union containing one, or an assignment
to an outer variable can all outlive the producing block. `later` alone
does not prove that such a reset is safe.

For future shared, long-lived graphs, compare reference counting (including
how cycles are handled) against tracing collection using real workloads.
Neither is required merely to keep the language native.

## Topics to understand

Before choosing an allocation strategy, consider:

- **Allocation patterns:** how long allocations need to live and whether they
  are released individually or together.
- **Arena ownership:** which component owns an arena, who may use its
  allocations, and when the arena can be reset or destroyed.
- **Lifetimes:** whether values can outlive the memory they refer to,
  particularly when data is shared across compiler or runtime phases.
- **Failure handling:** how allocation failures are reported and handled.
- **Cleanup:** how resources other than memory are released when arena-backed
  data is discarded.

## Reading list

### Arena allocation and allocation strategies

- [Memory Allocation Strategies: Arena Allocators](https://www.gingerbill.org/article/2019/02/08/memory-allocation-strategies-002/)
  — an introduction to arena allocation as one allocation strategy.
- [How to Actually Use Arenas and Program in C](https://alonsozamorano.me/how-to-actually-use-arenas-and-program-in-c/)
  — practical discussion of using arenas in C.
- [Untangling Lifetimes: The Arena Allocator](https://www.dgtlgrove.com/p/untangling-lifetimes-the-arena-allocator)
  — connects arena allocation with reasoning about lifetimes.

### Lifetimes and implementation examples

- [Memory Lifetimes](https://jasongorman.uk/writing/memory-lifetimes/)
  — background on memory lifetime concepts.
- [ccgargantua/arena-allocator](https://github.com/ccgargantua/arena-allocator)
  — an arena-allocator implementation to inspect.
- [tsoding/arena](https://github.com/tsoding/arena)
  — another arena-allocation implementation example.

## Applying this to Sycthe

Use these resources to inform future decisions about allocation ownership and
the lifetime of data such as tokens, syntax trees, and runtime values. Compare
designs against the project's actual needs before adopting one; examples from
other projects are not automatically suitable for Sycthe.
