<h1 align="center">Ember Studio</h1>

<p align="center">
  <b>A Windows IDE that edits, compiles and runs code in 30+ languages,<br>
  with its own programming language, Ember, built in.</b>
</p>

<p align="center">
  <a href="https://github.com/UmbraDevz/Ember-Studio/releases/latest"><img src="https://img.shields.io/github/v/release/UmbraDevz/Ember-Studio?label=download&color=ff7d32" alt="Download"></a>
  <img src="https://img.shields.io/badge/platform-Windows%2010%20%7C%2011-0078d4" alt="Windows 10 | 11">
  <img src="https://img.shields.io/badge/written%20in-C%2B%2B20-00599c" alt="C++20">
  <a href="LICENSE"><img src="https://img.shields.io/github/license/UmbraDevz/Ember-Studio?color=2ea043" alt="MIT license"></a>
</p>

---

Ember Studio is written from scratch in C++ with the Win32 API: no Electron and
no frameworks, just one small `.exe`. Open a file, press **F5**, and it's
compiled and running in seconds, whether it's C, C++, Rust, Python, Java or
something else.

## ✨ Features

- **Compiles almost anything.** Ready-made setups for C, C++, Rust, Go, Java,
  Kotlin, C#, VB.NET, Python, JavaScript, TypeScript, Pascal, Fortran, Zig, D,
  Nim, Haskell, assembly, Inno Setup, NSIS, Batch, PowerShell, Lua, Ruby, PHP,
  Perl and more. It also builds whole projects: CMake, Make, Cargo, Go
  modules, .NET, Node.js, Maven and Gradle.
- **Add any language yourself.** Every command lives in one editable
  settings file, so any compiler or interpreter can be plugged in.
- **One-key workflow.** **F5** compiles and runs, **F7** compiles, and
  **Ctrl+F2** stops a build along with everything it started. Programs run in
  their own console window, so they can read your input.
- **Clear errors.** Compiler output streams in live and colour-coded.
  Double-click an error to jump straight to that line, even in another file.
- **A modern editor.** Dark and light themes, tabs, a file explorer, syntax
  highlighting, line numbers, find (Ctrl+F), go to line (Ctrl+G), toggle
  comment (Ctrl+/), and zoom.
- **Knows your PC.** It detects which compilers are installed and links to
  the ones that are missing.
- **Its own language.** Ember is a small statically typed language. Its
  compiler is built into the app and produces native x86-64 `.exe` files.

## 🚀 Getting started

1. Download **EmberStudio.exe** from the
   [latest release](https://github.com/UmbraDevz/Ember-Studio/releases/latest).
2. Install a compiler for the languages you want to use. For **C, C++ and
   Ember**, install [MinGW-w64 GCC](https://winlibs.com): unzip it, for example
   to `C:\mingw64`, and add `C:\mingw64\bin` to your PATH.
3. Start **EmberStudio.exe**, open a file with **Ctrl+O** (try
   [`examples/test.cpp`](examples/test.cpp)), and press **F5**.

**Tools → Compilers** shows which languages are ready on your PC and where to
get the rest.

> Windows may show a SmartScreen warning because the program isn't
> code-signed. Click **More info → Run anyway**.

## 🔥 The Ember language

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

Ember has integers, booleans, strings and arrays; functions and recursion;
`if`, `while` and `for` loops; and helpful compile errors ("did you mean
'counter'?"). Programs are checked at runtime for out-of-range array access and
division by zero. The compiler turns Ember straight into x86-64 machine code,
without LLVM or any other backend.

There are example programs in [`examples/`](examples), including a Game of
Life, a Mandelbrot renderer, a Brainfuck interpreter and a calculator. The full
language reference is in [`docs/LANGUAGE.md`](docs/LANGUAGE.md).

## 🛠️ Building from source

You need [MinGW-w64 GCC](https://winlibs.com) 10 or newer on your PATH. Then:

```bat
build.bat
```

This builds `bin\EmberStudio.exe` (the app) and `bin\emberc.exe` (the Ember
compiler for the command line), and runs a quick self-test. Other commands:

| Command              | What it does                                           |
|----------------------|--------------------------------------------------------|
| `build.bat shortcut` | Also puts an Ember Studio shortcut on your desktop     |
| `build.bat examples` | Also compiles every example to an `.exe`               |
| `build.bat test`     | Also runs the test suite (needs Python 3)              |
| `build.bat clean`    | Deletes everything the build produced                  |

## 📁 Project layout

| Folder      | Contents |
|-------------|----------|
| `studio/`   | The Ember Studio IDE: window and UI, editor, themes, language settings (`compilers.ini`), build runner |
| `src/`      | The Ember compiler: lexer, parser, type checker, optimizer, x86-64 code generator, runtime |
| `examples/` | Example programs in Ember, plus a C++ test program |
| `tests/`    | Tests for the compiler: features, compile errors and runtime errors |
| `docs/`     | The Ember language reference |

## 📄 License

[MIT](LICENSE)
