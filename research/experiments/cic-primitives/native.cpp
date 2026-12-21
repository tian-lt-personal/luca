#include <cassert>
#include <string>
#include <string_view>

int main() {
  constexpr std::string_view composed{"\xc3\xa9", 2};
  constexpr std::string_view decomposed{"e\xcc\x81", 3};
  static_assert(composed.size() == 2);
  static_assert(composed != decomposed);

  constexpr std::string_view embedded_nul{"A\0B", 3};
  const std::string exact(embedded_nul);
  const std::string c_string(embedded_nul.data());
  assert(exact.size() == 3);
  assert(c_string.size() == 1);
}
