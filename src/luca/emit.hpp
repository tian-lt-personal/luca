#pragma once

#include <string>
#include <string_view>

#include "luca/diag.hpp"

namespace luca {
namespace ir {
class core_module;
}

class emit_error : public diagnostic_error {
 public:
  using diagnostic_error::diagnostic_error;
};

std::string rocq_module_name(std::string_view name);
// The caller supplies a valid Rocq module identifier.
std::string emit_v(const ir::core_module& mod, std::string_view module_name);
std::string emit_cpp(const ir::core_module& mod);

}  // namespace luca
