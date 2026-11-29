#pragma once

#include <string>

#include "parser.hpp"

std::string gen_cpp23(const ast::term& term, const ast::context& context);
