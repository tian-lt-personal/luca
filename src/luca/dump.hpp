#pragma once

#include <string>

#include "ir.hpp"
#include "parser.hpp"

std::string dump(const ast::term& term);
std::string dump(const ir::root& root, const sema::type_arena& types);
