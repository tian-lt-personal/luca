#include "codegen.hpp"

#include <stdexcept>

std::string gen_cpp23(const ast::term&, const ast::context&) {
  throw std::logic_error{"C++ code generation is not implemented"};
}
