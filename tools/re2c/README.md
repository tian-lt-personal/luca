# re2c

`tools/linux/x86_64/re2c` is a statically linked Linux x86-64 build of
[re2c](https://github.com/skvadrik/re2c), version 4.6 at upstream commit
[`238d9427327473a528a9298637c1c6db11abd46f`](https://github.com/skvadrik/re2c/commit/238d9427327473a528a9298637c1c6db11abd46f).
It was built with GCC 16.2.1 on Fedora 45 using `-O2 -DNDEBUG` and `-static`.
The executable SHA-256 is
`feef35e2659898c467a5623daf896000e63fe449152fcbe1a7d5f43456d196af`.
The upstream source archive SHA-256 is
`7f789ae62a9af551c611f2cd2b9bbf96c2d9479ad128991f4b0c7ec310e3fcf2`.

`tools/win32/amd64/re2c.exe` is a native Windows x64 build of the official
[re2c 4.6 release](https://github.com/skvadrik/re2c/releases/tag/4.6), built
with MSVC 19.51.36260 in Release mode with the static runtime (`/MT`). Its
SHA-256 is `5bd23dc8ad753b7869fcac6285c8643b8dc15839d219ee4ca24ec6985e6c1dc4`.
The [release source archive](https://github.com/skvadrik/re2c/releases/download/4.6/re2c-4.6.tar.xz)
has SHA-256 `75bf2696445e831d0d44e0d9f2909eeffc18c09757f222b2fb025f7e59fe130b`.
The executable requires no Cygwin or separately installed MSVC runtime DLLs;
its upstream license is in `tools/win32/amd64/licenses/re2c.txt`.

The Linux executable includes glibc 2.44-3.fc45 and GCC runtime libraries from
16.2.1-3.fc45. Their license notices and re2c's license are under
`tools/linux/x86_64/licenses`. The corresponding Fedora source packages are
[glibc](https://kojipkgs.fedoraproject.org/packages/glibc/2.44/3.fc45/src/glibc-2.44-3.fc45.src.rpm)
and [GCC](https://kojipkgs.fedoraproject.org/packages/gcc/16.2.1/3.fc45/src/gcc-16.2.1-3.fc45.src.rpm).

The bundled `stdlib` directory contains upstream's optional Unicode block,
category, and property definitions. Pass it with `-I` when a lexer includes
those definitions; it is not needed to run the executable.

## CMake

Include `cmake/Re2c.cmake` from a project configuration. It sets
`RE2C_EXECUTABLE` to the host executable and provides the imported executable
target `luca::re2c` and the path `LUCA_RE2C_STDLIB_DIR`. For example:

```cmake
include("${CMAKE_SOURCE_DIR}/cmake/Re2c.cmake")

# Configuration-time use:
execute_process(COMMAND "${RE2C_EXECUTABLE}" --version
                COMMAND_ERROR_IS_FATAL ANY)

# Build-time use, including dependency tracking for included .re files:
file(RELATIVE_PATH lexer_input "${CMAKE_CURRENT_BINARY_DIR}"
     "${CMAKE_CURRENT_SOURCE_DIR}/lexer.re")
file(RELATIVE_PATH re2c_include "${CMAKE_CURRENT_BINARY_DIR}"
     "${LUCA_RE2C_STDLIB_DIR}")
add_custom_command(
  OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/lexer.cpp"
  COMMAND "$<TARGET_FILE:luca::re2c>"
          -I "${re2c_include}"
          --depfile lexer.d -o lexer.cpp "${lexer_input}"
  DEPENDS luca::re2c "${CMAKE_CURRENT_SOURCE_DIR}/lexer.re"
  DEPFILE "${CMAKE_CURRENT_BINARY_DIR}/lexer.d"
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
  VERBATIM
)
```

re2c 4.6 does not escape spaces in depfiles. Paths passed to re2c, including
include paths, must not contain spaces when using depfiles. The project's
relative paths avoid spaces in the checkout directory with its presets.

On other hosts, or to use a different executable, configure with
`-DRE2C_EXECUTABLE=/absolute/path/to/re2c`. Host detection also applies when
cross-compiling: re2c must run on the machine performing the build.

## Rebuilding

With the pinned re2c source and a toolchain with static C and C++ runtimes:

```sh
cmake -S re2c -B re2c-build -DCMAKE_BUILD_TYPE=Release \
  '-DCMAKE_CXX_FLAGS_RELEASE=-O2 -DNDEBUG' \
  -DCMAKE_EXE_LINKER_FLAGS=-static -DRE2C_BUILD_TESTS=OFF
cmake --build re2c-build --target re2c
strip --strip-unneeded re2c-build/re2c
```

For Windows x64, extract the official release archive and build with Visual
Studio's C++ workload and CMake:

```powershell
cmake -S re2c-4.6 -B re2c-build -A x64 -DRE2C_BUILD_TESTS=OFF -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
cmake --build re2c-build --config Release --target re2c --parallel
Copy-Item re2c-build/re2c.exe tools/win32/amd64/re2c.exe
```
