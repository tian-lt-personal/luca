# LUCA

LUCA is a statically typed functional DSL intended to generate C++ from expressions with integers, booleans, functions, `let`, and conditionals.

## Build

Requirements: PowerShell (PowerShell 7 on Linux), a C++23 compiler, CMake 3.20+, vcpkg (`VCPKG_ROOT`), and re2c. On Windows, the script uses the Visual Studio 2026 preset; on Linux, it uses GCC and Ninja.

```powershell
cd src
./dev.ps1 build
./dev.ps1 test
./dev.ps1 format
./dev.ps1 install
```

`format` requires clang-format. Build and test default to Debug; install defaults to Release. Pass `-Configuration Release` or `-Configuration Debug` to choose a configuration. Install defaults to `Program Files/luca-cpp` on Windows and `/usr/local/luca-cpp` on Linux; use `-Prefix` to choose another directory. Installation adds the `bin` directory to the user PATH on Windows or to `~/.profile` on Linux.

The CLI accepts a source file with `luca file.luca`, or reads source from standard input when no file is given. Use `luca --ast-dump` to print its parsed AST or `luca --ir-dump` to print its typed IR. C++ code generation is not implemented yet.

## Example

```luca
let square = \x : int . x * x in
square 7
```

See [the language reference](src/readme.md) and the examples in [`src/sample`](src/sample).

The files in [`src/stdlib`](src/stdlib) are kept as inactive source material. The compiler does not load or install them.
