#include <cstddef>
#include <iostream>
#include <vector>

std::vector<bool> flip(const std::vector<bool>& input) {
  std::vector<bool> output;
  output.reserve(input.size());
  for (bool bit : input) {
#if defined(LUCA_BROKEN_CPP)
    output.push_back(bit);
#else
    output.push_back(!bit);
#endif
  }
  return output;
}

int main() {
  std::size_t cases = 0;
  for (std::size_t n = 0; n <= 12; ++n) {
    for (std::size_t bits = 0; bits < (std::size_t{1} << n); ++bits) {
      std::vector<bool> input;
      for (std::size_t i = 0; i < n; ++i) input.push_back(((bits >> i) & 1) != 0);
      const auto output = flip(input);
      if (output.size() != input.size()) {
        std::cerr << "wrong length: n=" << n << " bits=" << bits << '\n';
        return 1;
      }
      for (std::size_t i = 0; i < n; ++i) {
        if (output[i] == input[i]) {
          std::cerr << "wrong element: n=" << n << " bits=" << bits << " i=" << i << '\n';
          return 1;
        }
      }
      if (flip(output) != input) {
        std::cerr << "wrong round trip: n=" << n << " bits=" << bits << '\n';
        return 1;
      }
      ++cases;
    }
  }
  std::cout << "checked " << cases << " vector inputs\n";
}
