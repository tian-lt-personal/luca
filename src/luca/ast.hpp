#pragma once

#include <cstddef>
#include <deque>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "luca/diag.hpp"
#include "luca/lexer.hpp"

namespace luca::ast {

using luca::source_range;

struct identifier {
  source_range loc;
};

// Expression references remain valid while their owning program holds the nodes,
// including after the program moves.
struct expr;

struct binder {
  identifier name;
  expr& type;
  source_range loc;
};

struct name_expr {
  identifier name;
};

struct integer_expr {};

enum class sort { type, prop };
struct sort_expr {
  sort value;
};

struct parenthesized_expr {
  expr& inner;
};

struct application_expr {
  expr& callee;
  std::vector<std::reference_wrapper<expr>> arguments;
};

struct unary_expr {
  token_kind op;
  expr& operand;
};

struct binary_expr {
  token_kind op;
  expr& left;
  expr& right;
};

struct arrow_expr {
  expr& domain;
  expr& codomain;
};

struct dependent_arrow_expr {
  binder parameter;
  expr& codomain;
};

struct function_expr {
  std::vector<binder> parameters;
  expr& body;
};

struct let_expr {
  binder binding;
  expr& value;
  expr& body;
};

struct match_in {
  identifier family;
  std::vector<identifier> indices;
  source_range loc;
};

struct match_branch {
  identifier ctor;
  std::vector<identifier> parameters;
  expr& body;
  source_range loc;
};

struct match_expr {
  expr& scrutinee;
  std::optional<identifier> as_name;
  std::optional<match_in> in;
  std::optional<std::reference_wrapper<expr>> return_type;
  std::vector<match_branch> branches;
};

struct expr {
  source_range loc;
  std::variant<name_expr, integer_expr, sort_expr, parenthesized_expr, application_expr, unary_expr, binary_expr,
               arrow_expr, dependent_arrow_expr, function_expr, let_expr, match_expr>
      value;
};

struct ctor {
  identifier name;
  std::vector<binder> parameters;
  std::optional<std::reference_wrapper<expr>> type;
  source_range loc;
};

struct inductive_dcl {
  identifier name;
  std::vector<binder> parameters;
  expr& type;
  std::vector<ctor> ctors;
  source_range loc;
};

struct function_dcl {
  identifier name;
  std::vector<binder> parameters;
  expr& result_type;
  std::optional<identifier> decreases;
  expr& body;
  source_range loc;
};

struct theorem_dcl {
  identifier name;
  std::vector<binder> parameters;
  expr& proposition;
  std::optional<identifier> decreases;
  expr& body;
  source_range loc;
};

struct test_dcl {
  identifier name;
  expr& body;
  source_range loc;
};

using dcl = std::variant<inductive_dcl, function_dcl, theorem_dcl, test_dcl>;

struct program {
  program(std::vector<dcl> dcls, std::deque<expr> nodes, std::string source)
      : dcls(std::move(dcls)), nodes_(std::move(nodes)), source_(std::move(source)) {}
  program(program&&) = default;
  program& operator=(program&& other) noexcept {
    if (this != &other) {
      dcls = std::move(other.dcls);
      nodes_ = std::move(other.nodes_);
      source_ = std::move(other.source_);
    }
    return *this;
  }
  program(const program&) = delete;
  program& operator=(const program&) = delete;

  std::vector<dcl> dcls;

 private:
  friend std::string_view source_text(const program& program) noexcept;

  std::deque<expr> nodes_;
  std::string source_;
};

[[nodiscard]] inline std::string_view source_text(const program& program) noexcept { return program.source_; }
[[nodiscard]] inline std::string_view source_text(const program& program, source_range loc) {
  const auto source = source_text(program);
  if (loc.begin > loc.end || loc.end > source.size()) throw std::out_of_range("source range is outside the program");
  return source.substr(loc.begin, loc.end - loc.begin);
}

}  // namespace luca::ast
