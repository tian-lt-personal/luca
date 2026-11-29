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
               },
               type);
  }

  void print(const ast::term& term) {
    std::visit(overloaded{
                   [&](const ast::var& var) { output_ += std::format("var index={}\n", var.index); },
                   [&](const ast::abst& abst) {
                     output_ += "abst\n";
                     child("param_type", abst.param_type, false);
                     child("body", *abst.body, true);
                   },
                   [&](const ast::appl& app) {
                     output_ += "appl\n";
                     child("func", *app.func, false);
                     child("arg", *app.arg, true);
                   },
                   [&](const ast::li_int& literal) { output_ += std::format("li_int value={}\n", literal.value); },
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
