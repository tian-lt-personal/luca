// std
#include <algorithm>
#include <flat_map>
#include <string>
// luca
#include "diag.hpp"
#include "mp.hpp"
#include "parser.hpp"

namespace {

const std::flat_map<token, std::string_view> token_texts{
    {tk::kw_lambda{}, "\\"}, {tk::kw_let{}, "let"},   {tk::kw_in{}, "in"},     {tk::kw_if{}, "if"},
    {tk::kw_then{}, "then"}, {tk::kw_else{}, "else"}, {tk::kw_true{}, "true"}, {tk::kw_false{}, "false"},
    {tk::kw_bool{}, "bool"}, {tk::kw_int{}, "int"},   {tk::op_plus{}, "+"},    {tk::op_minus{}, "-"},
    {tk::op_mul{}, "*"},     {tk::op_div{}, "/"},     {tk::op_eq{}, "="},      {tk::op_ne{}, "!="},
    {tk::op_gt{}, ">"},      {tk::op_lt{}, "<"},      {tk::op_arrow{}, "->"},  {tk::op_colon{}, ":"},
    {tk::op_dot{}, "."},     {tk::lparen{}, "("},     {tk::rparen{}, ")"},
};

}  // namespace

std::string type_name(const ast::type& type) {
  return std::visit(
      overloaded{
          [](const ast::type_int&) { return std::string{"int"}; },
          [](const ast::type_bool&) { return std::string{"bool"}; },
          [](const ast::type_arrow& arrow) { return type_name(*arrow.from) + " -> " + type_name(*arrow.to); },
      },
      type);
}

std::string token_text(const token& value) {
  if (const auto* id = std::get_if<tk::id>(&value)) return std::string{id->name};
  if (const auto* number = std::get_if<tk::li_int>(&value)) return std::string{number->value};
  return std::string{token_texts.at(value)};
}

std::string render(const diagnostic& d, std::string_view source, std::string_view filename) {
  // line/column from byte offsets, computed on demand
  size_t line = 1, line_start = 0;
  for (size_t i = 0; i < d.loc.begin && i < source.size(); ++i)
    if (source[i] == '\n') {
      ++line;
      line_start = i + 1;
    }
  size_t col = d.loc.begin - line_start + 1;

  size_t line_end = source.find('\n', line_start);
  if (line_end == std::string_view::npos) line_end = source.size();
  size_t caret_len = std::max<size_t>(1, std::min(d.loc.end, line_end) - d.loc.begin);

  std::string out;
  if (!filename.empty()) out += std::string(filename) + ':';
  out += std::to_string(line) + ':' + std::to_string(col) + ": error: " + d.message + '\n';
  out += "  " + std::string(source.substr(line_start, line_end - line_start)) + '\n';
  out += "  " + std::string(col - 1, ' ') + '^' + std::string(caret_len - 1, '~') + '\n';
  if (!d.hint.empty()) out += "hint: " + d.hint + '\n';
  return out;
}
