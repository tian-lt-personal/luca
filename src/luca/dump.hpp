#pragma once

#include <cstddef>
#include <string>

namespace luca {
namespace ast {
struct program;
}
namespace ir {
class module;
}

// Deeper trees throw std::length_error.
inline constexpr std::size_t max_dump_nesting = 1024;

[[nodiscard]] std::string dump(const ast::program& program);
[[nodiscard]] std::string dump(const ir::module& program);

}  // namespace luca
