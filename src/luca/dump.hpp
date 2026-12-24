#pragma once

#include <cstddef>
#include <string>

namespace luca {
namespace ast {
struct program;
}
namespace ir {
class core_module;
}

// Deeper trees throw std::length_error.
inline constexpr std::size_t max_dump_nesting = 1024;

std::string dump(const ast::program& program);
std::string dump(const ir::core_module& program);

}  // namespace luca
