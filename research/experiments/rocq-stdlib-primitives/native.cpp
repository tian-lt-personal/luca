#include <cstdint>

int main() {
  constexpr std::uint64_t word63_modulus = std::uint64_t{1} << 63;
  constexpr std::uint64_t word63_max = word63_modulus - 1;
  constexpr std::uint64_t native_sum = word63_max + 1;
  static_assert(native_sum == word63_modulus);
  static_assert((native_sum & word63_max) == 0);

  constexpr std::int64_t signed63_max = (std::int64_t{1} << 62) - 1;
  constexpr std::int64_t signed63_min = -(std::int64_t{1} << 62);
  static_assert(signed63_max + 1 != signed63_min);
  static_assert(signed63_min / -1 != signed63_min);
}
