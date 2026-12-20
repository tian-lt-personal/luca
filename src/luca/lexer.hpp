#pragma once

#include <cstddef>
#include <string>
#include <utility>

namespace luca {

enum class token_kind { identifier, invalid, end };

struct token {
  token_kind kind;
  std::size_t begin;
  std::size_t end;

  friend bool operator==(const token&, const token&) = default;
};

class lexer {
 public:
  explicit lexer(std::string source) noexcept : source_(std::move(source)) {}

  lexer(const lexer&) = default;
  lexer& operator=(const lexer&) = default;

  lexer(lexer&& other) noexcept : source_(std::move(other.source_)), offset_(std::exchange(other.offset_, 0)) {
    other.source_.clear();
  }

  lexer& operator=(lexer&& other) noexcept {
    if (this != &other) {
      source_ = std::move(other.source_);
      offset_ = std::exchange(other.offset_, 0);
      other.source_.clear();
    }
    return *this;
  }

  [[nodiscard]] token next() noexcept;

 private:
  std::string source_;
  std::size_t offset_ = 0;
};

}  // namespace luca
