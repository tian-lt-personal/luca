#!/usr/bin/env bash
set -euo pipefail

usage() {
  printf 'Usage: %s {build|test} [--ship] | format\n' "${0##*/}"
  printf '       %s {install|uninstall} [--prefix DIR]\n' "${0##*/}"
}

if [[ $# -lt 1 ]]; then
  usage >&2
  exit 2
fi

action=$1
shift
preset=dev
prefix=/usr/local
case "$action" in
  build|test)
    if [[ $# -gt 1 || ( $# -eq 1 && ${1:-} != --ship ) ]]; then
      usage >&2
      exit 2
    fi
    if [[ $# -eq 1 ]]; then preset=ship; fi
    ;;
  install|uninstall)
    if [[ $# -eq 2 && $1 == --prefix ]]; then
      prefix=$2
    elif [[ $# -ne 0 ]]; then
      usage >&2
      exit 2
    fi
    if [[ $prefix != /* || ( -n ${DESTDIR:-} && ${DESTDIR} != /* ) ]]; then
      printf 'Install prefix and DESTDIR must be absolute paths.\n' >&2
      exit 2
    fi
    staging_root=${DESTDIR:-}
    destination="${staging_root%/}${prefix%/}"
    executable="$destination/bin/luca"
    receipt="$destination/share/luca/cli.sha256"
    ;;
  format)
    if [[ $# -ne 0 ]]; then
      usage >&2
      exit 2
    fi
    ;;
  -h|--help)
    if [[ $# -eq 0 ]]; then
      usage
      exit 0
    fi
    usage >&2
    exit 2
    ;;
  *)
    usage >&2
    exit 2
    ;;
esac

check_installed_file() {
  if [[ ! -f $receipt ]]; then
    printf 'Refusing to replace or remove %s: no installation record.\n' "$executable" >&2
    return 1
  fi
  local expected actual
  IFS= read -r expected < "$receipt" || true
  if [[ ! $expected =~ ^[0-9a-f]{64}$ || ! -f $executable ]]; then
    printf 'Cannot verify installed file %s.\n' "$executable" >&2
    return 1
  fi
  actual=$(sha256sum < "$executable")
  if [[ ${actual%% *} != "$expected" ]]; then
    printf 'Refusing to replace or remove modified file %s.\n' "$executable" >&2
    return 1
  fi
}

cd -- "$(dirname -- "${BASH_SOURCE[0]}")"

case "$action" in
  format)
    find . -type d \( -name b_ -o -name build -o -name Testing -o -name vcpkg_installed -o -name .git \) -prune -o \
      -type f \( -name '*.c' -o -name '*.cc' -o -name '*.cpp' -o -name '*.cxx' \
        -o -name '*.h' -o -name '*.hh' -o -name '*.hpp' -o -name '*.hxx' \
        -o -name '*.ipp' -o -name '*.tpp' -o -name '*.inl' -o -name '*.ixx' -o -name '*.cppm' \) \
      -exec ../tools/linux/x86_64/clang-format -i --style=file -- {} +
    ;;
  build|test)
    if [[ $action == test ]]; then
      cmake --preset "$preset" -DBUILD_TESTING=ON
    else
      cmake --preset "$preset"
    fi
    cmake --build --preset "$preset" --parallel
    if [[ $action == test ]]; then
      ctest --preset "$preset" --no-tests=error
    fi
    ;;
  install)
    if [[ ! -f b_/ship/cmake_install.cmake ]]; then
      printf 'No release CLI build found; run %s build --ship first.\n' "$0" >&2
      exit 1
    fi
    manifest=b_/ship/install_manifest.txt
    if [[ $EUID -eq 0 && ! -e $manifest && ! -L $manifest ]]; then
      touch -- "$manifest"
      chown --reference=b_/ship "$manifest"
    fi
    if ! cmake --install b_/ship --config Release --prefix "$prefix"; then
      if [[ ! -f b_/ship/cli/luca && ! -f b_/ship/cli/Release/luca ]]; then
        printf 'No release CLI build found; run %s build --ship first.\n' "$0" >&2
      fi
      exit 1
    fi
    if ! grep -Fq -- '/share/luca/cli.sha256' "$manifest"; then
      printf 'CMake install rules are missing; run %s build --ship first.\n' "$0" >&2
      exit 1
    fi
    check_installed_file
    printf 'Installed %s\n' "$executable"
    ;;
  uninstall)
    if [[ -e $executable || -L $executable ]]; then
      check_installed_file
      rm -- "$executable"
      printf 'Removed %s\n' "$executable"
    else
      printf 'No installed CLI at %s\n' "$executable"
    fi
    if [[ -f $receipt ]]; then
      rm -- "$receipt"
      rmdir -- "$(dirname -- "$receipt")" 2>/dev/null || true
    fi
    ;;
esac
