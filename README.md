# Sycthe

Sycthe is a statically typed experimental language with a small native compiler. It parses
`.syth` source, generates C in memory and pipes it to GCC. The executable
does not need Sycthe or GCC to run.

## Build and run

Both the compiler and its generated C target C99. From the repository root
in PowerShell, with MinGW GCC and Make on `PATH`:

```powershell
mingw32-make -C src
.\src\sycthe.exe --check .\example\main.syth
.\src\sycthe.exe .\example\main.syth
.\program.exe 19 23
# 42
```

Compilation writes `program.exe` in the current directory, replacing an
existing build. Run it only after a successful compile. On Linux use
`make -C src`, `./src/sycthe example/main.syth` and `./program 19 23`.

`sycthe --check source.syth` loads the entry file and its dependencies and
runs the lexer, parser, type and control-flow checks. It does not run GCC,
link, execute code, or replace any previous executable. It checks a program,
so the entry file still needs `proc main`. Success returns 0; failure returns
1. Source errors report `file:line:column` using one-based Unicode code-point
columns, with a source excerpt for short lines. For example:

```text
test.syth:1:22: error: expected int, got bool
  proc main() { return false; }
                       ^
```

The frontend stops at the first error. Backend errors and runtime failures
such as division by a dynamic zero are outside the scope of `--check`.

The root file needs a `proc main` with zero or more `int` parameters and an
optional `int` result annotation. The executable reads signed 32-bit integer
arguments, prints the returned integer and reports invalid arguments,
overflow, division by zero, invalid string indices or invalid union extractions as errors.

Try [keywords.syth](example/keywords.syth) with its sibling
[mathops.syth](example/mathops.syth) to exercise the core language keywords:

```powershell
.\src\sycthe.exe .\example\keywords.syth
.\program.exe 2
# 51
.\program.exe -1
# -1
```

The compiler uses one OS-backed arena (64 MiB reserved, committed in 64 KiB
increments). Tokens borrow byte slices from the source until compilation
ends. The [core string library](src/core/string/strings.h) follows the
[RAD Debugger string design](https://github.com/EpicGames/raddebugger/blob/master/src/base/base_strings.c):
views and slices borrow bytes, while copies, formatting and list joins use
arena storage. Lists borrow their inputs until joined. Byte operations do
not use `string.h`.
Standard I/O and process management still use the C runtime.

## Testing

Run `.\tests\all.ps1` from the repository root on Windows for a clean
optimized C99 build with warnings treated as errors, core, lexer and AST tests,
frontend checks and native execution tests. Tests build programs in a
temporary directory, leaving the repository's `program.exe` untouched.
Run `.\tests\native.ps1` for just the frontend and executable tests after
building. To test the core and lexer individually:

```powershell
gcc -std=c99 tests\core.c src\core\memory\arena.c src\core\string\strings.c src\core\utf8\utf8.c -o "$env:TEMP\sycthe-core.exe"
& "$env:TEMP\sycthe-core.exe"
gcc -std=c99 tests\lexer.c src\frontend\lexer.c src\core\memory\arena.c src\core\string\strings.c src\core\utf8\utf8.c -o "$env:TEMP\sycthe-lexer.exe"
& "$env:TEMP\sycthe-lexer.exe"
```

## Language design

The source-file extension is `.syth`. The syntax and feature set are still
evolving; the lists below summarize the current design notes and token
definitions rather than a stable language specification.

### Implemented keywords

- **Procedures:** `proc add(x int, y int) int { return x + y; }`. Arguments
  are passed by value. Outside `main`, omitting the result type means no
  result (`return;`). Calls can refer to later procedure declarations.
- **Bindings:** `x := 0;` declares a mutable local. `const N = 2 + 3;`
  defines a compile-time value locally or at module level. Name lookup is
  block-scoped. Use `//` for line comments or `/* ... */` for nested block
  comments spanning multiple lines.
- **Branches:** `if x < 0 { ... } else if x == 0 { ... } else { ... }`
  requires boolean conditions. `switch x { case 1, 2: ... default: ... }`
  matches constant labels without implicit fallthrough.
- **Loops:** `for x < N { ... }`, `for { ... }` and `for i in range N { ... }`.
  The last form evaluates the bound once and counts from zero up to but not
  including `N`. `for range N` omits the index. `break;` leaves the nearest
  loop or switch; `continue;` advances the nearest loop.
- **Records and enums:** `struct Point { x int, y int }` uses named
  initialization `p := Point{x: 1, y: 2};` and field access `p.x`.
  `enum Color { Red, Blue }` defines values such as `Color.Red`.
- **Type unions:** `union Result { Value, Error }` holds one declared type
  at a time. Use `r := Result(value);` or return a member directly from a
  procedure returning `Result`. Check `r.is(Value)` before `r.as(Value)`.
  Extraction checks the tag at runtime. Declare member types first.
- **Contracts:** `contract Op { proc apply(n int) int; }` declares a set of
  procedure signatures. `op := Op{apply: twice};` explicitly binds matching
  procedures, then `op.apply(3)` calls the implementation. This is a table
  of functions, not automatic method discovery.
- **Cleanup:** `later x += 1;` or `later { ... }` runs at exit from the
  enclosing block, in reverse registration order, including on `break`,
  `continue` and `return`. Variables are read at exit, after evaluating
  any return value. Runtime failures terminate without unwinding.
- **Experimental behaviors:** `when (x, y) { x += y; }` grants the block
  access to the listed mutable locals, not other surrounding locals.
  Behaviors execute **synchronously in source order**. There are no worker
  threads, asynchronous queues or parallel execution yet. Control flow
  cannot jump out of a `when` or `later` body.
- **Modules:** optional `scope demo;` comes first, then `access mathops;`.
  This loads sibling `mathops.syth`, which must declare `scope mathops;`.
  Use qualified names such as `mathops.twice(n)`. Cycles are rejected.

### Declared types and values

`:=` infers a fixed type, not a dynamic one. Alongside `bool` (`true`, `false`)
and `string`, the numeric types are listed below. The
[semantic analyzer](src/frontend/semantic.c) checks types and control flow
after parsing, before GCC runs. It rejects incompatible
operators, invalid contract signatures and non-void procedures with a path
that falls through without returning.

| Numeric type | Example | Representation |
| --- | --- | --- |
| `int`, `i32` | `42`, `0x2A`, `0b101010` | The same signed 32-bit type |
| `i8`, `i16`, `i64` | `i16(-32000)` | Signed integers of the indicated width |
| `u8`, `u16`, `u32`, `u64` | `u8(255)` | Unsigned integers of the indicated width |
| `float` | `1.5f` | Single-precision binary floating point |
| `double` | `1.5` | Double-precision binary floating point |
| `decimal` | `1.5d` | Signed 32-bit fixed point, scaled by 10,000 |

Arithmetic requires matching types. `%` is integer-only. Decimal values
range from `-214748.3648d` to `214748.3647d`; literals accept at most four
fractional digits. Multiplication and division truncate toward zero at that
scale. Floating-point constants currently accept literals, not computed
expressions. Integer literals accept `0x`/`0X` for hexadecimal and `0b`/`0B`
for binary. Integer literals default to `int` but can take a contextual
integer type, for example `u64(18446744073709551615)`. Floating-point and
fixed-point literals use decimal notation without exponents.

Use `Type(value)` to convert numbers explicitly, for example `int(3.75)`,
`float(x)` or `u16(x)`. Integer conversions and integer arithmetic check
the destination range rather than wrapping. Converting a floating-point
value to an integer truncates toward zero; out-of-range conversions fail.
Binary floating-point conversions can lose precision. Booleans and strings
are not numeric types.

### Arrays, slices and maps

```syth
proc main() {
    a := [3]int{10, 20, 30};
    part := a[1:3];
    part[0] += 2;
    part = append(part, 8);
    totals := map[string]int{"first": a[0]};
    totals["sum"] = totals["first"] + a[1] + part[2];
    delete(totals, "first");
    return totals["sum"] + len(totals) + 1;
}
```

- `[N]T` is a fixed-size value. `N` must be a nonnegative constant `int`.
  Array copies and procedure arguments have independent backing storage.
  An initializer may omit trailing elements, which start zero-initialized.
- `[]T` is a slice. `[]int{}` creates an empty slice. `a[lo:hi]` shares
  storage and excludes `hi`; omitted bounds default to zero and `len(a)`.
  `append(slice, item)` returns the updated slice. It reuses spare capacity
  when available, otherwise it copies into a larger arena allocation.
- `map[K]V` has shared storage. Keys can be numbers, booleans, strings or
  enums. `m[key] = value` inserts or replaces. Reading a missing key fails;
  `delete(m, key)` ignores missing keys. The current implementation searches
  a linked list, so lookup is linear in the number of entries.
- `len` returns an `int` counting elements, entries or string code points.
  Sequence indices and slice bounds are checked `int` values. Collection
  storage has a 64 MiB process-lifetime arena, separate from interpolation.
  Deletion and growth do not reclaim old allocations.

Compile [collections.syth](example/collections.syth) and run `.\program.exe`
without arguments. The expected output is `42`.

### UTF-8 strings and identifiers

Source files must be valid UTF-8, with an optional leading BOM. Raw NUL
bytes are rejected, including inside comments. Identifiers accept ASCII
letters, `_`, non-ASCII code points and, after the first character, digits.
Names and strings compare exact bytes without normalization or case folding.

```syth
proc size(text string) int { return text.length; }
proc main() {
    挨拶 := "Olá, 世界🌍";
    if 挨拶.bytes == 16 { return size(挨拶); }
    return -1;
}
```

`.length` counts Unicode code points (8 above), not grapheme clusters.
`.bytes` counts UTF-8 bytes. String values are immutable and support `==`
and `!=`. Double-quoted literals support `\"`, `\\`, `\n`, `\r`, `\t`
and `\0`. `text[i]` returns the integer Unicode scalar at zero-based
code-point index `i`. Known invalid indices are rejected at compile time;
dynamic indices are checked at runtime. See [utf8.syth](example/utf8.syth).

### Interpolation

`"${expression}"` inserts a string, boolean or numeric value. Escape the
dollar as `\${` for literal text. Decimal formatting always prints four
fractional digits. Nested interpolation is limited to 16 levels. Generated
programs with interpolation use a 64 MiB arena for formatted values and
joined strings. Storage lasts until process exit; exhaustion is a runtime
error, so repeated interpolation in long-running loops is limited.

```powershell
.\src\sycthe.exe .\example\grammar.syth
.\program.exe 0
# 127757 (Unicode scalar for the globe emoji)
```

The [grammar example](example/grammar.syth) combines numeric types, nested
comments, indexing and interpolation.

### Declared operators and punctuation

Expressions support arithmetic operators (`+`, `-`, `*`, `/`, `%`),
assignment (`=`), equality and comparison operators (`==`, `!=`, `<`, `<=`,
`>`, `>=`), logical operators (`&&`, `||`, `!`), and compound assignments
(`+=`, `-=`, `*=`, `/=`, `%=`). Square brackets index strings, arrays,
slices and maps.

### Working example

The examples show the intended procedure syntax:

```syth
proc main(x int, y int) {
    return x + y;
}
```

See [main.syth](example/main.syth). [keywords.syth](example/keywords.syth)
is the working type-union example. [mathops.syth](example/mathops.syth) is
its imported module, not an executable. [multiplereturn.syth](example/multiplereturn.syth)
is still a sketch: it lacks declarations of `Value` and `Error`, a real
procedure body in place of `...`, and an entry point.

## Project layout

| Path | Purpose |
| --- | --- |
| `src/frontend/` | Lexer, parser, arena-backed AST and semantic analysis |
| `src/backend/` | Typed AST to C99 emission |
| `src/core/` | Foundational C utilities, including arrays, strings, arenas, and UTF-8 |
| `src/runtime/` | Runtime and memory-management source files |
| `example/` | Working example and syntax sketches |
| `docs/` | Working notes and design resources |

The [driver](src/main.c) runs three stages:

1. The [parser](src/frontend/parser.c) builds an [AST](src/frontend/ast.h)
   for each module, preserving source tokens, declarations, statements and
   nested expressions.
2. The [semantic pass](src/frontend/semantic.c) resolves names, annotates
   nodes with types and constants, and checks control flow. `--check` stops here.
3. The [C backend](src/backend/c.c) emits code from the typed tree. The
   driver supplies runtime helpers and the command-line entry point and pipes
   the result to GCC. The compiler and generated arithmetic helpers use
   GCC-compatible checked-overflow builtins.

## Implementation gaps and roadmap

Current limitations to consider before expanding the runtime:

- Diagnostics stop after one error and generated C diagnostics are not
  mapped back to Sycthe locations.
- Locals use `:=` inference only. Explicit local annotations, pointers
  and generics aren't implemented.
- Entry arguments and the printed result are integers. There is no built-in
  general I/O library. Imports resolve sibling files, not packages.
- Interpolation and collections allocate for the life of the program. General heap objects,
  a reclamation policy and automatic resource ownership are undecided.
  See [memory management](docs/MemoryManagement.md).
- Tests cover representative programs and failures, not exhaustive fuzzing,
  long-running memory behavior or a cross-platform build matrix.

The following items are planned or under exploration:

- Signals/reactivity, with a focus on frontend application development.
- Behavior-oriented concurrency and a defined concurrency model.
- Exploring a register-based virtual machine.

## Documentation

- [Library notes](docs/Libraries.md)
- [Memory-management references](docs/MemoryManagement.md)
- [Development tips](docs/TIPS.md)

These documents are working notes and may be incomplete.
