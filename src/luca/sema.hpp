#pragma once

#include <string_view>
#include <utility>
#include <vector>

#include "parser.hpp"

bool same_type(const ast::type& left, const ast::type& right) noexcept;

struct sema_err : parse_err {
  explicit sema_err(diagnostic d) : parse_err{std::move(d)} {}
};

class sema {
 public:
  explicit sema(ast::context& ctx) noexcept : ctx_{&ctx} {}

  int resolve_binding_index(src_range loc, std::string_view name) const;
  void push_binding(std::string_view name, ast::type type);
  void pop_binding();
  std::optional<ast::type> type_of(const ast::term& term);

 private:
  ast::context* ctx_;
  std::vector<std::string_view> bindings_;
  std::vector<ast::type> binding_types_;
};
