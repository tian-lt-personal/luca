#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>

namespace luca {

struct source_range {
  std::size_t begin;
  std::size_t end;

  friend bool operator==(const source_range&, const source_range&) = default;
};

struct diagnostic {
  source_range loc;
  std::string message;
};

class diagnostic_error : public std::runtime_error {
 public:
  diagnostic_error(source_range loc, std::string_view message);
  diagnostic_error(std::size_t offset, std::string_view message);

  [[nodiscard]] std::size_t offset() const noexcept { return diag.loc.begin; }

  diagnostic diag;
};

[[nodiscard]] std::string render(const diagnostic& diag, std::string_view source, std::string_view filename = {});

}  // namespace luca
