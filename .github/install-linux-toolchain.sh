#!/usr/bin/env bash
set -euo pipefail

sudo apt-get update
sudo apt-get install -y ca-certificates curl gnupg lsb-release software-properties-common
sudo add-apt-repository --yes --no-update ppa:ubuntu-toolchain-r/test
sudo apt-get update
gcc_version=$(apt-cache search --names-only '^g\+\+-[0-9]+$' |
  sed -nE 's/^g\+\+-([0-9]+) .*/\1/p' | sort -n | tail -n 1)
if [[ ! $gcc_version =~ ^[0-9]+$ ]]; then
  echo 'No GCC package found' >&2
  exit 1
fi
sudo apt-get install -y "gcc-$gcc_version" "g++-$gcc_version" "libstdc++-$gcc_version-dev"

case "$LUCA_COMPILER" in
  GCC)
    cc=$(command -v "gcc-$gcc_version")
    cxx=$(command -v "g++-$gcc_version")
    ;;
  Clang)
    installer="$RUNNER_TEMP/llvm.sh"
    curl --fail --silent --show-error --location --retry 3 https://apt.llvm.org/llvm.sh -o "$installer"
    llvm_version=$(sed -nE 's/^CURRENT_LLVM_STABLE=([0-9]+)$/\1/p' "$installer")
    if [[ ! $llvm_version =~ ^[0-9]+$ ]]; then
      echo 'Cannot determine the latest stable LLVM version' >&2
      exit 1
    fi
    sudo bash "$installer" "$llvm_version"
    cc=$(command -v "clang-$llvm_version")
    cxx=$(command -v "clang++-$llvm_version")
    ;;
  *)
    echo "Unsupported compiler: $LUCA_COMPILER" >&2
    exit 1
    ;;
esac

"$cc" --version
"$cxx" --version
cat > "$RUNNER_TEMP/luca-toolchain.cpp" <<EOF
#include <flat_map>
#include <flat_set>
#include <format>
#if !defined(_GLIBCXX_RELEASE) || _GLIBCXX_RELEASE != $gcc_version
#error "Compiler is not using the latest installed libstdc++"
#endif
int main() {
  std::flat_map<int, int> values;
  std::flat_set<int> keys;
  values[1] = 2;
  keys.insert(values.at(1));
  return keys.contains(2) && std::format("{}", values.at(1)) == "2" ? 0 : 1;
}
EOF
"$cxx" -std=c++23 "$RUNNER_TEMP/luca-toolchain.cpp" -o "$RUNNER_TEMP/luca-toolchain"
"$RUNNER_TEMP/luca-toolchain"
printf 'CC=%s\nCXX=%s\n' "$cc" "$cxx" >> "$GITHUB_ENV"
