#pragma once

#include <string>

#include "luca/diag.hpp"

namespace luca {
namespace ir {
class core_module;
}

class emit_error : public diagnostic_error {
 public:
  using diagnostic_error::diagnostic_error;
};

std::string emit_v(const ir::core_module& mod);
std::string emit_cpp(const ir::core_module& mod);

}  // namespace luca
