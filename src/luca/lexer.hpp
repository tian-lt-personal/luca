#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

#include "luca/diag.hpp"

namespace luca {

enum class token_kind {
  identifier,
  integer_literal,
  kw_inductive,
  kw_function,
  kw_theorem,
  kw_test,
  kw_decreases,
  kw_let,
  kw_in,
  kw_match,
  kw_as,
  kw_return,
  kw_type,
  kw_prop,
  left_paren,
  right_paren,
  left_brace,
  right_brace,
  colon,
  comma,
  semicolon,
  dot,
  equals,
  arrow,
  fat_arrow,
  plus,
  minus,
  star,
  slash,
  percent,
  end,
};

struct token {
  token_kind kind;
  std::size_t begin;
  std::size_t end;

  friend bool operator==(const token&, const token&) = default;
};

class lexer_error : public diagnostic_error {
 public:
  using diagnostic_error::diagnostic_error;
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

  [[nodiscard]] std::string_view source() const noexcept { return source_; }
  [[nodiscard]] token next();

 private:
  friend std::string take_source(lexer&& input) noexcept;

  std::string source_;
  std::size_t offset_ = 0;
};

[[nodiscard]] std::string take_source(lexer&& input) noexcept;

}  // namespace luca
