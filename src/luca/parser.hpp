#pragma once

#include <cstdint>
#include <memory>
#include <memory_resource>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "diag.hpp"
#include "lexer.hpp"

namespace ast {

struct type;
struct type_int {};
struct type_bool {};
struct type_arrow {
  type* from;
  type* to;
};
struct type_paren {
  type* inner;
};
struct type : std::variant<type_int, type_bool, type_arrow, type_paren> {};

struct term;
struct var {
  std::string_view name;
};
struct abst {
  std::string_view name;
  type param_type;
  term* body;
  src_range param_type_loc{};
};
struct appl {
  term* func;
  term* arg;
};
struct let_expr {
  std::string_view name;
  std::optional<type> annotation;
  term* bound;
  term* body;
};
struct unary {
  token op;
  term* operand;
};
struct paren {
  term* inner;
};
struct li_int {
  std::int32_t value;
};
struct li_bool {
  bool value;
};
struct binop {
  token op;
  term* left;
  term* right;
};
struct ifexpr {
  term* cond;
  term* then;
  term* els;
};
struct term : std::variant<var, abst, appl, let_expr, unary, paren, binop, ifexpr, li_int, li_bool> {
  using variant::variant;
  src_range loc{};
};

// Keep the context alive while using the term, its child pointers, or names.
struct context {
  std::unique_ptr<std::pmr::monotonic_buffer_resource> arena;
};

}  // namespace ast

struct parse_err : std::runtime_error {
  diagnostic diag;
  explicit parse_err(diagnostic d) : std::runtime_error{d.message}, diag{std::move(d)} {}
};

using parse_result = std::pair<ast::term, ast::context>;
parse_result parse(const std::string& source);
