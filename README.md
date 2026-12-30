# LUCA

LUCA is a proposed domain-specific language for writing software specifications,
programs, and proofs. Its goal is to let people express what software must do
in types and theorems, and let humans or AI agents implement programs and proofs
that satisfy those specifications. LUCA aims to use Rocq for verification and
generate modern C++.

LUCA can currently parse the [prototype language](src/luca.ebnf), generate
Rocq source, and check it with Rocq. C++ generation is not implemented. See the
[language design](research/0004-cic-language-design.md) and [research notes](research/)
for more background.

## Direction

LUCA is intended to be a dependently typed language inspired by the Calculus
of Inductive Constructions (CIC). It should support inductive and indexed
data types, including GADT-like types, as well as propositions, theorems, and
proofs. Types and theorems should express both the shape of data and the
behavior required of programs. Proofs should be checked by Rocq's kernel;
automation may help construct them, but should not replace checking them.

The intended workflow is:

1. A person defines data types, functions to implement, and properties they
   must satisfy.
2. A person or an AI agent supplies implementations and proofs.
3. LUCA generates Rocq definitions and proof obligations for verification.
4. LUCA generates C++ from the same program, erasing proofs where sound.

For example, a specification might require a sorting function to return a
sorted sequence containing exactly the input elements. A proof must connect
those properties to the actual implementation, not merely assert them. The
language design and the translation to Rocq remain work in progress.

## Initial milestones

- Define a small language with inductive types, functions, propositions, and
  proofs.
- Check an end-to-end example in which a program and a nontrivial theorem
  about that same program are accepted by Rocq.
- Define executable semantics for generated C++, including sound proof erasure.
- Define the native C++ boundary and make its assumptions explicit.
- Extend the language and automation based on examples, verification needs,
  and measured runtime performance.

## Build

Install CMake 3.21 or later, a C++23 compiler and standard library, and vcpkg.
Set `VCPKG_ROOT` to the vcpkg installation directory. On Windows, install
Visual Studio with the C++ workload and Windows SDK.

From the repository root, configure, build, and run tests:

| Platform | Command |
| --- | --- |
| Linux | `./src/dev.sh test` |
| Windows (PowerShell) | `powershell -ExecutionPolicy Bypass -File .\src\dev.ps1 test` |

Both scripts accept `build` to build without running tests and `format` to
format C and C++ files. Add `--ship` to `build` or `test` for a Release build.
On Windows, formatting requires `clang-format.exe` on `PATH`.

Install Rocq and its standard library and activate its opam switch before
running `luca compile` or using `:prove` in the REPL.

## Install on Linux

Build as your user, then install the CLI in `/usr/local/bin`:

```sh
./src/dev.sh build --ship
sudo ./src/dev.sh install
sudo ./src/dev.sh uninstall
```

The CLI includes its LUCA and cxxopts dependencies; the system C and C++
runtime libraries remain managed by the operating system.

## Command line

After building, run `src/b_/dev/cli/luca` (`luca.exe` on Windows):

```sh
luca compile example.luca -o example.v
luca < example.luca
luca dump ast example.luca
luca dump ir example.luca
luca repl
```

Compilation checks the generated Rocq source, including proofs and tests, and
writes it only when checking succeeds. Compilation and dumps write to standard
output unless `-o` is given. Use `-` as the input or output path for standard
input or output. Generated files are kept in `.luca-compile` beside the source,
or in the current directory for standard input. Run `luca --help` for the
available commands.

The generated Rocq module name comes from the input filename. Standard input
and the REPL use `Stdin` and `Repl`, respectively.

Without a command, `luca` starts the REPL when standard input is a terminal;
otherwise it compiles standard input. Use `luca repl` to send commands to the
REPL through a pipe.

The REPL accepts declarations ending in `.` over one or more lines. It keeps
declarations it can translate for later input; `:prove` checks the current
program with Rocq, and `:rocq`, `:ast`, and `:ir` show the current program.
Each session uses a temporary compilation directory. Enter
`:help` for the REPL commands, or `:quit` to exit. A session that encounters an
error exits with a nonzero status.
