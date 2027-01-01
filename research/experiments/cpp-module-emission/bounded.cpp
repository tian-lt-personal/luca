#include <cstdint>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>

template <class S>
std::optional<S> calculate(const std::string& op, S a, S b) {
  auto min = std::numeric_limits<S>::min();
  auto max = std::numeric_limits<S>::max();
  if (op == "checked_add") {
    if ((b > 0 && a > max - b) || (b < 0 && a < min - b)) return {};
    return static_cast<S>(a + b);
  }
  if (op == "checked_sub") {
    if ((b > 0 && a < min + b) || (b < 0 && a > max + b)) return {};
    return static_cast<S>(a - b);
  }
  if (op == "checked_mul") {
    if ((a > 0 && b > 0 && a > max / b) || (a > 0 && b < 0 && b < min / a) ||
        (a < 0 && b > 0 && a < min / b) || (a < 0 && b < 0 && a < max / b))
      return {};
    return static_cast<S>(a * b);
  }
  if (op == "checked_div" || op == "checked_rem") {
    if (b == 0 || (a == min && b == -1)) return {};
    if (op == "checked_div") return static_cast<S>(a / b);
    return static_cast<S>(a % b);
  }
  using U = std::make_unsigned_t<S>;
  auto ua = static_cast<std::uintmax_t>(static_cast<U>(a));
  auto ub = static_cast<std::uintmax_t>(static_cast<U>(b));
  if (op == "wrap_add") return static_cast<S>(static_cast<U>(ua + ub));
  if (op == "wrap_sub") return static_cast<S>(static_cast<U>(ua - ub));
  if (op == "wrap_mul") return static_cast<S>(static_cast<U>(ua * ub));
  throw std::invalid_argument{"unknown operation"};
}

template <class S>
void run(const std::string& op, std::int64_t a, std::int64_t b) {
  if (a < std::numeric_limits<S>::min() || a > std::numeric_limits<S>::max() ||
      b < std::numeric_limits<S>::min() || b > std::numeric_limits<S>::max())
    throw std::invalid_argument{"operand out of range"};
  auto result = calculate(op, static_cast<S>(a), static_cast<S>(b));
  if (result) std::cout << static_cast<std::int64_t>(*result) << '\n';
  else std::cout << "none\n";
}

int main() {
  int width;
  std::string op;
  std::int64_t a, b;
  while (std::cin >> width >> op >> a >> b) {
    if (width == 8) run<std::int8_t>(op, a, b);
    else if (width == 32) run<std::int32_t>(op, a, b);
    else if (width == 64) run<std::int64_t>(op, a, b);
    else throw std::invalid_argument{"unsupported width"};
  }
  if (!std::cin.eof()) return 1;
}
