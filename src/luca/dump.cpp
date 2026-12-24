#include <cstddef>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "luca/ast.hpp"
#include "luca/dump.hpp"
#include "luca/ir.hpp"
#include "luca/utils.hpp"

namespace luca {
namespace {

std::string_view spelling(token_kind op) {
  switch (op) {
    case token_kind::plus:
      return "+";
    case token_kind::minus:
      return "-";
    case token_kind::star:
      return "*";
    case token_kind::slash:
      return "/";
    case token_kind::percent:
      return "%";
    default:
      return "<unknown>";
  }
}

class tree_printer {
 protected:
  template <class F>
  void child(std::string_view role, bool last, F&& print) {
    if (prefix_.size() / 2 >= max_dump_nesting) throw std::length_error{"dump nesting limit exceeded"};
    output_ += std::format("{}{}{}: ", prefix_, last ? "`-" : "|-", role);
    auto size = prefix_.size();
    prefix_ += last ? "  " : "| ";
    print();
    prefix_.resize(size);
  }

  std::string output_;

 private:
  std::string prefix_;
};

class ast_printer : private tree_printer {
 public:
  explicit ast_printer(const ast::program& program) : program_{program} {}

  std::string run() {
    output_ += "prog\n";
    for (std::size_t i = 0; i < program_.dcls.size(); ++i)
      child(std::format("dcl[{}]", i), i + 1 == program_.dcls.size(), [&] { print(program_.dcls[i]); });
    return std::move(output_);
  }

 private:
  std::string_view name(const ast::identifier& id) const { return ast::source_text(program_, id.loc); }

  void print(const ast::binder& binder) {
    output_ += std::format("bnd name={}\n", name(binder.name));
    child("ty", true, [&] { print(binder.type); });
  }

  void print(const ast::ctor& ctor) {
    output_ += std::format("ctor name={}\n", name(ctor.name));
    auto remaining = ctor.parameters.size() + std::size_t{ctor.type.has_value()};
    for (std::size_t i = 0; i < ctor.parameters.size(); ++i)
      child(std::format("param[{}]", i), --remaining == 0, [&] { print(ctor.parameters[i]); });
    if (ctor.type) child("res", --remaining == 0, [&] { print(ctor.type->get()); });
  }

  void print(const ast::match_branch& branch) {
    output_ += std::format("br ctor={} flds=[", name(branch.ctor));
    for (std::size_t i = 0; i < branch.parameters.size(); ++i) {
      if (i) output_ += ", ";
      output_ += name(branch.parameters[i]);
    }
    output_ += "]\n";
    child("body", true, [&] { print(branch.body); });
  }

  void print(const ast::dcl& decl) {
    std::visit(detail::cases{
                   [&](const ast::inductive_dcl& d) {
                     output_ += std::format("ind name={}\n", name(d.name));
                     auto remaining = d.parameters.size() + 1 + d.ctors.size();
                     for (std::size_t i = 0; i < d.parameters.size(); ++i)
                       child(std::format("param[{}]", i), --remaining == 0, [&] { print(d.parameters[i]); });
                     child("ty", --remaining == 0, [&] { print(d.type); });
                     for (std::size_t i = 0; i < d.ctors.size(); ++i)
                       child(std::format("ctor[{}]", i), --remaining == 0, [&] { print(d.ctors[i]); });
                   },
                   [&](const ast::function_dcl& d) {
                     definition("func", d.name, d.parameters, d.result_type, d.decreases, d.body);
                   },
                   [&](const ast::theorem_dcl& d) {
                     definition("thm", d.name, d.parameters, d.proposition, d.decreases, d.body);
                   },
                   [&](const ast::test_dcl& d) {
                     output_ += std::format("test name={}\n", name(d.name));
                     child("body", true, [&] { print(d.body); });
                   },
               },
               decl);
  }

  void definition(std::string_view role, const ast::identifier& id, const std::vector<ast::binder>& parameters,
                  const ast::expr& result, const std::optional<ast::identifier>& decreases, const ast::expr& body) {
    output_ += std::format("{} name={}", role, name(id));
    if (decreases) output_ += std::format(" decr={}", name(*decreases));
    output_ += '\n';
    auto remaining = parameters.size() + 2;
    for (std::size_t i = 0; i < parameters.size(); ++i)
      child(std::format("param[{}]", i), --remaining == 0, [&] { print(parameters[i]); });
    child("res", --remaining == 0, [&] { print(result); });
    child("body", --remaining == 0, [&] { print(body); });
  }

  void print(const ast::expr& expr) {
    std::visit(detail::cases{
                   [&](const ast::name_expr& e) { output_ += std::format("name val={}\n", name(e.name)); },
                   [&](const ast::integer_expr&) {
                     output_ += std::format("int val={}\n", ast::source_text(program_, expr.loc));
                   },
                   [&](const ast::sort_expr& e) { output_ += e.value == ast::sort::prop ? "Prop\n" : "Type\n"; },
                   [&](const ast::parenthesized_expr& e) {
                     output_ += "paren\n";
                     child("expr", true, [&] { print(e.inner); });
                   },
                   [&](const ast::application_expr& e) {
                     output_ += "app\n";
                     child("func", e.arguments.empty(), [&] { print(e.callee); });
                     for (std::size_t i = 0; i < e.arguments.size(); ++i)
                       child(std::format("arg[{}]", i), i + 1 == e.arguments.size(), [&] { print(e.arguments[i]); });
                   },
                   [&](const ast::unary_expr& e) {
                     output_ += std::format("un op={}\n", spelling(e.op));
                     child("arg", true, [&] { print(e.operand); });
                   },
                   [&](const ast::binary_expr& e) {
                     output_ += std::format("bin op={}\n", spelling(e.op));
                     child("lhs", false, [&] { print(e.left); });
                     child("rhs", true, [&] { print(e.right); });
                   },
                   [&](const ast::arrow_expr& e) {
                     output_ += "arr\n";
                     child("dom", false, [&] { print(e.domain); });
                     child("cod", true, [&] { print(e.codomain); });
                   },
                   [&](const ast::dependent_arrow_expr& e) {
                     output_ += "pi\n";
                     child("param", false, [&] { print(e.parameter); });
                     child("cod", true, [&] { print(e.codomain); });
                   },
                   [&](const ast::function_expr& e) {
                     output_ += "lam\n";
                     for (std::size_t i = 0; i < e.parameters.size(); ++i)
                       child(std::format("param[{}]", i), false, [&] { print(e.parameters[i]); });
                     child("body", true, [&] { print(e.body); });
                   },
                   [&](const ast::let_expr& e) {
                     output_ += "let\n";
                     child("bind", false, [&] { print(e.binding); });
                     child("val", false, [&] { print(e.value); });
                     child("body", true, [&] { print(e.body); });
                   },
                   [&](const ast::match_expr& e) {
                     output_ += "match";
                     if (e.as_name) output_ += std::format(" as={}", name(*e.as_name));
                     if (e.in) {
                       output_ += std::format(" in={} idxs=[", name(e.in->family));
                       for (std::size_t i = 0; i < e.in->indices.size(); ++i) {
                         if (i) output_ += ", ";
                         output_ += name(e.in->indices[i]);
                       }
                       output_ += ']';
                     }
                     output_ += '\n';
                     auto remaining = 1 + std::size_t{e.return_type.has_value()} + e.branches.size();
                     child("scrut", --remaining == 0, [&] { print(e.scrutinee); });
                     if (e.return_type) child("ret", --remaining == 0, [&] { print(e.return_type->get()); });
                     for (std::size_t i = 0; i < e.branches.size(); ++i)
                       child(std::format("br[{}]", i), --remaining == 0, [&] { print(e.branches[i]); });
                   },
               },
               expr.value);
  }

  const ast::program& program_;
};

std::string universe(const ir::universe_level& level) {
  std::string result;
  if (level.maximum.size() != 1) result += "max(";
  for (std::size_t i = 0; i < level.maximum.size(); ++i) {
    if (i) result += ", ";
    const auto& atom = level.maximum[i];
    result += std::visit(detail::cases{[](ir::universe_zero) { return std::string("0"); },
                                       [](ir::universe_parameter p) { return std::format("u{}", p.index); },
                                       [](ir::universe_meta m) { return std::format("?u{}", m.index); }},
                         atom.base);
    if (atom.offset) result += std::format("+{}", atom.offset);
  }
  if (level.maximum.size() != 1) result += ')';
  return result;
}

std::string universe_context(const std::optional<ir::universe_context>& context) {
  if (!context) return "?";
  std::string result = "[";
  for (std::size_t i = 0; i < context->parameters.size(); ++i) {
    if (i) result += ", ";
    result += std::format("u{}", context->parameters[i].index);
  }
  result += "; ";
  for (std::size_t i = 0; i < context->constraints.size(); ++i) {
    if (i) result += ", ";
    const auto& c = context->constraints[i];
    result += std::format("{} {} {}", universe(c.left),
                          c.relation == ir::universe_relation::equal ? "=" : "<=", universe(c.right));
  }
  result += ']';
  return result;
}

std::string universe_instance(const std::optional<std::vector<ir::universe_level>>& instance) {
  if (!instance) return "?";
  std::string result = "[";
  for (std::size_t i = 0; i < instance->size(); ++i) {
    if (i) result += ", ";
    result += universe((*instance)[i]);
  }
  result += ']';
  return result;
}

std::string_view numeric(const std::optional<ir::numeric_type>& type) {
  if (!type) return "?";
  return *type == ir::numeric_type::nat ? "Nat" : "Z";
}

std::string_view spelling(ir::arithmetic_op op) {
  switch (op) {
    case ir::arithmetic_op::positive:
      return "+";
    case ir::arithmetic_op::negative:
      return "-";
    case ir::arithmetic_op::add:
      return "+";
    case ir::arithmetic_op::subtract:
      return "-";
    case ir::arithmetic_op::multiply:
      return "*";
    case ir::arithmetic_op::divide:
      return "/";
    case ir::arithmetic_op::remainder:
      return "%";
  }
  return "<unknown>";
}

class ir_printer : private tree_printer {
 public:
  explicit ir_printer(const ir::core_module& program) : program_{program} {}

  std::string run() {
    output_ += "mod\n";
    const auto& decls = program_.declarations();
    for (std::size_t i = 0; i < decls.size(); ++i)
      child(std::format("dcl[{}]", i), i + 1 == decls.size(), [&] { print(decls[i]); });
    return std::move(output_);
  }

 private:
  std::string name(ir::global_id id) const { return std::format("{}#g{}", program_.get(id).name, id.index); }
  std::string name(ir::local_id id) const {
    const auto& spelling = program_.get(id).name;
    return std::format("{}#l{}", spelling.empty() ? "<anonymous>" : spelling, id.index);
  }

  void print(ir::local_id id) {
    const auto& local = program_.get(id);
    output_ += std::format("bnd name={}", name(id));
    if (!local.type) output_ += " ty=?";
    output_ += '\n';
    if (local.type) child("ty", true, [&] { print(*local.type); });
  }

  void print(const ir::ctor& ctor) {
    output_ += std::format("ctor name={} fam={}\n", name(ctor.id), name(*program_.get(ctor.id).family));
    for (std::size_t i = 0; i < ctor.fields.size(); ++i)
      child(std::format("fld[{}]", i), false, [&] { print(ctor.fields[i]); });
    child("res", true, [&] { print(ctor.result_type); });
  }

  void print(const ir::declaration& decl) {
    std::visit(detail::cases{
                   [&](const ir::inductive& d) {
                     output_ += std::format("ind name={} univ={}\n", name(d.id), universe_context(d.universes));
                     auto remaining = d.parameters.size() + d.indices.size() + 1 + d.constructors.size();
                     for (std::size_t i = 0; i < d.parameters.size(); ++i)
                       child(std::format("param[{}]", i), --remaining == 0, [&] { print(d.parameters[i]); });
                     for (std::size_t i = 0; i < d.indices.size(); ++i)
                       child(std::format("idx[{}]", i), --remaining == 0, [&] { print(d.indices[i]); });
                     child("sort", --remaining == 0, [&] { print(d.result_sort); });
                     for (std::size_t i = 0; i < d.constructors.size(); ++i)
                       child(std::format("ctor[{}]", i), --remaining == 0, [&] { print(d.constructors[i]); });
                   },
                   [&](const ir::definition& d) {
                     std::string_view role;
                     switch (d.role) {
                       case ir::definition_role::function:
                         role = "func";
                         break;
                       case ir::definition_role::theorem:
                         role = "thm";
                         break;
                       case ir::definition_role::test:
                         role = "test";
                         break;
                     }
                     output_ +=
                         std::format("{} name={} univ={} vis={}", role, name(d.id), universe_context(d.universes),
                                     d.visibility == ir::transparency::transparent ? "transparent" : "opaque");
                     if (d.decreases) output_ += std::format(" decr={}", name(*d.decreases));
                     output_ += '\n';
                     for (std::size_t i = 0; i < d.parameters.size(); ++i)
                       child(std::format("param[{}]", i), false, [&] { print(d.parameters[i]); });
                     child("res", false, [&] { print(d.result_type); });
                     child("body", true, [&] { print(d.body); });
                   },
               },
               decl);
  }

  void print(const ir::branch& branch) {
    output_ += std::format("br ctor={}\n", name(branch.ctor));
    for (std::size_t i = 0; i < branch.fields.size(); ++i)
      child(std::format("fld[{}]", i), false, [&] { print(branch.fields[i]); });
    child("body", true, [&] { print(branch.body); });
  }

  void print(const ir::motive& motive) {
    std::string_view origin;
    switch (motive.origin) {
      case ir::motive_origin::explicit_motive:
        origin = "explicit";
        break;
      case ir::motive_origin::inferred:
        origin = "inferred";
        break;
      case ir::motive_origin::unresolved:
        origin = "unresolved";
        break;
    }
    output_ += std::format("mot orig={}", origin);
    if (!motive.result) output_ += " res=?";
    output_ += '\n';
    for (std::size_t i = 0; i < motive.indices.size(); ++i)
      child(std::format("idx[{}]", i), false, [&] { print(motive.indices[i]); });
    child("subj", !motive.result, [&] { print(motive.subject); });
    if (motive.result) child("res", true, [&] { print(*motive.result); });
  }

  void print(ir::term_id id) {
    const auto& term = program_.get(id);
    auto children = [&](std::size_t count, auto&& visit_children) {
      auto remaining = count + std::size_t{term.type.has_value()};
      auto add = [&](std::string_view role, auto&& visit) { child(role, --remaining == 0, visit); };
      visit_children(add);
      if (term.type) add("ty", [&] { print(*term.type); });
    };
    std::visit(detail::cases{
                   [&](const ir::sort& x) {
                     if (x.kind == ir::sort_kind::prop)
                       output_ += "Prop\n";
                     else
                       output_ += std::format("Type lvl={}\n", x.level ? universe(*x.level) : "?");
                     children(0, [](auto&) {});
                   },
                   [&](const ir::local_ref& x) {
                     output_ += std::format("loc name={}\n", name(x.id));
                     children(0, [](auto&) {});
                   },
                   [&](const ir::global_ref& x) {
                     output_ +=
                         std::format("glob name={} inst={}\n", name(x.id), universe_instance(x.universe_instance));
                     children(0, [](auto&) {});
                   },
                   [&](const ir::product& x) {
                     output_ += "pi\n";
                     children(2, [&](auto& add) {
                       add("param", [&] { print(x.parameter); });
                       add("body", [&] { print(x.body); });
                     });
                   },
                   [&](const ir::lambda& x) {
                     output_ += "lam\n";
                     children(2, [&](auto& add) {
                       add("param", [&] { print(x.parameter); });
                       add("body", [&] { print(x.body); });
                     });
                   },
                   [&](const ir::application& x) {
                     output_ += "app\n";
                     children(1 + x.arguments.size(), [&](auto& add) {
                       add("func", [&] { print(x.function); });
                       for (std::size_t i = 0; i < x.arguments.size(); ++i)
                         add(std::format("arg[{}]", i), [&] { print(x.arguments[i]); });
                     });
                   },
                   [&](const ir::let& x) {
                     output_ += "let\n";
                     children(3, [&](auto& add) {
                       add("bind", [&] { print(x.binding); });
                       add("val", [&] { print(x.value); });
                       add("body", [&] { print(x.body); });
                     });
                   },
                   [&](const ir::literal& x) {
                     output_ += std::format("int val={} num={}\n", x.digits, numeric(x.type));
                     children(0, [](auto&) {});
                   },
                   [&](const ir::arithmetic& x) {
                     output_ += std::format("arith op={} num={}\n", spelling(x.op), numeric(x.type));
                     children(x.operands.size(), [&](auto& add) {
                       for (std::size_t i = 0; i < x.operands.size(); ++i)
                         add(std::format("arg[{}]", i), [&] { print(x.operands[i]); });
                     });
                   },
                   [&](const ir::case_expr& x) {
                     output_ += std::format("case fam={} params={} idxs={}\n", name(x.family),
                                            x.parameters ? std::to_string(x.parameters->size()) : "?",
                                            x.scrutinee_indices ? std::to_string(x.scrutinee_indices->size()) : "?");
                     auto count = 2 + (x.parameters ? x.parameters->size() : 0) +
                                  (x.scrutinee_indices ? x.scrutinee_indices->size() : 0) + x.branches.size();
                     children(count, [&](auto& add) {
                       add("scrut", [&] { print(x.scrutinee); });
                       if (x.parameters)
                         for (std::size_t i = 0; i < x.parameters->size(); ++i)
                           add(std::format("param[{}]", i), [&] { print((*x.parameters)[i]); });
                       if (x.scrutinee_indices)
                         for (std::size_t i = 0; i < x.scrutinee_indices->size(); ++i)
                           add(std::format("sidx[{}]", i), [&] { print((*x.scrutinee_indices)[i]); });
                       add("mot", [&] { print(x.return_motive); });
                       for (std::size_t i = 0; i < x.branches.size(); ++i)
                         add(std::format("br[{}]", i), [&] { print(x.branches[i]); });
                     });
                   },
               },
               term.value);
  }

  const ir::core_module& program_;
};

}  // namespace

std::string dump(const ast::program& program) { return ast_printer{program}.run(); }
std::string dump(const ir::core_module& program) { return ir_printer{program}.run(); }

}  // namespace luca
