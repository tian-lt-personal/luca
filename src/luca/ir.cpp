#include <algorithm>
#include <flat_map>
#include <flat_set>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "luca/ir.hpp"
#include "luca/utils.hpp"

namespace luca::ir {
namespace {

constexpr std::size_t max_ir_nesting = 512;
enum class binding_visibility : bool { hidden, visible };
enum class unbound_locals : bool { reject, preserve };

auto nesting_error(source_range loc) {
  return [loc] { return ir_error{loc, "IR expression nesting limit exceeded"}; };
}

struct family_info {
  std::size_t parameter_count;
  std::vector<std::optional<term_id>> index_types;
  std::vector<global_id> constructors;
  std::vector<local_id> parameters;
  std::vector<local_id> indices;
};
struct constructor_info {
  global_id family;
  std::vector<std::optional<term_id>> field_types;
  std::vector<local_id> fields;
  std::optional<term_id> result_type;
};
struct family_application {
  global_id family;
  std::vector<term_id> parameters;
  std::vector<term_id> indices;
};

}  // namespace

namespace detail {

class builder {
 public:
  explicit builder(const ast::program& source) : source_{source}, result_{ast::source_text(source)} {
    nat_ = primitive("Nat", builtin::nat, std::nullopt);
    auto zero = primitive("Zero", builtin::zero, nat_);
    auto succ = primitive("Succ", builtin::succ, nat_);
    families_.emplace(nat_.index, family_info{0, {}, {zero, succ}, {}, {}});
    constructors_.emplace(zero.index, constructor_info{nat_, {}, {}, std::nullopt});
    constructors_.emplace(succ.index, constructor_info{nat_, {std::nullopt}, {}, std::nullopt});
    primitive("Z", builtin::Z, std::nullopt);
    boolean_ = primitive("Bool", builtin::boolean, std::nullopt);
    auto false_ctor = primitive("False", builtin::false_, boolean_);
    auto true_ctor = primitive("True", builtin::true_, boolean_);
    families_.emplace(boolean_.index, family_info{0, {}, {false_ctor, true_ctor}, {}, {}});
    constructors_.emplace(false_ctor.index, constructor_info{boolean_, {}, {}, std::nullopt});
    constructors_.emplace(true_ctor.index, constructor_info{boolean_, {}, {}, std::nullopt});
    auto equality = primitive("Eq", builtin::equality, std::nullopt);
    auto refl = primitive("refl", builtin::refl, equality);
    families_.emplace(equality.index, family_info{2, {std::nullopt}, {refl}, {}, {}});
    constructors_.emplace(refl.index, constructor_info{equality, {}, {}, std::nullopt});
    primitive("cong", builtin::congruence, std::nullopt);
  }

  luca::ir::core_module build() {
    for (const auto& decl : source_.dcls) {
      std::visit(luca::detail::cases{[&](const ast::inductive_dcl& d) { add_inductive(d); },
                                     [&](const ast::function_dcl& d) {
                                       add_definition(d.name, d.parameters, d.result_type, d.decreases, d.body,
                                                      definition_role::function, d.loc);
                                     },
                                     [&](const ast::theorem_dcl& d) {
                                       add_definition(d.name, d.parameters, d.proposition, d.decreases, d.body,
                                                      definition_role::theorem, d.loc);
                                     },
                                     [&](const ast::test_dcl& d) { add_test(d); }},
                 decl);
    }
    infer_motives();
    elaborate_numbers();
    return std::move(result_);
  }

 private:
  [[noreturn]] void fail(source_range loc, std::string message) const { throw ir_error{loc, message}; }

  std::string name(const ast::identifier& id) const { return std::string(ast::source_text(source_, id.loc)); }

  global_id primitive(std::string spelling, builtin value, std::optional<global_id> family) {
    global_id id{result_.globals_.size()};
    globals_.emplace(spelling, id);
    result_.globals_.push_back(global{std::move(spelling), global_kind::builtin, value, family, std::nullopt});
    return id;
  }

  global_id reserve(const ast::identifier& source, global_kind kind, std::optional<global_id> family) {
    auto spelling = name(source);
    if (globals_.contains(spelling)) fail(source.loc, "duplicate global name '" + spelling + "'");
    if (scheme_names_.contains(spelling))
      fail(source.loc, "global name '" + spelling + "' is reserved for an inductive scheme");
    global_id id{result_.globals_.size()};
    result_.globals_.push_back(global{std::move(spelling), kind, std::nullopt, family, source.loc});
    return id;
  }

  void expose(global_id id) { globals_.emplace(result_.get(id).name, id); }

  local_id bind(std::string spelling, std::optional<term_id> type, std::optional<source_range> loc,
                binding_visibility visibility) {
    local_id id{result_.locals_.size()};
    result_.locals_.push_back(local{std::move(spelling), type, loc});
    if (visibility == binding_visibility::visible) scope_.emplace_back(result_.get(id).name, id);
    return id;
  }

  local_id bind(const ast::identifier& id, std::optional<term_id> type) {
    return bind(name(id), type, id.loc, binding_visibility::visible);
  }

  std::vector<local_id> bindings(const std::vector<ast::binder>& parameters) {
    std::flat_set<std::string> seen;
    std::vector<local_id> result;
    for (const auto& parameter : parameters) {
      auto spelling = name(parameter.name);
      if (!seen.insert(spelling).second) fail(parameter.name.loc, "duplicate binder '" + spelling + "'");
      auto type = expression(parameter.type);
      result.push_back(bind(parameter.name, type));
    }
    return result;
  }

  term_id add(source_range loc, term_value value) {
    term_id id{result_.terms_.size()};
    result_.terms_.push_back(term{loc, std::nullopt, std::move(value)});
    return id;
  }

  term_id global_term(global_id id, source_range loc) { return add(loc, global_ref{id, std::nullopt}); }
  term_id local_term(local_id id, source_range loc) { return add(loc, local_ref{id}); }

  global_id find_global(const ast::identifier& identifier) const {
    auto spelling = name(identifier);
    auto it = globals_.find(spelling);
    if (it == globals_.end()) fail(identifier.loc, "unbound name '" + spelling + "'");
    return it->second;
  }

  term_id reference(const ast::identifier& identifier, source_range loc) {
    auto spelling = name(identifier);
    for (auto it = scope_.rbegin(); it != scope_.rend(); ++it)
      if (it->first == spelling) return local_term(it->second, loc);
    auto id = find_global(identifier);
    if (self_ && id == *self_ && !allow_recursion_)
      fail(identifier.loc, "recursive reference requires a decreases parameter");
    return global_term(id, loc);
  }

  term_id expression(const ast::expr& expr) {
    luca::detail::nesting_guard<max_ir_nesting> guard{depth_, nesting_error(expr.loc)};
    return std::visit(
        luca::detail::cases{
            [&](const ast::name_expr& e) { return reference(e.name, expr.loc); },
            [&](const ast::integer_expr&) {
              return add(expr.loc, literal{std::string(ast::source_text(source_, expr.loc)), std::nullopt});
            },
            [&](const ast::sort_expr& e) {
              if (e.value == ast::sort::prop) return add(expr.loc, sort{sort_kind::prop, std::nullopt});
              return add(expr.loc, sort{sort_kind::type,
                                        universe_level{{universe_atom{universe_meta{result_.universe_metas_++}}}}});
            },
            [&](const ast::parenthesized_expr& e) { return expression(e.inner); },
            [&](const ast::application_expr& e) {
              auto function = expression(e.callee);
              std::vector<term_id> args;
              for (const auto& arg : e.arguments) args.push_back(expression(arg.get()));
              return add(expr.loc, application{function, std::move(args)});
            },
            [&](const ast::unary_expr& e) {
              auto operand = expression(e.operand);
              auto op = e.op == token_kind::plus ? arithmetic_op::positive : arithmetic_op::negative;
              return add(expr.loc, arithmetic{op, {operand}, std::nullopt});
            },
            [&](const ast::binary_expr& e) {
              auto left = expression(e.left);
              auto right = expression(e.right);
              arithmetic_op op;
              switch (e.op) {
                case token_kind::plus:
                  op = arithmetic_op::add;
                  break;
                case token_kind::minus:
                  op = arithmetic_op::subtract;
                  break;
                case token_kind::star:
                  op = arithmetic_op::multiply;
                  break;
                case token_kind::slash:
                  op = arithmetic_op::divide;
                  break;
                case token_kind::percent:
                  op = arithmetic_op::remainder;
                  break;
                default:
                  fail(expr.loc, "unsupported arithmetic operator");
              }
              return add(expr.loc, arithmetic{op, {left, right}, std::nullopt});
            },
            [&](const ast::arrow_expr& e) {
              auto domain = expression(e.domain);
              auto parameter = bind("", domain, std::nullopt, binding_visibility::hidden);
              auto body = expression(e.codomain);
              return add(expr.loc, product{parameter, body});
            },
            [&](const ast::dependent_arrow_expr& e) {
              auto type = expression(e.parameter.type);
              auto size = scope_.size();
              auto parameter = bind(e.parameter.name, type);
              auto body = expression(e.codomain);
              scope_.resize(size);
              return add(expr.loc, product{parameter, body});
            },
            [&](const ast::function_expr& e) {
              auto size = scope_.size();
              auto params = bindings(e.parameters);
              auto body = expression(e.body);
              scope_.resize(size);
              for (auto it = params.rbegin(); it != params.rend(); ++it) body = add(expr.loc, lambda{*it, body});
              return body;
            },
            [&](const ast::let_expr& e) {
              auto type = expression(e.binding.type);
              auto value = expression(e.value);
              auto size = scope_.size();
              auto binding = bind(e.binding.name, type);
              auto body = expression(e.body);
              scope_.resize(size);
              return add(expr.loc, let{binding, value, body});
            },
            [&](const ast::match_expr& e) { return match(e, expr.loc); }},
        expr.value);
  }

  std::optional<family_application> family_of_type(term_id type) const {
    std::vector<std::vector<term_id>> groups;
    while (const auto* app = std::get_if<application>(&result_.get(type).value)) {
      groups.push_back(app->arguments);
      type = app->function;
    }
    const auto* head = std::get_if<global_ref>(&result_.get(type).value);
    if (!head) return std::nullopt;
    auto it = families_.find(head->id.index);
    if (it == families_.end()) return std::nullopt;
    std::vector<term_id> args;
    for (auto group = groups.rbegin(); group != groups.rend(); ++group)
      args.insert(args.end(), group->begin(), group->end());
    auto parameters = it->second.parameter_count;
    if (args.size() != parameters + it->second.index_types.size()) return std::nullopt;
    return family_application{
        head->id, {args.begin(), args.begin() + parameters}, {args.begin() + parameters, args.end()}};
  }

  using substitutions = std::flat_map<std::size_t, term_id>;

  bool can_instantiate(term_id id, const substitutions& replacements, unbound_locals locals) const {
    return std::visit(luca::detail::cases{
                          [&](const local_ref& ref) {
                            return locals == unbound_locals::preserve || replacements.contains(ref.id.index);
                          },
                          [](const global_ref&) { return true; },
                          [](const sort& s) { return s.kind == sort_kind::prop; }, [](const literal&) { return true; },
                          [&](const application& app) {
                            if (!can_instantiate(app.function, replacements, locals)) return false;
                            return std::all_of(app.arguments.begin(), app.arguments.end(),
                                               [&](term_id arg) { return can_instantiate(arg, replacements, locals); });
                          },
                          [&](const arithmetic& op) {
                            return std::all_of(op.operands.begin(), op.operands.end(),
                                               [&](term_id arg) { return can_instantiate(arg, replacements, locals); });
                          },
                          [](const auto&) { return false; }},
                      result_.get(id).value);
  }

  term_id instantiate(term_id id, const substitutions& replacements) {
    auto node = result_.get(id);
    if (auto* ref = std::get_if<local_ref>(&node.value)) {
      auto it = replacements.find(ref->id.index);
      return it == replacements.end() ? id : it->second;
    }
    if (std::holds_alternative<global_ref>(node.value) || std::holds_alternative<literal>(node.value))
      return add(node.loc, std::move(node.value));
    if (auto* app = std::get_if<application>(&node.value)) {
      app->function = instantiate(app->function, replacements);
      for (auto& arg : app->arguments) arg = instantiate(arg, replacements);
      return add(node.loc, std::move(node.value));
    }
    if (auto* op = std::get_if<arithmetic>(&node.value)) {
      for (auto& arg : op->operands) arg = instantiate(arg, replacements);
      return add(node.loc, std::move(node.value));
    }
    return id;
  }

  std::optional<term_id> instantiated_type(std::optional<term_id> type, const substitutions& replacements) {
    if (!type || !can_instantiate(*type, replacements, unbound_locals::reject)) return std::nullopt;
    return instantiate(*type, replacements);
  }

  substitutions family_substitutions(const family_info& info, const std::optional<family_application>& known) const {
    substitutions replacements;
    if (known)
      for (std::size_t i = 0; i < info.parameters.size(); ++i)
        replacements.emplace(info.parameters[i].index, known->parameters[i]);
    return replacements;
  }

  std::optional<family_application> known_family(term_id scrutinee) {
    if (const auto* ref = std::get_if<local_ref>(&result_.get(scrutinee).value)) {
      auto type = result_.get(ref->id).type;
      return type ? family_of_type(*type) : std::nullopt;
    }
    std::vector<std::vector<term_id>> groups;
    auto function = scrutinee;
    while (const auto* app = std::get_if<application>(&result_.get(function).value)) {
      groups.push_back(app->arguments);
      function = app->function;
    }
    const auto* ref = std::get_if<global_ref>(&result_.get(function).value);
    if (!ref) return std::nullopt;
    auto id = ref->id;
    std::vector<term_id> args;
    for (auto group = groups.rbegin(); group != groups.rend(); ++group)
      args.insert(args.end(), group->begin(), group->end());
    auto primitive = result_.get(id).primitive;
    if ((primitive == builtin::false_ || primitive == builtin::true_) && args.empty())
      return family_application{boolean_, {}, {}};
    if ((primitive == builtin::zero && args.empty()) || (primitive == builtin::succ && args.size() == 1))
      return family_application{nat_, {}, {}};
    substitutions replacements;
    std::optional<term_id> result_type;
    if (auto it = definition_indices_.find(id.index); it != definition_indices_.end()) {
      const auto& def = std::get<definition>(result_.declarations_[it->second]);
      if (args.size() != def.parameters.size()) return std::nullopt;
      for (std::size_t i = 0; i < args.size(); ++i) replacements.emplace(def.parameters[i].index, args[i]);
      result_type = def.result_type;
    } else if (auto it = constructors_.find(id.index); it != constructors_.end() && it->second.result_type) {
      const auto& ctor = it->second;
      const auto& family = families_.at(ctor.family.index);
      if (args.size() != family.parameters.size() + ctor.fields.size()) return std::nullopt;
      for (std::size_t i = 0; i < family.parameters.size(); ++i)
        replacements.emplace(family.parameters[i].index, args[i]);
      for (std::size_t i = 0; i < ctor.fields.size(); ++i)
        replacements.emplace(ctor.fields[i].index, args[family.parameters.size() + i]);
      result_type = ctor.result_type;
    }
    auto type = instantiated_type(result_type, replacements);
    return type ? family_of_type(*type) : std::nullopt;
  }

  term_id match(const ast::match_expr& e, source_range loc) {
    auto scrutinee = expression(e.scrutinee);
    auto known = known_family(scrutinee);
    std::optional<global_id> family = known ? std::optional{known->family} : std::nullopt;
    if (e.in) {
      auto id = find_global(e.in->family);
      if (!families_.contains(id.index)) fail(e.in->family.loc, "match family is not an inductive");
      if (family && *family != id) fail(e.in->family.loc, "match family differs from scrutinee type");
      family = id;
    }
    std::flat_set<std::size_t> seen;
    std::vector<global_id> ctors;
    for (const auto& branch : e.branches) {
      auto id = find_global(branch.ctor);
      auto it = constructors_.find(id.index);
      if (it == constructors_.end()) fail(branch.ctor.loc, "match branch is not a constructor");
      if (family && *family != it->second.family) fail(branch.ctor.loc, "match branches have different families");
      family = it->second.family;
      if (!seen.insert(id.index).second) fail(branch.ctor.loc, "duplicate match branch");
      if (branch.parameters.size() != it->second.field_types.size()) fail(branch.loc, "wrong number of branch fields");
      ctors.push_back(id);
    }
    if (!family) fail(loc, "unsupported: cannot determine the family of an empty match");
    if (open_family_ && *family == *open_family_)
      fail(loc, "unsupported: match on an inductive while it is being declared");
    const auto& info = families_.at(family->index);
    if (seen.size() != info.constructors.size()) fail(loc, "unsupported: non-exhaustive match");
    if (e.in && e.in->indices.size() != info.index_types.size()) fail(e.in->loc, "wrong number of match indices");

    auto size = scope_.size();
    std::flat_set<std::string> motive_names;
    local_id subject =
        e.as_name ? bind(*e.as_name, std::nullopt) : bind("", std::nullopt, std::nullopt, binding_visibility::hidden);
    if (e.as_name) motive_names.insert(name(*e.as_name));
    std::vector<local_id> indices;
    auto index_substitutions = family_substitutions(info, known);
    for (std::size_t i = 0; i < info.index_types.size(); ++i) {
      auto type = instantiated_type(info.index_types[i], index_substitutions);
      if (e.in) {
        const auto& index = e.in->indices[i];
        auto spelling = name(index);
        if (!motive_names.insert(spelling).second) fail(index.loc, "duplicate motive binder '" + spelling + "'");
        indices.push_back(bind(index, type));
      } else {
        indices.push_back(bind("", type, std::nullopt, binding_visibility::hidden));
      }
      if (i < info.indices.size()) index_substitutions.emplace(info.indices[i].index, local_term(indices.back(), loc));
    }
    if (known) {
      auto family_term = global_term(*family, loc);
      auto args = known->parameters;
      for (auto index : indices) args.push_back(local_term(index, loc));
      result_.locals_[subject.index].type =
          args.empty() ? family_term : add(loc, application{family_term, std::move(args)});
    }
    std::optional<term_id> return_type;
    if (e.return_type) return_type = expression(e.return_type->get());
    scope_.resize(size);

    std::vector<branch> branches;
    for (std::size_t i = 0; i < e.branches.size(); ++i) {
      const auto& source_branch = e.branches[i];
      std::flat_set<std::string> field_names;
      std::vector<local_id> fields;
      auto field_substitutions = family_substitutions(info, known);
      const auto& ctor = constructors_.at(ctors[i].index);
      for (std::size_t field_index = 0; field_index < source_branch.parameters.size(); ++field_index) {
        const auto& field = source_branch.parameters[field_index];
        auto spelling = name(field);
        if (!field_names.insert(spelling).second) fail(field.loc, "duplicate branch binder '" + spelling + "'");
        auto type = instantiated_type(ctor.field_types[field_index], field_substitutions);
        if (!type && result_.get(ctors[i]).primitive == builtin::succ) type = global_term(nat_, field.loc);
        fields.push_back(bind(field, type));
        if (field_index < ctor.fields.size())
          field_substitutions.emplace(ctor.fields[field_index].index, local_term(fields.back(), field.loc));
      }
      auto body = expression(source_branch.body);
      scope_.resize(size);
      branches.push_back(branch{ctors[i], std::move(fields), body, source_branch.loc});
    }
    std::optional<std::vector<term_id>> parameters;
    std::optional<std::vector<term_id>> scrutinee_indices;
    if (known) {
      parameters = std::move(known->parameters);
      scrutinee_indices = std::move(known->indices);
    }
    return add(loc, case_expr{*family, scrutinee, std::move(parameters), std::move(scrutinee_indices),
                              motive{e.return_type ? motive_origin::explicit_motive : motive_origin::unresolved,
                                     std::move(indices), subject, return_type},
                              std::move(branches)});
  }

  void add_inductive(const ast::inductive_dcl& d) {
    auto id = reserve(d.name, global_kind::inductive, std::nullopt);
    const auto& spelling = result_.get(id).name;
    for (auto suffix : scheme_suffixes) {
      auto scheme = spelling + std::string(suffix);
      if (globals_.contains(scheme))
        fail(d.name.loc, "inductive scheme '" + scheme + "' conflicts with an existing global");
      scheme_names_.insert(std::move(scheme));
    }
    auto size = scope_.size();
    auto params = bindings(d.parameters);
    auto signature = expression(d.type);
    std::vector<local_id> indices;
    auto result_sort = signature;
    while (const auto* pi = std::get_if<product>(&result_.get(result_sort).value)) {
      indices.push_back(pi->parameter);
      result_sort = pi->body;
    }
    if (!std::holds_alternative<sort>(result_.get(result_sort).value))
      fail(d.type.loc, "unsupported: inductive signature must end in a sort");
    expose(id);
    open_family_ = id;
    std::vector<std::optional<term_id>> index_types;
    for (auto index : indices) {
      auto type = *result_.get(index).type;
      index_types.push_back(type);
    }
    families_.emplace(id.index, family_info{params.size(), std::move(index_types), {}, params, indices});
    std::vector<ctor> ctors;
    for (const auto& c : d.ctors) {
      auto cid = reserve(c.name, global_kind::ctor, id);
      auto parameter_scope = scope_.size();
      auto fields = bindings(c.parameters);
      term_id result_type;
      if (c.type) {
        result_type = expression(c.type->get());
      } else {
        if (!indices.empty()) fail(c.loc, "indexed constructor requires an explicit result type");
        auto family_term = global_term(id, c.loc);
        if (params.empty()) {
          result_type = family_term;
        } else {
          std::vector<term_id> args;
          for (auto param : params) args.push_back(local_term(param, c.loc));
          result_type = add(c.loc, application{family_term, std::move(args)});
        }
      }
      scope_.resize(parameter_scope);
      expose(cid);
      std::vector<std::optional<term_id>> field_types;
      for (auto field : fields) {
        auto type = *result_.get(field).type;
        field_types.push_back(type);
      }
      constructors_.emplace(cid.index, constructor_info{id, std::move(field_types), fields, result_type});
      families_.at(id.index).constructors.push_back(cid);
      ctors.push_back(ctor{cid, std::move(fields), result_type, c.loc});
    }
    open_family_.reset();
    scope_.resize(size);
    result_.declarations_.push_back(
        inductive{id, std::nullopt, std::move(params), std::move(indices), result_sort, std::move(ctors), d.loc});
  }

  void add_definition(const ast::identifier& source_name, const std::vector<ast::binder>& source_params,
                      const ast::expr& source_type, const std::optional<ast::identifier>& source_decreases,
                      const ast::expr& source_body, definition_role role, source_range loc) {
    auto id = reserve(source_name, global_kind::definition, std::nullopt);
    auto size = scope_.size();
    auto params = bindings(source_params);
    auto result_type = expression(source_type);
    std::optional<local_id> decreases;
    if (source_decreases) {
      auto spelling = name(*source_decreases);
      for (auto param : params)
        if (result_.get(param).name == spelling) decreases = param;
      if (!decreases) fail(source_decreases->loc, "decreases must name a definition parameter");
    }
    expose(id);
    self_ = id;
    allow_recursion_ = decreases.has_value();
    auto body = expression(source_body);
    self_.reset();
    scope_.resize(size);
    result_.declarations_.push_back(definition{id, std::nullopt, role, std::move(params), result_type, body, decreases,
                                               transparency::transparent, loc});
    definition_indices_[id.index] = result_.declarations_.size() - 1;
  }

  void add_test(const ast::test_dcl& d) {
    auto id = reserve(d.name, global_kind::definition, std::nullopt);
    auto type = global_term(boolean_, d.loc);
    expose(id);
    self_ = id;
    allow_recursion_ = false;
    auto body = expression(d.body);
    self_.reset();
    result_.declarations_.push_back(definition{
        id, std::nullopt, definition_role::test, {}, type, body, std::nullopt, transparency::transparent, d.loc});
    definition_indices_[id.index] = result_.declarations_.size() - 1;
  }

  void infer_motive(term_id id, std::optional<term_id> expected) {
    auto node = result_.get(id);
    luca::detail::nesting_guard<max_ir_nesting> guard{motive_depth_, nesting_error(node.loc)};
    if (auto* match = std::get_if<case_expr>(&node.value)) {
      if (!match->return_motive.result && expected && match->scrutinee_indices) {
        substitutions replacements;
        std::flat_set<std::size_t> abstracted;
        bool supported = true;
        for (std::size_t i = 0; i < match->scrutinee_indices->size(); ++i) {
          const auto* index = std::get_if<local_ref>(&result_.get((*match->scrutinee_indices)[i]).value);
          if (!index || !abstracted.insert(index->id.index).second) {
            supported = false;
            break;
          }
          auto key = index->id.index;
          replacements.emplace(key, local_term(match->return_motive.indices[i], node.loc));
        }
        const auto* subject = std::get_if<local_ref>(&result_.get(match->scrutinee).value);
        if (subject) {
          auto key = subject->id.index;
          if (!abstracted.insert(key).second)
            supported = false;
          else
            replacements.emplace(key, local_term(match->return_motive.subject, node.loc));
        }
        if (supported && can_instantiate(*expected, replacements, unbound_locals::preserve)) {
          auto result = instantiate(*expected, replacements);
          auto& motive = std::get<case_expr>(result_.terms_[id.index].value).return_motive;
          motive.origin = motive_origin::inferred;
          motive.result = result;
          match->return_motive = motive;
        }
      }
      infer_motive(match->scrutinee, std::nullopt);
      std::optional<term_id> branch_expected;
      if (match->return_motive.result) {
        infer_motive(*match->return_motive.result, std::nullopt);
        if (std::holds_alternative<global_ref>(result_.get(*match->return_motive.result).value))
          branch_expected = match->return_motive.result;
      }
      for (const auto& branch : match->branches) infer_motive(branch.body, branch_expected);
    } else if (auto* binding = std::get_if<let>(&node.value)) {
      auto type = result_.get(binding->binding).type;
      if (type) infer_motive(*type, std::nullopt);
      infer_motive(binding->value, type);
      infer_motive(binding->body, expected);
    } else if (auto* fun = std::get_if<lambda>(&node.value)) {
      auto type = result_.get(fun->parameter).type;
      if (type) infer_motive(*type, std::nullopt);
      std::optional<term_id> body_expected;
      if (expected) {
        if (const auto* product = std::get_if<ir::product>(&result_.get(*expected).value)) {
          auto parameter = product->parameter;
          auto body = product->body;
          substitutions replacements{{parameter.index, local_term(fun->parameter, node.loc)}};
          if (can_instantiate(body, replacements, unbound_locals::preserve))
            body_expected = instantiate(body, replacements);
        }
      }
      infer_motive(fun->body, body_expected);
    } else if (auto* pi = std::get_if<product>(&node.value)) {
      if (auto type = result_.get(pi->parameter).type) infer_motive(*type, std::nullopt);
      infer_motive(pi->body, std::nullopt);
    } else if (auto* app = std::get_if<application>(&node.value)) {
      infer_motive(app->function, std::nullopt);
      for (auto arg : app->arguments) infer_motive(arg, std::nullopt);
    } else if (auto* op = std::get_if<arithmetic>(&node.value)) {
      for (auto operand : op->operands) infer_motive(operand, std::nullopt);
    }
  }

  void infer_motives() {
    for (const auto& declaration : result_.declarations_)
      if (const auto* def = std::get_if<definition>(&declaration)) infer_motive(def->body, def->result_type);
  }

  std::optional<numeric_type> numeric_type_of(term_id id) const {
    const auto* ref = std::get_if<global_ref>(&result_.get(id).value);
    if (!ref) return std::nullopt;
    auto primitive = result_.get(ref->id).primitive;
    if (primitive == builtin::nat) return numeric_type::nat;
    if (primitive == builtin::Z) return numeric_type::Z;
    return std::nullopt;
  }

  std::optional<numeric_type> numeric_hint(term_id id) const {
    const auto& node = result_.get(id);
    luca::detail::nesting_guard<max_ir_nesting> guard{numeric_hint_depth_, nesting_error(node.loc)};
    return std::visit(
        luca::detail::cases{[&](const literal& x) { return x.type; },
                            [&](const local_ref& x) -> std::optional<numeric_type> {
                              auto type = result_.get(x.id).type;
                              return type ? numeric_type_of(*type) : std::nullopt;
                            },
                            [&](const global_ref& x) -> std::optional<numeric_type> {
                              return result_.get(x.id).primitive == builtin::zero ? std::optional{numeric_type::nat}
                                                                                  : std::nullopt;
                            },
                            [&](const arithmetic& x) -> std::optional<numeric_type> {
                              if (x.op == arithmetic_op::negative) return numeric_type::Z;
                              if (x.type) return x.type;
                              std::optional<numeric_type> hint;
                              for (auto operand : x.operands) {
                                auto next = numeric_hint(operand);
                                if (hint && next && hint != next)
                                  fail(node.loc, "numeric operands require the same type");
                                if (next) hint = next;
                              }
                              return hint;
                            },
                            [&](const application& x) -> std::optional<numeric_type> {
                              const auto* callee = std::get_if<global_ref>(&result_.get(x.function).value);
                              if (!callee) return std::nullopt;
                              if (result_.get(callee->id).primitive == builtin::succ && x.arguments.size() == 1)
                                return numeric_type::nat;
                              auto it = definition_indices_.find(callee->id.index);
                              if (it == definition_indices_.end()) return std::nullopt;
                              const auto& def = std::get<definition>(result_.declarations_[it->second]);
                              return x.arguments.size() == def.parameters.size() ? numeric_type_of(def.result_type)
                                                                                 : std::nullopt;
                            },
                            [](const auto&) -> std::optional<numeric_type> { return std::nullopt; }},
        node.value);
  }

  void constrain_number(term_id id, std::optional<numeric_type> expected) {
    auto& node = result_.terms_.at(id.index);
    luca::detail::nesting_guard<max_ir_nesting> guard{numeric_depth_, nesting_error(node.loc)};
    if (auto* number = std::get_if<literal>(&node.value)) {
      if (expected && number->type && expected != number->type) fail(node.loc, "numeric literal has conflicting types");
      if (expected) number->type = expected;
    } else if (auto* operation = std::get_if<arithmetic>(&node.value)) {
      auto type = numeric_hint(id);
      if (expected && type && expected != type) fail(node.loc, "numeric expression has conflicting types");
      if (expected) type = expected;
      operation->type = type;
      for (auto operand : operation->operands) {
        auto hint = numeric_hint(operand);
        if (type && hint && type != hint) fail(result_.get(operand).loc, "numeric operand has a conflicting type");
        constrain_number(operand, type);
      }
    } else if (auto* app = std::get_if<application>(&node.value)) {
      constrain_number(app->function, std::nullopt);
      std::vector<std::optional<numeric_type>> arguments(app->arguments.size());
      if (const auto* callee = std::get_if<global_ref>(&result_.get(app->function).value)) {
        auto primitive = result_.get(callee->id).primitive;
        if ((primitive == builtin::equality || primitive == builtin::refl) && !app->arguments.empty()) {
          auto type = numeric_type_of(app->arguments[0]);
          for (std::size_t i = 1; i < arguments.size(); ++i) arguments[i] = type;
        } else if (primitive == builtin::succ && arguments.size() == 1) {
          arguments[0] = numeric_type::nat;
        } else if (auto it = definition_indices_.find(callee->id.index); it != definition_indices_.end()) {
          const auto& def = std::get<definition>(result_.declarations_[it->second]);
          for (std::size_t i = 0; i < std::min(arguments.size(), def.parameters.size()); ++i)
            arguments[i] = numeric_type_of(*result_.get(def.parameters[i]).type);
        }
      }
      for (std::size_t i = 0; i < app->arguments.size(); ++i) constrain_number(app->arguments[i], arguments[i]);
    } else if (auto* pi = std::get_if<product>(&node.value)) {
      constrain_number(*result_.get(pi->parameter).type, std::nullopt);
      constrain_number(pi->body, std::nullopt);
    } else if (auto* fun = std::get_if<lambda>(&node.value)) {
      constrain_number(*result_.get(fun->parameter).type, std::nullopt);
      constrain_number(fun->body, std::nullopt);
    } else if (auto* binding = std::get_if<let>(&node.value)) {
      auto type = *result_.get(binding->binding).type;
      constrain_number(type, std::nullopt);
      constrain_number(binding->value, numeric_type_of(type));
      constrain_number(binding->body, expected);
    } else if (auto* match = std::get_if<case_expr>(&node.value)) {
      constrain_number(match->scrutinee, std::nullopt);
      for (auto index : match->return_motive.indices)
        if (auto type = result_.get(index).type) constrain_number(*type, std::nullopt);
      if (auto type = result_.get(match->return_motive.subject).type) constrain_number(*type, std::nullopt);
      std::optional<numeric_type> branch_type;
      if (match->return_motive.result) {
        constrain_number(*match->return_motive.result, std::nullopt);
        branch_type = numeric_type_of(*match->return_motive.result);
      }
      for (const auto& branch : match->branches) {
        for (auto field : branch.fields)
          if (auto type = result_.get(field).type) constrain_number(*type, std::nullopt);
        constrain_number(branch.body, branch_type);
      }
    }
  }

  void elaborate_numbers() {
    for (std::size_t i = 0; i < result_.declarations_.size(); ++i)
      if (const auto* def = std::get_if<definition>(&result_.declarations_[i])) definition_indices_[def->id.index] = i;
    for (const auto& declaration : result_.declarations_) {
      std::visit(luca::detail::cases{[&](const inductive& d) {
                                       for (auto parameter : d.parameters)
                                         constrain_number(*result_.get(parameter).type, std::nullopt);
                                       for (auto index : d.indices)
                                         constrain_number(*result_.get(index).type, std::nullopt);
                                       constrain_number(d.result_sort, std::nullopt);
                                       for (const auto& ctor : d.constructors) {
                                         for (auto field : ctor.fields)
                                           constrain_number(*result_.get(field).type, std::nullopt);
                                         constrain_number(ctor.result_type, std::nullopt);
                                       }
                                     },
                                     [&](const definition& d) {
                                       for (auto parameter : d.parameters)
                                         constrain_number(*result_.get(parameter).type, std::nullopt);
                                       constrain_number(d.result_type, std::nullopt);
                                       constrain_number(d.body, numeric_type_of(d.result_type));
                                     }},
                 declaration);
    }
  }

  const ast::program& source_;
  luca::ir::core_module result_;
  std::flat_map<std::string, global_id> globals_;
  std::flat_set<std::string> scheme_names_;
  std::flat_map<std::size_t, family_info> families_;
  std::flat_map<std::size_t, constructor_info> constructors_;
  std::flat_map<std::size_t, std::size_t> definition_indices_;
  std::vector<std::pair<std::string, local_id>> scope_;
  global_id nat_{};
  global_id boolean_{};
  std::optional<global_id> self_;
  std::optional<global_id> open_family_;
  bool allow_recursion_ = false;
  std::size_t depth_ = 0;
  std::size_t motive_depth_ = 0;
  std::size_t numeric_depth_ = 0;
  mutable std::size_t numeric_hint_depth_ = 0;
};

}  // namespace detail

luca::ir::core_module lower(const ast::program& program) { return detail::builder{program}.build(); }

}  // namespace luca::ir
