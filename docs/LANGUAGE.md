# The Ember language and compiler

This is the reference for **Ember**, the small programming language built into Ember Studio, and for `emberc`, its compiler. For the IDE itself, see the [README](../README.md).

```rust
fn fib(n: int) -> int {
    if n < 2 { return n; }
    return fib(n - 1) + fib(n - 2);
}

fn main() {
    for i in 0..10 {
        print(fib(i));
        print(" ");
    }
    println();
}
```

## The language

### Types

| Type   | Description                                                      |
|--------|------------------------------------------------------------------|
| `int`  | 64-bit signed integer. Arithmetic wraps on overflow.             |
| `bool` | `true` or `false`                                                |
| `str`  | Immutable byte string, e.g. `"héllo\n"`                          |
| `[T]`  | Array of `T` (any type, including nested arrays: `[[int]]`)      |

Literals: `42`, `1_000_000`, `0xff`, `0b1010`, `0o17`, character literals
`'a'` (an `int`), and strings with the escapes `\n \t \r \0 \\ \" \' \xHH`.

### Variables

```rust
let x = 5;            // immutable, type inferred
let y: int = 10;      // immutable, annotated
var count = 0;        // mutable
var names: [str];     // mutable, default-initialized (0, false, "", [])
count += 1;           // also -= *= /= %= &= |= ^= <<= >>=
```

Variables are block-scoped. An inner block may shadow an outer variable, but
redeclaring a name in the same scope is an error. Function parameters are
immutable. Globals are declared at the top level with `let`/`var` and are
initialized in order before `main` runs. A global initializer can call
functions.

### Functions

```rust
fn area(w: int, h: int) -> int { return w * h; }
fn greet(name: str) { println("hi " + name); }   // no return type = returns nothing
```

Functions may be called before they are defined, may recurse (including
mutual recursion), and take any number of parameters. The compiler checks that
a function with a return type returns a value on every path. A program must
define `fn main()` or `fn main() -> int`; the value `main` returns becomes the
process exit status.

### Control flow

```rust
if a < b { ... } else if a == b { ... } else { ... }
while cond { ... }
for i in 0..n { ... }      // 0 up to n-1; the end is evaluated once
for i in 1..=n { ... }     // inclusive range
for x in array { ... }     // each element
for c in "text" { ... }    // each byte, as an int
break; continue;
```

Conditions must have type `bool`; there are no truthy integers. Braces are
required around bodies, and parentheses around conditions are not needed.

### Operators

From lowest to highest precedence:

| Operators                     | Operands             | Result |
|-------------------------------|----------------------|--------|
| `\|\|`                         | bool (short-circuit) | bool   |
| `&&`                          | bool (short-circuit) | bool   |
| `== != < <= > >=`             | see below            | bool   |
| `\|`                           | int                  | int    |
| `^`                           | int                  | int    |
| `&`                           | int                  | int    |
| `<< >>`                       | int                  | int    |
| `+ -`                         | int (`+` also str)   | same   |
| `* / %`                       | int                  | int    |
| unary `- ! ~`                 | int / bool / int     | same   |
| `f(x)`, `a[i]`                |                      |        |

`==` and `!=` work on `int`, `bool` and `str` (by content). The ordering
operators work on `int`. Comparisons do not chain, so `a < b < c` is an error.
Division truncates toward zero, and `%` takes the sign of the dividend, as in
C. `>>` is an arithmetic shift, and shift counts are taken modulo 64.
`-9223372036854775808 / -1` wraps around to `-9223372036854775808`.

### Arrays

```rust
let xs = [3, 1, 2];            // [int]
let zeros = [0; n];            // n zeros; n may be computed at runtime
let grid = [[0; w]; h];        // h distinct rows of w zeros
let empty: [int] = [];         // empty literals need a type
xs[0] = 10;
println(len(xs));
```

Arrays are reference values: assigning or passing an array shares it rather
than copying it. A `let` binding fixes which array the name refers to, but the
elements can still be changed. In `[v; n]`, `v` is evaluated once for each
element, so `[[0; w]; h]` really creates `h` separate rows.

### Strings

```rust
let s = "hello";
let t = s + ", " + to_string(42);   // concatenation creates a new string
println(len(s));       // 5 (bytes)
println(s[0]);         // 104 (a byte, as an int)
println(s == "hello"); // true
let c = chr(65);       // "A"
```

### Built-in functions

| Function                | Description                                         |
|-------------------------|-----------------------------------------------------|
| `print(x)`              | Print an int, bool, str or array (e.g. `[1, 2]`)    |
| `println(x)` / `println()` | `print`, followed by a newline                   |
| `print_char(c)`         | Print one byte                                      |
| `len(x)`                | Length of an array or string                        |
| `to_string(x)`          | Convert an `int` or `bool` to `str`                 |
| `chr(c)`                | One-byte string from a value in `0..=255`           |
| `read_int()`            | Read an integer from stdin (0 at end of input)      |
| `assert(cond)` / `assert(cond, msg)` | Abort with a message if `cond` is false |
| `exit(code)`            | Flush output and terminate with `code`              |

### Runtime safety

Generated programs check for these errors and stop with a message that
includes the file and line, after flushing any pending output:

```
prog.em:7: runtime error: index 5 out of bounds for length 5
prog.em:12: runtime error: division by zero
prog.em:3: runtime error: negative array length -1
prog.em:9: assertion failed: balance must be positive
ember: runtime error: stack overflow (unbounded recursion?)
```

Runtime errors exit with status 1.

## Using emberc from the command line

```
emberc [options] <file.em>

  -o <file>          Write output to <file>
  -S                 Emit assembly (.s) instead of an executable
  -r, --run          Compile and immediately run the program
  --check            Only check the program for errors; produce no output
  -O0                Disable optimizations
  -O, -O1            Enable optimizations (default)
  -w                 Suppress warnings
  -Werror            Treat warnings as errors
  --color=<when>     Colorize diagnostics: auto, always, never
  --target=<os>      Generate code for 'windows' or 'linux' (default: the host)
  --cc <path>        Compiler used to assemble and link (default: $CC, then gcc
                     on Windows or cc on Linux)
```

Without `-o`, `emberc prog.em` writes `prog.exe` on Windows or `prog` on Linux,
in the current directory. Use `-` as the file name to read the source from
stdin. The exit status of `emberc` is 0 on success, 1 for compile errors, and
2 for usage errors. With `--run`, it is the exit status of the program.

Diagnostics show the source line and a caret, report every error found
instead of stopping at the first one, and suggest names when you misspell one:

```
calc.em:5:13: error: cannot find variable 'countr' in this scope; did you mean 'counter'?
    5 |     println(countr);
      |             ^
calc.em:12:1: error: function 'sign' must return a value of type 'int' on every path
   12 | }
      | ^
```

## Using emberc.exe as an app

* **Double-click `bin\emberc.exe`.** A console window opens with an `ember>`
  prompt. Type the path of an `.em` file, or drag the file onto the window,
  and press Enter. The file is compiled to an `.exe` next to it and run.
  Press Enter on an empty line to quit.
* **Drag an `.em` file onto `emberc.exe`** in Explorer. It is compiled to an
  `.exe` next to the source file and run, and the window waits for Enter
  before closing.

### Using it from the command line

```bat
bin\emberc.exe examples\life.em            &rem writes life.exe
bin\emberc.exe examples\life.em -o C:\games\life.exe
bin\emberc.exe --run examples\mandelbrot.em
```

The `.exe` files it produces are ordinary console programs that run on any
64-bit Windows 10 or 11 machine, with no extra DLLs.

## How the compiler works

```
source → Lexer → tokens → Parser → AST → Sema → typed AST → Optimizer → CodeGen → .s → gcc/cc → executable
```

| File               | Role |
|--------------------|------|
| `src/source.*`     | Source files and GCC-style diagnostics (caret, color, error count) |
| `src/lexer.*`      | Tokenizer: nested block comments, numeric bases, escapes, character literals |
| `src/parser.*`     | Recursive descent with precedence climbing. Recovers at statement boundaries to report several errors; caps nesting depth at 1000 levels |
| `src/ast.*`        | AST nodes, interned types, symbols |
| `src/sema.*`       | Name resolution, type checking, mutability, return-path and loop analysis, unused/unreachable warnings, stack-slot assignment |
| `src/optimize.*`   | Constant folding (with wrapping semantics), algebraic simplification, branch and dead-code elimination |
| `src/codegen.*`    | x86-64 code generation for both targets, plus a peephole pass |
| `src/runtime.*`    | The runtime library, in assembly: a shared part plus Linux (glibc) and Windows (MinGW CRT) parts |
| `src/platform.*`   | OS services for the driver: running processes, temp files, console detection (POSIX and Win32) |
| `src/main.cpp`     | Command-line driver and the Windows app modes; invokes `gcc`/`cc` to assemble and link |
| `studio/`          | Ember Studio: the Win32 IDE with custom-drawn menus, toolbar, tabs, explorer and status bar (`main.cpp`), themes, dark-mode integration and vector icons drawn with GDI+ (`theme.cpp`), syntax highlighting and line numbers (`editor.cpp`), language profiles (`profiles.cpp`, `compilers.ini`), and background builds with live output (`runner.cpp`) |

Code generation details:

* **Calling conventions:** Ember functions call each other with the System V
  register convention on both targets: the first six arguments go in
  registers, the rest on the stack. Only the runtime talks to the C library,
  and on Windows it translates to the Microsoft x64 convention (`%rcx`,
  `%rdx`, `%r8`, `%r9` plus 32 bytes of shadow space). The generator tracks
  stack depth so that every call is made with a 16-byte aligned stack.
* **Evaluation:** Expressions are evaluated left to right into `%rax`, using
  the machine stack for temporaries. Literals and variables become direct
  instruction operands instead of being loaded first.
* **Branches and loops:** Conditions compile to fused compare-and-branch
  sequences with short-circuit jumps. Loops put their test at the bottom.
* **Strength reduction:** Multiplying by a power of two becomes a shift.
  Dividing by a power of two uses the shift sequence that rounds toward zero.
  `x += 1` updates memory in place.
* **Peephole pass:** Removes jumps to the next instruction, push/pop pairs,
  and reloads of a value that was just stored.
* **Data layout:** Arrays and strings are pointers to their first element,
  with the length stored in the 8 bytes just before it. Bounds checks are a
  single unsigned compare, and failures branch to out-of-line stubs.
* **Runtime:** The runtime is written in assembly and embedded in the
  compiler, so `-S` output is a complete, self-contained program. On Windows
  it uses only C library functions that both msvcrt and UCRT export. Stack
  overflow is caught with a signal handler on an alternate stack (Linux) or a
  vectored exception handler that switches to a reserved stack (Windows).
  Windows programs are linked with an 8 MB stack, the same as Linux's default.

Performance is in the range of unoptimized C: recursive `fib(38)` runs in
about the same time as the same C function compiled with `gcc -O0`.

## Tests

`tests/run_tests.py` compiles and runs every program under `tests/` and
`examples/`. It checks expectations written as comments in the source:

```rust
println(len("abc"));   // expect: 3
x = true;              // error@12: mismatched types
// runtime-error: index 3 out of bounds
// stdin: 10 20       (input lines)    // exit: 42   (expected exit status)
```

Every program that is expected to compile is built at both `-O0` and `-O1`,
and the two builds must behave identically. On Windows, `build.bat test` runs
the suite. On Linux, the same suite can check the Windows target through Wine:
`python3 tests/run_tests.py --target windows --runner wine build/emberc`.
There are four groups:

* `tests/run`: language features
* `tests/errors`: compile errors and warnings, checked by line number
* `tests/runtime`: runtime errors
* `examples`: larger programs, including a sieve, quicksort and merge sort,
  N-queens, a bignum factorial, Game of Life, Mandelbrot, a Brainfuck
  interpreter, and an expression calculator. Their expected outputs were
  checked against independent Python implementations.

## Limitations

* Targets x86-64 Windows (with MinGW-w64) and x86-64 Linux only. Building
  with Visual C++ alone isn't supported, because `emberc` relies on GNU `as`
  and `ld` (from MinGW) to produce `.exe` files.
* There is no garbage collector. Memory for arrays and strings is never
  freed, which is fine for typical programs but not for long-running ones.
* There are no structs, floating-point numbers, closures, generics or
  modules, and no access to command-line arguments.
* A program is a single source file.


## Building on Linux

Requirements: a C++20 compiler (GCC 10+ or Clang 14+), CMake 3.16+, and a C
toolchain (`cc`, which provides `as` and `ld`) to assemble and link the
programs that `emberc` produces. Python 3 is needed only for the test suite.

```sh
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure   # or: python3 tests/run_tests.py build/emberc
```

To build the compiler with AddressSanitizer and UBSan (useful when working on
it), configure with `-DEMBER_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug`.

With MinGW-w64 installed (`x86_64-w64-mingw32-gcc`), the Linux build can also
produce Windows programs: `emberc --target=windows prog.em` writes `prog.exe`.
