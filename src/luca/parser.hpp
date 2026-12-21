#pragma once

#include <cstddef>
#include <string>

#include "luca/ast.hpp"
#include "luca/diag.hpp"

namespace luca {

// Maximum number of simultaneously nested expressions.
inline constexpr std::size_t max_expression_nesting = 512;

class parse_error : public diagnostic_error {
 public:
  using diagnostic_error::diagnostic_error;
};

[[nodiscard]] ast::program parse(std::string source);

}  // namespace luca
