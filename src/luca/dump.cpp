#include "dump.hpp"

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

class ir_printer {
 public:
  ir_printer(const ir::arena& nodes, const sema::type_arena& types) : nodes_{nodes}, types_{types} {}

  std::string dump(ir::term_id root) {
    print(root);
    return output_;
  }

 private:
  std::string type_name(sema::type_id id) const {
    return std::visit(overloaded{
                          [](sema::type_int) { return std::string{"int"}; },
                          [](sema::type_bool) { return std::string{"bool"}; },
                          [&](sema::type_arrow arrow) {
                            return std::format("({} -> {})", type_name(arrow.from), type_name(arrow.to));
                          },
                      },
                      types_.get(id));
  }

  std::string binding_name(ir::binding_id id) const {
    const auto& binding = nodes_.get(id);
    return std::format("{}#{}:{}", binding.name, id.index, type_name(binding.type));
  }

  template <class F>
  void child(std::string_view role, bool last, F&& print_child) {
    output_ += std::format("{}{}{}: ", prefix_, last ? "`-" : "|-", role);
    const auto old_size = prefix_.size();
    prefix_ += last ? "  " : "| ";
    print_child();
    prefix_.resize(old_size);
  }

  void term_child(std::string_view role, ir::term_id id, bool last) {
    child(role, last, [&] { print(id); });
  }

  void print(ir::term_id id) {
    const auto& term = nodes_.get(id);
    const auto type = type_name(term.type);
    std::visit(overloaded{
                   [&](const ir::li_int& x) { output_ += std::format("li_int type={} value={}\n", type, x.value); },
                   [&](const ir::li_bool& x) { output_ += std::format("li_bool type={} value={}\n", type, x.value); },
                   [&](const ir::var& x) {
                     output_ += std::format("var type={} binding={}\n", type, binding_name(x.binding));
                   },
                   [&](const ir::abst& x) {
                     output_ += std::format("abst type={} param={}\n", type, binding_name(x.param));
                     term_child("body", x.body, true);
                   },
                   [&](const ir::appl& x) {
                     output_ += std::format("appl type={}\n", type);
                     term_child("func", x.func, false);
                     term_child("arg", x.arg, true);
                   },
                   [&](const ir::abst_chain& x) {
                     output_ += std::format("abst_chain type={} params=[", type);
                     for (std::size_t i = 0; i < x.params.size(); ++i) {
                       if (i) output_ += ", ";
                       output_ += binding_name(x.params[i]);
                     }
                     output_ += "]\n";
                     term_child("body", x.body, true);
                   },
                   [&](const ir::appl_chain& x) {
                     output_ += std::format("appl_chain type={}\n", type);
                     term_child("func", x.func, x.args.empty());
                     for (std::size_t i = 0; i < x.args.size(); ++i)
                       term_child(std::format("arg[{}]", i), x.args[i], i + 1 == x.args.size());
                   },
                   [&](const ir::let_expr& x) {
                     output_ += std::format("let type={} binding={}\n", type, binding_name(x.binding));
                     term_child("bound", x.bound, false);
                     term_child("body", x.body, true);
                   },
                   [&](const ir::unary& x) {
                     output_ +=
                         std::format("unary type={} op={}\n", type, x.op == ir::unary_op::negate ? "-" : "<unknown>");
                     term_child("operand", x.operand, true);
                   },
                   [&](const ir::binop& x) {
                     const char* op = "<unknown>";
                     switch (x.op) {
                       case ir::binary_op::add:
                         op = "+";
                         break;
                       case ir::binary_op::subtract:
                         op = "-";
                         break;
                       case ir::binary_op::multiply:
                         op = "*";
                         break;
                       case ir::binary_op::divide:
                         op = "/";
                         break;
                       case ir::binary_op::equal:
                         op = "=";
                         break;
                       case ir::binary_op::not_equal:
                         op = "!=";
                         break;
                       case ir::binary_op::greater:
                         op = ">";
                         break;
                       case ir::binary_op::less:
                         op = "<";
                         break;
                     }
                     output_ += std::format("binop type={} op={}\n", type, op);
                     term_child("left", x.left, false);
                     term_child("right", x.right, true);
                   },
                   [&](const ir::ifexpr& x) {
                     output_ += std::format("ifexpr type={}\n", type);
                     term_child("cond", x.cond, false);
                     term_child("then", x.then, false);
                     term_child("else", x.els, true);
                   },
                   [&](const ir::region& x) {
                     output_ += std::format("region type={} entry=bb{}\n", type, x.entry.index);
                     for (std::size_t i = 0; i < x.entry_args.size(); ++i)
                       term_child(std::format("entry_arg[{}]", i), x.entry_args[i],
                                  i + 1 == x.entry_args.size() && x.blocks.empty());
                     for (std::size_t i = 0; i < x.blocks.size(); ++i)
                       child(std::format("block[{}]", i), i + 1 == x.blocks.size(), [&] { print_block(x.blocks[i]); });
                   },
               },
               term.value);
  }

  void print_jump(const ir::jump& jump) {
    output_ += std::format("jump target=bb{}\n", jump.target.index);
    for (std::size_t i = 0; i < jump.args.size(); ++i)
      term_child(std::format("arg[{}]", i), jump.args[i], i + 1 == jump.args.size());
  }

  void print_block(const ir::block& block) {
    output_ += "block params=[";
    for (std::size_t i = 0; i < block.params.size(); ++i) {
      if (i) output_ += ", ";
      output_ += binding_name(block.params[i]);
    }
    output_ += "]\n";
    for (const auto& def : block.definitions) {
      child("def", false, [&] {
        output_ += std::format("binding={}\n", binding_name(def.binding));
        term_child("value", def.value, true);
      });
    }
    child("end", true, [&] {
      std::visit(overloaded{
                     [&](const ir::jump& x) { print_jump(x); },
                     [&](const ir::branch& x) {
                       output_ += "branch\n";
                       term_child("cond", x.cond, false);
                       child("then", false, [&] { print_jump(x.then_jump); });
                       child("else", true, [&] { print_jump(x.else_jump); });
                     },
                     [&](const ir::yield& x) {
                       output_ += "yield\n";
                       term_child("value", x.value, true);
                     },
                 },
                 block.end);
    });
  }

  const ir::arena& nodes_;
  const sema::type_arena& types_;
  std::string output_;
  std::string prefix_;
};

}  // namespace

std::string dump(const ast::term& term) { return tree_printer{}.dump(term); }
std::string dump(const ir::root& root, const sema::type_arena& types) {
  return ir_printer{root.nodes, types}.dump(root.term);
}
