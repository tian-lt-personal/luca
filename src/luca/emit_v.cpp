#include <algorithm>
#include <array>
#include <cstddef>
#include <flat_map>
#include <flat_set>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "luca/emit.hpp"
#include "luca/ir.hpp"
#include "luca/utils.hpp"

namespace luca {
namespace {

constexpr std::size_t max_emit_nesting = 1024;
using nameset = std::flat_set<std::string>;
enum class name_kind : bool { ordinary, inductive };
enum class binder_types : bool { ignore, include };

constexpr auto keywords = std::to_array<std::string_view>(
    {"Axiom",   "CoFixpoint", "Definition", "Fixpoint", "Hypothesis", "Parameter", "Prop",  "SProp", "Set", "Theorem",
     "Type",    "Variable",   "_",          "as",       "at",         "by",        "cofix", "else",  "end", "exists",
     "exists2", "fix",        "for",        "forall",   "fun",        "if",        "in",    "is",    "let", "match",
     "mod",     "of",         "return",     "then",     "using",      "where",     "with"});
static_assert(std::ranges::is_sorted(keywords));

bool valid_name(std::string_view name) {
  auto first = [](char c) { return c == '_' || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); };
  auto rest = [&](char c) { return first(c) || (c >= '0' && c <= '9'); };
  return !name.empty() && first(name.front()) && std::all_of(name.begin() + 1, name.end(), rest) &&
         !std::ranges::binary_search(keywords, name);
}

bool scheme_conflicts(std::string_view name, const nameset& unavailable) {
  return std::any_of(ir::scheme_suffixes.begin(), ir::scheme_suffixes.end(), [&](std::string_view suffix) {
    return unavailable.contains(std::string(name) + std::string(suffix));
  });
}

std::string fresh(std::string_view preferred, const nameset& unavailable, name_kind kind) {
  for (std::size_t i = 0;; ++i) {
    auto candidate = std::string(preferred);
    if (i) candidate += "_" + std::to_string(i);
    if (valid_name(candidate) && !unavailable.contains(candidate) &&
        (kind != name_kind::inductive || !scheme_conflicts(candidate, unavailable)))
      return candidate;
  }
}

std::string fallback(std::string_view original, const nameset& unavailable, name_kind kind) {
  if (original.empty()) return fresh("luca_subject", unavailable, kind);
  if (original == "_") return fresh("luca_underscore", unavailable, kind);
  if (std::all_of(original.begin(), original.end(),
                  [](char c) {
                    return c == '_' || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
                  }) &&
      !(original.front() >= '0' && original.front() <= '9'))
    return fresh(std::string(original) + "_luca", unavailable, kind);
  return fresh("luca_name", unavailable, kind);
}

struct references {
  std::flat_set<std::size_t> locals;
  std::flat_set<std::size_t> globals;
};

class names {
 public:
  names(const ir::core_module& mod, std::string_view module_name)
      : mod_{mod}, globals_(mod.global_count()), locals_(mod.local_count()), module_name_{module_name} {
    nameset protected_globals, protected_schemes;
    protected_globals.insert(module_name_);
    for (std::size_t i = 0; i < mod_.global_count(); ++i) {
      const auto& global = mod_.get(ir::global_id{i});
      if (!global.primitive && valid_name(global.name)) {
        protected_globals.insert(global.name);
        if (global.kind == ir::global_kind::inductive)
          for (auto suffix : ir::scheme_suffixes) protected_schemes.insert(global.name + std::string(suffix));
      }
    }
    nameset used{module_name_}, used_schemes;
    for (std::size_t i = 0; i < mod_.global_count(); ++i) {
      const auto& global = mod_.get(ir::global_id{i});
      if (global.primitive) continue;
      auto name = global.name;
      auto kind = global.kind == ir::global_kind::inductive ? name_kind::inductive : name_kind::ordinary;
      if (!valid_name(name) || used.contains(name) || used_schemes.contains(name) ||
          (kind == name_kind::inductive && scheme_conflicts(name, protected_globals))) {
        auto unavailable = protected_globals;
        unavailable.insert(protected_schemes.begin(), protected_schemes.end());
        unavailable.insert(used.begin(), used.end());
        unavailable.insert(used_schemes.begin(), used_schemes.end());
        name = fallback(name, unavailable, kind);
      }
      used.insert(name);
      if (kind == name_kind::inductive)
        for (auto suffix : ir::scheme_suffixes) used_schemes.insert(name + std::string(suffix));
      globals_[i] = std::move(name);
    }
    for (std::size_t i = 0; i < mod_.local_count(); ++i) {
      const auto& name = mod_.get(ir::local_id{i}).name;
      if (!name.empty()) protected_locals_.insert(name);
    }
    for (const auto& declaration : mod_.declarations()) {
      std::visit(detail::cases{[&](const ir::inductive& ind) { inductive(ind); },
                               [&](const ir::definition& def) { definition(def); }},
                 declaration);
    }
  }

  const std::string& global(ir::global_id id) const { return globals_.at(id.index); }
  const std::string& local(ir::local_id id) const {
    const auto& result = locals_.at(id.index);
    if (result.empty()) throw emit_error{mod_.get(id).loc.value_or(source_range{}), "unbound local in IR"};
    return result;
  }
  const std::string& module_name() const { return module_name_; }

 private:
  using env = std::flat_map<std::size_t, std::string>;

  void collect(ir::term_id id, references& result) {
    const auto& node = mod_.get(id);
    detail::nesting_guard<max_emit_nesting> guard{
        depth_, [&] { return emit_error{node.loc, "emission nesting limit exceeded"}; }};
    std::visit(detail::cases{[&](const ir::local_ref& x) { result.locals.insert(x.id.index); },
                             [&](const ir::global_ref& x) { result.globals.insert(x.id.index); },
                             [&](const ir::product& x) {
                               if (mod_.get(x.parameter).type) collect(*mod_.get(x.parameter).type, result);
                               collect(x.body, result);
                             },
                             [&](const ir::lambda& x) {
                               if (mod_.get(x.parameter).type) collect(*mod_.get(x.parameter).type, result);
                               collect(x.body, result);
                             },
                             [&](const ir::application& x) {
                               collect(x.function, result);
                               for (auto arg : x.arguments) collect(arg, result);
                             },
                             [&](const ir::let& x) {
                               if (mod_.get(x.binding).type) collect(*mod_.get(x.binding).type, result);
                               collect(x.value, result);
                               collect(x.body, result);
                             },
                             [&](const ir::arithmetic& x) {
                               for (auto operand : x.operands) collect(operand, result);
                             },
                             [&](const ir::case_expr& x) {
                               result.globals.insert(x.family.index);
                               collect(x.scrutinee, result);
                               if (x.parameters)
                                 for (auto parameter : *x.parameters) collect(parameter, result);
                               if (x.scrutinee_indices)
                                 for (auto index : *x.scrutinee_indices) collect(index, result);
                               if (x.return_motive.result) collect(*x.return_motive.result, result);
                               for (const auto& branch : x.branches) {
                                 result.globals.insert(branch.ctor.index);
                                 collect(branch.body, result);
                               }
                             },
                             [&](const auto&) {}},
               node.value);
  }

  void bind(ir::local_id id, env& scope, nameset& group, const std::vector<ir::term_id>& tail) {
    references needed;
    for (auto term : tail) collect(term, needed);
    auto unavailable = group;
    for (auto index : needed.locals) {
      auto found = scope.find(index);
      if (found != scope.end()) unavailable.insert(found->second);
    }
    if (current_ && needed.globals.contains(current_->index)) unavailable.insert(global(*current_));
    const auto& local = mod_.get(id);
    auto name = locals_.at(id.index);
    if (!name.empty()) {
      if (unavailable.contains(name))
        throw emit_error{local.loc.value_or(source_range{}), "shared binder name conflicts"};
    } else if (valid_name(local.name) && !unavailable.contains(local.name)) {
      name = local.name;
    } else {
      unavailable.insert(protected_locals_.begin(), protected_locals_.end());
      name = fallback(local.name, unavailable, name_kind::ordinary);
    }
    locals_[id.index] = name;
    group.insert(name);
    scope.insert_or_assign(id.index, std::move(name));
  }

  void bindings(const std::vector<ir::local_id>& params, env& scope, const std::vector<ir::term_id>& tail,
                binder_types types) {
    nameset group;
    for (std::size_t i = 0; i < params.size(); ++i) {
      if (types == binder_types::include && mod_.get(params[i]).type) walk(*mod_.get(params[i]).type, scope);
      auto remaining = tail;
      if (types == binder_types::include)
        for (std::size_t j = i + 1; j < params.size(); ++j)
          if (mod_.get(params[j]).type) remaining.push_back(*mod_.get(params[j]).type);
      bind(params[i], scope, group, remaining);
    }
  }

  void walk(ir::term_id id, const env& outer) {
    const auto& node = mod_.get(id);
    detail::nesting_guard<max_emit_nesting> guard{
        depth_, [&] { return emit_error{node.loc, "emission nesting limit exceeded"}; }};
    std::visit(detail::cases{[&](const ir::product& x) {
                               auto scope = outer;
                               bindings({x.parameter}, scope, {x.body}, binder_types::include);
                               walk(x.body, scope);
                             },
                             [&](const ir::lambda& x) {
                               auto scope = outer;
                               bindings({x.parameter}, scope, {x.body}, binder_types::include);
                               walk(x.body, scope);
                             },
                             [&](const ir::application& x) {
                               walk(x.function, outer);
                               for (auto arg : x.arguments) walk(arg, outer);
                             },
                             [&](const ir::let& x) {
                               if (mod_.get(x.binding).type) walk(*mod_.get(x.binding).type, outer);
                               walk(x.value, outer);
                               auto scope = outer;
                               nameset group;
                               bind(x.binding, scope, group, {x.body});
                               walk(x.body, scope);
                             },
                             [&](const ir::arithmetic& x) {
                               for (auto operand : x.operands) walk(operand, outer);
                             },
                             [&](const ir::case_expr& x) {
                               walk(x.scrutinee, outer);
                               if (x.parameters)
                                 for (auto parameter : *x.parameters) walk(parameter, outer);
                               if (x.scrutinee_indices)
                                 for (auto index : *x.scrutinee_indices) walk(index, outer);
                               auto motive = outer;
                               std::vector<ir::local_id> binders{x.return_motive.subject};
                               binders.insert(binders.end(), x.return_motive.indices.begin(),
                                              x.return_motive.indices.end());
                               std::vector<ir::term_id> tail;
                               if (x.return_motive.result) tail.push_back(*x.return_motive.result);
                               bindings(binders, motive, tail, binder_types::ignore);
                               if (x.return_motive.result) walk(*x.return_motive.result, motive);
                               for (const auto& branch : x.branches) {
                                 auto scope = outer;
                                 bindings(branch.fields, scope, {branch.body}, binder_types::ignore);
                                 walk(branch.body, scope);
                               }
                             },
                             [&](const auto&) {}},
               node.value);
  }

  void inductive(const ir::inductive& ind) {
    current_ = ind.id;
    std::vector<ir::term_id> tail{ind.result_sort};
    for (auto index : ind.indices)
      if (mod_.get(index).type) tail.push_back(*mod_.get(index).type);
    for (const auto& ctor : ind.constructors) {
      tail.push_back(ctor.result_type);
      for (auto field : ctor.fields)
        if (mod_.get(field).type) tail.push_back(*mod_.get(field).type);
    }
    env parameters;
    bindings(ind.parameters, parameters, tail, binder_types::include);
    auto signature = parameters;
    bindings(ind.indices, signature, {ind.result_sort}, binder_types::include);
    walk(ind.result_sort, signature);
    for (const auto& ctor : ind.constructors) {
      auto fields = parameters;
      bindings(ctor.fields, fields, {ctor.result_type}, binder_types::include);
      walk(ctor.result_type, fields);
    }
  }

  void definition(const ir::definition& def) {
    current_ = def.id;
    env scope;
    bindings(def.parameters, scope, {def.result_type, def.body}, binder_types::include);
    walk(def.result_type, scope);
    walk(def.body, scope);
  }

  const ir::core_module& mod_;
  std::vector<std::string> globals_;
  std::vector<std::string> locals_;
  nameset protected_locals_;
  std::optional<ir::global_id> current_;
  std::string module_name_;
  std::size_t depth_ = 0;
};

class v_emitter {
 public:
  v_emitter(const ir::core_module& mod, std::string_view module_name) : mod_{mod}, names_{mod, module_name} {
    for (const auto& declaration : mod_.declarations())
      if (const auto* ind = std::get_if<ir::inductive>(&declaration)) inductives_.emplace(ind->id.index, ind);
  }

  std::string emit() {
    std::string out =
        "From Stdlib Require Import Arith Bool ZArith.\n"
        "Set Elimination Schemes.\n"
        "Set Universe Polymorphism.\n\nModule " +
        names_.module_name() + ".\n\n";
    for (const auto& declaration : mod_.declarations()) {
      universes_.clear();
      auto text = std::visit(detail::cases{[&](const ir::inductive& x) { return inductive(x); },
                                           [&](const ir::definition& x) { return definition(x); }},
                             declaration);
      if (!universes_.empty()) {
        out += "Section luca_universes.\nUniverse";
        for (auto index : universes_) out += " luca_u" + std::to_string(index);
        out += ".\n";
      }
      out += text;
      if (!universes_.empty()) out += "End luca_universes.\n";
      out += "\n";
    }
    out += "End " + names_.module_name() + ".\n";
    for (const auto& declaration : mod_.declarations()) {
      const auto* def = std::get_if<ir::definition>(&declaration);
      if (!def || def->role != ir::definition_role::test) continue;
      out += "\nGoal (@Corelib.Init.Logic.eq Corelib.Init.Datatypes.bool (@" + names_.module_name() + "." +
             names_.global(def->id) +
             ") Corelib.Init.Datatypes.true).\n"
             "Proof. exact (@Corelib.Init.Logic.eq_refl Corelib.Init.Datatypes.bool "
             "Corelib.Init.Datatypes.true). Qed.\n";
    }
    return out;
  }

 private:
  [[noreturn]] static void fail(source_range loc, std::string_view message) { throw emit_error{loc, message}; }

  std::string binder(ir::local_id id) {
    const auto& local = mod_.get(id);
    if (!local.type) fail(local.loc.value_or(source_range{}), "cannot emit an untyped binder");
    return "(" + names_.local(id) + " : " + term(*local.type) + ")";
  }

  std::string global(ir::global_id id, source_range loc) const {
    const auto& value = mod_.get(id);
    if (!value.primitive) {
      if (current_ && *current_ == id) return names_.global(id);
      if (current_inductive_ && value.family && *value.family == *current_inductive_)
        fail(loc, "cannot reference a constructor while its inductive is being declared");
      return names_.module_name() + "." + names_.global(id);
    }
    switch (*value.primitive) {
      case ir::builtin::nat:
        return "Corelib.Init.Datatypes.nat";
      case ir::builtin::zero:
        return "Corelib.Init.Datatypes.O";
      case ir::builtin::succ:
        return "Corelib.Init.Datatypes.S";
      case ir::builtin::Z:
        return "Corelib.Numbers.BinNums.Z";
      case ir::builtin::boolean:
        return "Corelib.Init.Datatypes.bool";
      case ir::builtin::false_:
        return "Corelib.Init.Datatypes.false";
      case ir::builtin::true_:
        return "Corelib.Init.Datatypes.true";
      case ir::builtin::equality:
        return "Corelib.Init.Logic.eq";
      case ir::builtin::refl:
        return "Corelib.Init.Logic.eq_refl";
      case ir::builtin::congruence:
        return "Corelib.Init.Logic.f_equal";
    }
    fail(loc, "unsupported primitive");
  }

  std::pair<std::size_t, std::size_t> family_arity(ir::global_id id, source_range loc) const {
    const auto& family = mod_.get(id);
    if (family.primitive == ir::builtin::nat || family.primitive == ir::builtin::boolean) return {0, 0};
    if (family.primitive == ir::builtin::equality) return {2, 1};
    auto found = inductives_.find(id.index);
    if (found == inductives_.end()) fail(loc, "unsupported match family");
    return {found->second->parameters.size(), found->second->indices.size()};
  }

  std::string sort(const ir::sort& value, source_range loc) {
    if (value.kind == ir::sort_kind::prop) {
      if (value.level) fail(loc, "unexpected universe level on Prop");
      return "Prop";
    }
    if (!value.level) return "Type";
    const auto& maximum = value.level->maximum;
    if (maximum.size() != 1 || maximum[0].offset != 0 || !std::holds_alternative<ir::universe_meta>(maximum[0].base))
      fail(loc, "explicit universe levels are not supported");
    auto index = std::get<ir::universe_meta>(maximum[0].base).index;
    universes_.insert(index);
    return "Type@{luca_u" + std::to_string(index) + "}";
  }

  std::string arithmetic(const ir::arithmetic& value, source_range loc) {
    if (!value.type) fail(loc, "unresolved numeric type");
    bool nat = *value.type == ir::numeric_type::nat;
    bool unary = value.op == ir::arithmetic_op::positive || value.op == ir::arithmetic_op::negative;
    if (value.operands.size() != (unary ? 1 : 2)) fail(loc, "invalid arithmetic arity");
    if (value.op == ir::arithmetic_op::positive)
      return "(" + term(value.operands[0]) + " : " +
             (nat ? "Corelib.Init.Datatypes.nat" : "Corelib.Numbers.BinNums.Z") + ")";
    if (value.op == ir::arithmetic_op::negative && nat) fail(loc, "negation requires Z");
    std::string_view fn;
    switch (value.op) {
      case ir::arithmetic_op::positive:
        break;
      case ir::arithmetic_op::negative:
        fn = "Corelib.BinNums.IntDef.Z.opp";
        break;
      case ir::arithmetic_op::add:
        fn = nat ? "Corelib.Init.Nat.add" : "Corelib.BinNums.IntDef.Z.add";
        break;
      case ir::arithmetic_op::subtract:
        fn = nat ? "Corelib.Init.Nat.sub" : "Corelib.BinNums.IntDef.Z.sub";
        break;
      case ir::arithmetic_op::multiply:
        fn = nat ? "Corelib.Init.Nat.mul" : "Corelib.BinNums.IntDef.Z.mul";
        break;
      case ir::arithmetic_op::divide:
        fn = nat ? "Corelib.Init.Nat.div" : "Corelib.BinNums.IntDef.Z.quot";
        break;
      case ir::arithmetic_op::remainder:
        fn = nat ? "Corelib.Init.Nat.modulo" : "Corelib.BinNums.IntDef.Z.rem";
        break;
    }
    auto out = "(" + std::string(fn);
    for (auto operand : value.operands) out += " " + term(operand);
    return out + ")";
  }

  std::string match(const ir::case_expr& value, source_range loc) {
    auto [parameters, indices] = family_arity(value.family, loc);
    if (value.return_motive.indices.size() != indices || (value.parameters && value.parameters->size() != parameters) ||
        (value.scrutinee_indices && value.scrutinee_indices->size() != indices))
      fail(loc, "invalid match family arity");
    auto scrutinee = term(value.scrutinee);
    if (value.parameters || value.scrutinee_indices) {
      auto type = "(@" + global(value.family, loc);
      for (std::size_t i = 0; i < parameters; ++i) type += value.parameters ? " " + term((*value.parameters)[i]) : " _";
      for (std::size_t i = 0; i < indices; ++i)
        type += value.scrutinee_indices ? " " + term((*value.scrutinee_indices)[i]) : " _";
      scrutinee = "(" + scrutinee + " : " + type + "))";
    }
    auto out = "(match " + scrutinee + " as " + names_.local(value.return_motive.subject);
    if (indices) {
      out += " in (@" + global(value.family, loc);
      for (std::size_t i = 0; i < parameters; ++i) out += " _";
      for (auto index : value.return_motive.indices) out += " (_ as " + names_.local(index) + ")";
      out += ")";
    }
    if (value.return_motive.result) out += " return " + term(*value.return_motive.result);
    out += " with";
    for (const auto& branch : value.branches) {
      if (mod_.get(branch.ctor).family != value.family) fail(branch.loc, "constructor belongs to another family");
      out += " | @" + global(branch.ctor, branch.loc);
      for (std::size_t i = 0; i < parameters; ++i) out += " _";
      for (auto field : branch.fields) out += " (_ as " + names_.local(field) + ")";
      out += " => " + term(branch.body);
    }
    return out + " end)";
  }

  std::string term(ir::term_id id) {
    const auto& node = mod_.get(id);
    detail::nesting_guard<max_emit_nesting> guard{
        depth_, [&] { return emit_error{node.loc, "emission nesting limit exceeded"}; }};
    return std::visit(
        detail::cases{
            [&](const ir::sort& x) { return sort(x, node.loc); },
            [&](const ir::local_ref& x) { return names_.local(x.id); },
            [&](const ir::global_ref& x) {
              if (x.universe_instance) fail(node.loc, "explicit universe instances are not supported");
              return "(@" + global(x.id, node.loc) + ")";
            },
            [&](const ir::product& x) { return "(forall " + binder(x.parameter) + ", " + term(x.body) + ")"; },
            [&](const ir::lambda& x) { return "(fun " + binder(x.parameter) + " => " + term(x.body) + ")"; },
            [&](const ir::application& x) {
              auto out = "(" + term(x.function);
              for (auto arg : x.arguments) out += " " + term(arg);
              return out + ")";
            },
            [&](const ir::let& x) {
              const auto& local = mod_.get(x.binding);
              if (!local.type) fail(node.loc, "cannot emit an untyped let");
              return "(let " + names_.local(x.binding) + " : " + term(*local.type) + " := " + term(x.value) + " in " +
                     term(x.body) + ")";
            },
            [&](const ir::literal& x) {
              if (!x.type) fail(node.loc, "unresolved numeric type");
              if (x.digits.empty() ||
                  !std::all_of(x.digits.begin(), x.digits.end(), [](char c) { return c >= '0' && c <= '9'; }))
                fail(node.loc, "invalid numeric literal");
              auto pos = x.digits.find_first_not_of('0');
              auto digits = pos == std::string::npos ? "0" : x.digits.substr(pos);
              return "(" + digits + (*x.type == ir::numeric_type::nat ? "%nat)" : "%Z)");
            },
            [&](const ir::arithmetic& x) { return arithmetic(x, node.loc); },
            [&](const ir::case_expr& x) { return match(x, node.loc); }},
        node.value);
  }

  std::string inductive(const ir::inductive& value) {
    if (value.universes) fail(value.loc, "explicit universe contexts are not supported");
    current_ = value.id;
    current_inductive_ = value.id;
    auto out = "Inductive " + names_.global(value.id);
    for (auto parameter : value.parameters) out += " " + binder(parameter);
    out += " : ";
    for (auto index : value.indices) out += "forall " + binder(index) + ", ";
    out += term(value.result_sort) + " :=\n";
    for (const auto& ctor : value.constructors) {
      out += "| " + names_.global(ctor.id) + " : ";
      for (auto field : ctor.fields) out += "forall " + binder(field) + ", ";
      out += term(ctor.result_type) + "\n";
    }
    current_inductive_.reset();
    return out + ".\n";
  }

  std::string definition(const ir::definition& value) {
    if (value.universes) fail(value.loc, "explicit universe contexts are not supported");
    current_ = value.id;
    if (value.visibility == ir::transparency::opaque && value.decreases) {
      auto out = "Definition " + names_.global(value.id) + " : ";
      for (auto parameter : value.parameters) out += "forall " + binder(parameter) + ", ";
      auto result = term(value.result_type);
      if (value.role == ir::definition_role::theorem) result = "(let luca_prop : Prop := " + result + " in luca_prop)";
      out += result + ".\nProof.\n  exact (fix " + names_.global(value.id);
      for (auto parameter : value.parameters) out += " " + binder(parameter);
      out += " {struct " + names_.local(*value.decreases) + "} : " + result + " := " + term(value.body) + ").\nQed.\n";
      return out;
    }
    auto out = std::string(value.decreases ? "Fixpoint " : "Definition ") + names_.global(value.id);
    for (auto parameter : value.parameters) out += " " + binder(parameter);
    if (value.decreases) out += " {struct " + names_.local(*value.decreases) + "}";
    auto result = term(value.result_type);
    if (value.role == ir::definition_role::theorem) result = "(let luca_prop : Prop := " + result + " in luca_prop)";
    if (value.visibility == ir::transparency::opaque)
      out += " : " + result + ".\nProof.\n  exact " + term(value.body) + ".\nQed.\n";
    else
      out += " : " + result + " :=\n  " + term(value.body) + ".\n";
    return out;
  }

  const ir::core_module& mod_;
  names names_;
  std::flat_map<std::size_t, const ir::inductive*> inductives_;
  std::flat_set<std::size_t> universes_;
  std::optional<ir::global_id> current_;
  std::optional<ir::global_id> current_inductive_;
  std::size_t depth_ = 0;
};

}  // namespace

std::string rocq_module_name(std::string_view name) {
  std::string result(name);
  bool has_alphanumeric = false;
  for (char& ch : result) {
    bool alphanumeric = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9');
    has_alphanumeric |= alphanumeric;
    if (!alphanumeric && ch != '_') ch = '_';
  }
  if (!has_alphanumeric || !valid_name(result) || result == "Import" || result == "Export") result.insert(0, "Luca_");
  return result;
}

std::string emit_v(const ir::core_module& mod, std::string_view module_name) {
  return v_emitter{mod, module_name}.emit();
}

}  // namespace luca
