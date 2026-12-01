#pragma once

#include <stdexcept>
#include <utility>

#include "ir.hpp"
#include "parser.hpp"
#include "type.hpp"

// Top-level expressions may have any type, including function types.
struct program {
  sema::type_arena types;
  sema::type_id type;
  ir::root root;
};

struct sema_err : std::runtime_error {
  diagnostic diag;
  explicit sema_err(diagnostic d) : std::runtime_error{d.message}, diag{std::move(d)} {}
};

program elaborate(const ast::term& term);
