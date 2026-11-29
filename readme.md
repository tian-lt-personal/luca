# LUCA

LUCA is a small, statically typed functional language with integers, booleans, functions, `let`, and conditionals.

## Build

Requirements: a C++23 compiler, CMake 3.20+, vcpkg (`VCPKG_ROOT`), and re2c.

```powershell
cd src
cmake --preset vsdbg
cmake --build --preset vsdbg
ctest --test-dir b_/vsdbg -C Debug --output-on-failure
```

Run a source file with `luca file.luca`. Add `-d` to print its AST as JSON.

## Example

```luca
let square = \x : int . x * x in
square 7
```

The command prints `49`. See [the language reference](src/readme.md) and the examples in [`src/sample`](src/sample).

The files in [`src/stdlib`](src/stdlib) are kept as inactive source material. The compiler does not load or install them.
