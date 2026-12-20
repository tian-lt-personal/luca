# clang-format

`tools/linux/x86_64/clang-format` is the Fedora 45 x86-64 executable from
`clang-tools-extra-23.1.6-1.fc45`. Its SHA-256 is
`e4c8c28afb7c273f231ea226c775a95d8ff0293b68e589ff102188872cbfeb3c`.
The license is in `tools/linux/x86_64/licenses/clang-format.txt`.

Unlike the bundled re2c, this executable is dynamically linked. It requires
the matching `libclang-cpp.so.23.1` and `libLLVM.so.23.1` libraries and their
runtime dependencies on the host.
