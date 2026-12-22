#!/usr/bin/env bash
set -euo pipefail

usage() {
  printf 'Usage: %s {build|test} [--ship] | format\n' "${0##*/}"
}

if [[ $# -lt 1 || $# -gt 2 ]]; then
  usage >&2
  exit 2
fi

case "$1" in
  build|test|format) ;;
  -h|--help)
    if [[ $# -ne 1 ]]; then
      usage >&2
      exit 2
    fi
    usage
    exit 0
    ;;
  *)
    usage >&2
    exit 2
    ;;
esac

preset=dev
if [[ $# -eq 2 ]]; then
  if [[ $2 != --ship || $1 == format ]]; then
    usage >&2
    exit 2
  fi
  preset=ship
fi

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
    if [[ $1 == test ]]; then
      cmake --preset "$preset" -DBUILD_TESTING=ON
    else
      cmake --preset "$preset"
    fi
    cmake --build --preset "$preset" --parallel
    if [[ $1 == test ]]; then
      ctest --preset "$preset" --no-tests=error
    fi
    ;;
esac
