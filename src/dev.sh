#!/usr/bin/env bash
set -euo pipefail

usage() {
  printf 'Usage: %s {build|test|format}\n' "${0##*/}"
}

if [[ $# -ne 1 ]]; then
  usage >&2
  exit 2
fi

case "$1" in
  build|test|format) ;;
  -h|--help)
    usage
    exit 0
    ;;
  *)
    usage >&2
    exit 2
    ;;
esac

cd -- "$(dirname -- "${BASH_SOURCE[0]}")"

case "$1" in
  format)
    find . -type d \( -name b_ -o -name build -o -name Testing -o -name vcpkg_installed -o -name .git \) -prune -o \
      -type f \( -name '*.c' -o -name '*.cc' -o -name '*.cpp' -o -name '*.cxx' \
        -o -name '*.h' -o -name '*.hh' -o -name '*.hpp' -o -name '*.hxx' \
        -o -name '*.ipp' -o -name '*.tpp' -o -name '*.inl' -o -name '*.ixx' -o -name '*.cppm' \) \
      -exec ../tools/linux/x86_64/clang-format -i --style=file -- {} +
    ;;
  build|test)
    cmake --preset dev
    cmake --build --preset dev --parallel
    if [[ $1 == test ]]; then
      ctest --preset dev --no-tests=error
    fi
    ;;
esac
