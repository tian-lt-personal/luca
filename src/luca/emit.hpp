#pragma once

#include <string>

#include "luca/diag.hpp"

namespace luca {
namespace ir {
class module;
}

class emit_error : public diagnostic_error {
 public:
  using diagnostic_error::diagnostic_error;
};

std::string emit_v(const ir::module& module);
std::string emit_cpp(const ir::module& module);

}  // namespace luca
