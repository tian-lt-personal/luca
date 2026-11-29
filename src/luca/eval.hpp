#pragma once

#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

#include "parser.hpp"

struct closure;
using value = std::variant<int, bool, closure*>;

struct eval_err : std::runtime_error {
  explicit eval_err(std::string message) : std::runtime_error{std::move(message)} {}
};

value evaluate(const ast::term& term);
