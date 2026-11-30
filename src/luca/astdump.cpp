#include "astdump.hpp"

#include <format>
#include <string_view>

#include "mp.hpp"

namespace {

class tree_printer {
 public:
  std::string dump(const ast::term& term) {
    print(term);
    return output_;
  }

 private:
  template <typename Node>
  void child(std::string_view role, const Node& node, bool last) {
    output_ += std::format("{}{}{}: ", prefix_, last ? "`-" : "|-", role);
    const auto old_size = prefix_.size();
    prefix_ += last ? "  " : "| ";
    print(node);
    prefix_.resize(old_size);
  }

  void print(const ast::type& type) {
    std::visit(overloaded{
                   [&](const ast::type_int&) { output_ += "int\n"; },
                   [&](const ast::type_bool&) { output_ += "bool\n"; },
                   [&](const ast::type_arrow& arrow) {
                     output_ += "arrow\n";
                     child("from", *arrow.from, false);
                     child("to", *arrow.to, true);
                   },
                   [&](const ast::type_paren& paren) {
                     output_ += "type_paren\n";
                     child("inner", *paren.inner, true);
                   },
               },
               type);
  }

  void print(const ast::term& term) {
    std::visit(overloaded{
                   [&](const ast::var& var) { output_ += std::format("var name={}\n", var.name); },
                   [&](const ast::abst& abst) {
                     output_ += std::format("abst name={}\n", abst.name);
                     child("param_type", abst.param_type, false);
                     child("body", *abst.body, true);
                   },
                   [&](const ast::appl& app) {
                     output_ += "appl\n";
                     child("func", *app.func, false);
                     child("arg", *app.arg, true);
                   },
                   [&](const ast::let_expr& let) {
                     output_ += std::format("let name={}\n", let.name);
                     if (let.annotation) child("annotation", *let.annotation, false);
                     child("bound", *let.bound, false);
                     child("body", *let.body, true);
                   },
                   [&](const ast::unary& unary) {
                     output_ += std::format("unary op={}\n",
                                            std::holds_alternative<tk::op_minus>(unary.op) ? "-" : "<unknown>");
                     child("operand", *unary.operand, true);
                   },
                   [&](const ast::paren& paren) {
                     output_ += "paren\n";
                     child("inner", *paren.inner, true);
                   },
                   [&](const ast::li_int& literal) {
                     output_ += std::format("li_int value={} spelling={}\n", literal.value, literal.spelling);
                   },
                   [&](const ast::li_bool& literal) { output_ += std::format("li_bool value={}\n", literal.value); },
                   [&](const ast::binop& binop) {
                     const auto op = std::visit(overloaded{
                                                    [](tk::op_plus) { return "+"; },
                                                    [](tk::op_minus) { return "-"; },
                                                    [](tk::op_mul) { return "*"; },
                                                    [](tk::op_div) { return "/"; },
                                                    [](tk::op_eq) { return "="; },
                                                    [](tk::op_ne) { return "!="; },
                                                    [](tk::op_gt) { return ">"; },
                                                    [](tk::op_lt) { return "<"; },
                                                    [](const auto&) { return "<unknown>"; },
                                                },
                                                binop.op);
                     output_ += std::format("binop op={}\n", op);
                     child("left", *binop.left, false);
                     child("right", *binop.right, true);
                   },
                   [&](const ast::ifexpr& ifexpr) {
                     output_ += "ifexpr\n";
                     child("cond", *ifexpr.cond, false);
                     child("then", *ifexpr.then, false);
                     child("else", *ifexpr.els, true);
                   },
               },
               term);
  }

  std::string output_;
  std::string prefix_;
};

}  // namespace

std::string dump(const ast::term& term) { return tree_printer{}.dump(term); }
