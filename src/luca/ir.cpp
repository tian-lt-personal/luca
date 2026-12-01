#include "ir.hpp"

#include <stdexcept>
#include <type_traits>
#include <utility>

#include "mp.hpp"

namespace ir {
term_id arena::add(term expr) {
  term_id id{terms_.size()};
  terms_.push_back(std::move(expr));
  return id;
}
binding_id arena::add(binding b) {
  binding_id id{bindings_.size()};
  bindings_.push_back(std::move(b));
  return id;
}

namespace {
template <class V, class T>
using maybe_const = std::conditional_t<std::is_const_v<V>, const T, T>;

template <class V, class F>
void children(V& value, F&& f) {
  auto jump_args = [&f](maybe_const<V, jump>& j) {
    for (auto& arg : j.args) f(arg);
  };
  std::visit(overloaded{
                 [](maybe_const<V, li_int>&) {},
                 [](maybe_const<V, li_bool>&) {},
                 [](maybe_const<V, var>&) {},
                 [&f](maybe_const<V, abst>& x) { f(x.body); },
                 [&f](maybe_const<V, appl>& x) {
                   f(x.func);
                   f(x.arg);
                 },
                 [&f](maybe_const<V, abst_chain>& x) { f(x.body); },
                 [&f](maybe_const<V, appl_chain>& x) {
                   f(x.func);
                   for (auto& arg : x.args) f(arg);
                 },
                 [&f](maybe_const<V, let_expr>& x) {
                   f(x.bound);
                   f(x.body);
                 },
                 [&f](maybe_const<V, unary>& x) { f(x.operand); },
                 [&f](maybe_const<V, binop>& x) {
                   f(x.left);
                   f(x.right);
                 },
                 [&f](maybe_const<V, ifexpr>& x) {
                   f(x.cond);
                   f(x.then);
                   f(x.els);
                 },
                 [&f, &jump_args](maybe_const<V, region>& r) {
                   for (auto& arg : r.entry_args) f(arg);
                   for (auto& b : r.blocks) {
                     for (auto& d : b.definitions) f(d.value);
                     std::visit(overloaded{
                                    [&jump_args](maybe_const<V, jump>& j) { jump_args(j); },
                                    [&f, &jump_args](maybe_const<V, branch>& b) {
                                      f(b.cond);
                                      jump_args(b.then_jump);
                                      jump_args(b.else_jump);
                                    },
                                    [&f](maybe_const<V, yield>& y) { f(y.value); },
                                },
                                b.end);
                   }
                 },
             },
             value);
}
}  // namespace

bool is_acyclic(const region& r) {
  if (r.entry.index >= r.blocks.size()) return false;
  enum class color { white, gray, black };
  std::vector<color> state(r.blocks.size(), color::white);
  auto visit = [&](this auto&& visit, block_id id) -> bool {
    if (id.index >= r.blocks.size() || state[id.index] == color::gray) return false;
    if (state[id.index] == color::black) return true;
    state[id.index] = color::gray;
    bool ok = std::visit(overloaded{
                             [&](const jump& j) { return visit(j.target); },
                             [&](const branch& b) { return visit(b.then_jump.target) && visit(b.else_jump.target); },
                             [](const yield&) { return true; },
                         },
                         r.blocks[id.index].end);
    state[id.index] = color::black;
    return ok;
  };
  for (std::size_t i = 0; i < r.blocks.size(); ++i)
    if (!visit({i})) return false;
  return true;
}

void traverse(const arena& nodes, term_id root, const std::function<void(term_id, const term&)>& visitor) {
  const auto& expr = nodes.get(root);
  visitor(root, expr);
  children(expr.value, [&](term_id child) { traverse(nodes, child, visitor); });
}

term_id rewrite(arena& nodes, term_id root, const std::function<term_id(arena&, term_id)>& transform) {
  const auto type = nodes.get(root).type;
  std::vector<term_id> rewritten_children;
  children(nodes.get(root).value, [&](term_id child) { rewritten_children.push_back(child); });
  bool changed = false;
  for (auto& child : rewritten_children) {
    auto rewritten_child = rewrite(nodes, child, transform);
    changed |= rewritten_child != child;
    child = rewritten_child;
  }
  auto rewritten = root;
  if (changed) {
    auto expr = nodes.get(root);
    std::size_t i = 0;
    children(expr.value, [&](term_id& child) { child = rewritten_children[i++]; });
    rewritten = nodes.add(std::move(expr));
  }
  auto result = transform(nodes, rewritten);
  if (nodes.get(result).type != type) throw std::invalid_argument{"IR rewrite changed expression type"};
  return result;
}

term_id group_currying(arena& nodes, term_id root) {
  return rewrite(nodes, root, [](arena& nodes, term_id id) {
    auto expr = nodes.get(id);
    std::vector<binding_id> parameters;
    term_id body;
    if (auto* x = std::get_if<abst>(&expr.value)) {
      parameters.push_back(x->param);
      body = x->body;
    } else if (auto* x = std::get_if<abst_chain>(&expr.value)) {
      parameters = x->params;
      body = x->body;
    } else {
      std::vector<term_id> arguments;
      term_id function;
      if (auto* x = std::get_if<appl>(&expr.value)) {
        function = x->func;
        arguments.push_back(x->arg);
      } else if (auto* x = std::get_if<appl_chain>(&expr.value)) {
        function = x->func;
        arguments = x->args;
      } else {
        return id;
      }
      const auto& inner = nodes.get(function).value;
      if (auto* x = std::get_if<appl>(&inner)) {
        arguments.insert(arguments.begin(), x->arg);
        function = x->func;
      } else if (auto* x = std::get_if<appl_chain>(&inner)) {
        arguments.insert(arguments.begin(), x->args.begin(), x->args.end());
        function = x->func;
      } else {
        return id;
      }
      expr.value = appl_chain{function, std::move(arguments)};
      return nodes.add(std::move(expr));
    }
    const auto& inner = nodes.get(body).value;
    if (auto* x = std::get_if<abst>(&inner)) {
      parameters.push_back(x->param);
      body = x->body;
    } else if (auto* x = std::get_if<abst_chain>(&inner)) {
      parameters.insert(parameters.end(), x->params.begin(), x->params.end());
      body = x->body;
    } else {
      return id;
    }
    expr.value = abst_chain{std::move(parameters), body};
    return nodes.add(std::move(expr));
  });
}

std::vector<binding_id> free_bindings(const arena& nodes, term_id root) {
  std::vector<std::size_t> bound(nodes.binding_count());
  std::vector<bool> seen(nodes.binding_count());
  std::vector<binding_id> result;
  auto enter = [&](binding_id id) { ++bound.at(id.index); };
  auto leave = [&](binding_id id) { --bound.at(id.index); };
  std::function<void(term_id)> visit;
  visit = [&](term_id id) {
    const auto& value = nodes.get(id).value;
    auto visit_jump = [&](const jump& j) {
      for (auto arg : j.args) visit(arg);
    };
    std::visit(overloaded{
                   [](const li_int&) {},
                   [](const li_bool&) {},
                   [&](const var& x) {
                     if (bound.at(x.binding.index) == 0 && !seen.at(x.binding.index)) {
                       seen[x.binding.index] = true;
                       result.push_back(x.binding);
                     }
                   },
                   [&](const abst& x) {
                     enter(x.param);
                     visit(x.body);
                     leave(x.param);
                   },
                   [&](const abst_chain& x) {
                     for (auto parameter : x.params) enter(parameter);
                     visit(x.body);
                     for (auto parameter : x.params) leave(parameter);
                   },
                   [&](const appl& x) {
                     visit(x.func);
                     visit(x.arg);
                   },
                   [&](const appl_chain& x) {
                     visit(x.func);
                     for (auto arg : x.args) visit(arg);
                   },
                   [&](const let_expr& x) {
                     visit(x.bound);
                     enter(x.binding);
                     visit(x.body);
                     leave(x.binding);
                   },
                   [&](const unary& x) { visit(x.operand); },
                   [&](const binop& x) {
                     visit(x.left);
                     visit(x.right);
                   },
                   [&](const ifexpr& x) {
                     visit(x.cond);
                     visit(x.then);
                     visit(x.els);
                   },
                   [&](const region& r) {
                     for (auto arg : r.entry_args) visit(arg);
                     for (const auto& b : r.blocks) {
                       for (auto parameter : b.params) enter(parameter);
                       for (const auto& d : b.definitions) {
                         visit(d.value);
                         enter(d.binding);
                       }
                       std::visit(overloaded{
                                      [&](const jump& j) { visit_jump(j); },
                                      [&](const branch& x) {
                                        visit(x.cond);
                                        visit_jump(x.then_jump);
                                        visit_jump(x.else_jump);
                                      },
                                      [&](const yield& x) { visit(x.value); },
                                  },
                                  b.end);
                       for (const auto& d : b.definitions) leave(d.binding);
                       for (auto parameter : b.params) leave(parameter);
                     }
                   },
               },
               value);
  };
  visit(root);
  return result;
}

namespace {
class verifier {
 public:
  verifier(const arena& nodes, const sema::type_arena& types)
      : nodes_(nodes),
        types_(types),
        active_terms_(nodes.term_count()),
        scope_(nodes.binding_count()),
        checked_types_(types.size()) {}

  void visit(term_id id) {
    if (id.index >= nodes_.term_count()) fail(id, "term_id out of bounds");
    if (active_terms_[id.index]) fail(id, "cycle in term graph");
    active_terms_[id.index] = true;
    const auto& t = nodes_.get(id);
    check_type(t.type, id);
    auto child = [&](term_id child_id) -> sema::type_id {
      visit(child_id);
      return nodes_.get(child_id).type;
    };
    auto expect = [&](bool condition, const char* message) {
      if (!condition) fail(id, message);
    };
    std::visit(overloaded{
                   [&](const li_int&) { expect(t.type == types_.integer(), "integer literal has wrong type"); },
                   [&](const li_bool&) { expect(t.type == types_.boolean(), "boolean literal has wrong type"); },
                   [&](const var& x) {
                     const auto& b = get_binding(x.binding, id);
                     if (!scope_[x.binding.index]) fail_binding(id, x.binding, "unbound variable");
                     if (b.type != t.type) fail_binding(id, x.binding, "variable type mismatch");
                   },
                   [&](const abst& x) {
                     const auto& b = get_binding(x.param, id);
                     auto arrow = get_arrow(t.type, id);
                     expect(b.type == arrow.from, "abstraction parameter type mismatch");
                     enter(x.param, id);
                     auto body = child(x.body);
                     leave(x.param);
                     expect(body == arrow.to, "abstraction body type mismatch");
                   },
                   [&](const appl& x) {
                     auto func = child(x.func);
                     auto arg = child(x.arg);
                     auto arrow = get_arrow(func, id);
                     expect(arg == arrow.from && t.type == arrow.to, "application type mismatch");
                   },
                   [&](const abst_chain& x) {
                     expect(x.params.size() >= 2, "abstraction chain requires at least two parameters");
                     auto type = t.type;
                     for (auto param : x.params) {
                       const auto& b = get_binding(param, id);
                       auto arrow = get_arrow(type, id);
                       expect(b.type == arrow.from, "abstraction chain parameter type mismatch");
                       enter(param, id);
                       type = arrow.to;
                     }
                     auto body = child(x.body);
                     for (auto param : x.params) leave(param);
                     expect(body == type, "abstraction chain body type mismatch");
                   },
                   [&](const appl_chain& x) {
                     expect(x.args.size() >= 2, "application chain requires at least two arguments");
                     auto type = child(x.func);
                     for (auto arg_id : x.args) {
                       auto arg = child(arg_id);
                       auto arrow = get_arrow(type, id);
                       expect(arg == arrow.from, "application chain argument type mismatch");
                       type = arrow.to;
                     }
                     expect(t.type == type, "application chain result type mismatch");
                   },
                   [&](const let_expr& x) {
                     const auto& b = get_binding(x.binding, id);
                     auto bound = child(x.bound);
                     expect(b.type == bound, "let binding type mismatch");
                     enter(x.binding, id);
                     auto body = child(x.body);
                     leave(x.binding);
                     expect(body == t.type, "let body type mismatch");
                   },
                   [&](const unary& x) {
                     auto operand = child(x.operand);
                     expect(x.op == unary_op::negate && operand == types_.integer() && t.type == types_.integer(),
                            "unary operator type or operation mismatch");
                   },
                   [&](const binop& x) {
                     auto left = child(x.left);
                     auto right = child(x.right);
                     switch (x.op) {
                       case binary_op::add:
                       case binary_op::subtract:
                       case binary_op::multiply:
                       case binary_op::divide:
                         expect(left == types_.integer() && right == types_.integer() && t.type == types_.integer(),
                                "arithmetic operand or result type mismatch");
                         break;
                       case binary_op::greater:
                       case binary_op::less:
                         expect(left == types_.integer() && right == types_.integer() && t.type == types_.boolean(),
                                "comparison operand or result type mismatch");
                         break;
                       case binary_op::equal:
                       case binary_op::not_equal:
                         expect(left == right && !std::holds_alternative<sema::type_arrow>(types_.get(left)) &&
                                    t.type == types_.boolean(),
                                "equality operand or result type mismatch");
                         break;
                       default:
                         fail(id, "invalid binary operator");
                     }
                   },
                   [&](const ifexpr& x) {
                     auto cond = child(x.cond);
                     auto then_type = child(x.then);
                     auto else_type = child(x.els);
                     expect(cond == types_.boolean() && then_type == t.type && else_type == t.type,
                            "if expression type mismatch");
                   },
                   [&](const region& r) { visit_region(r, id, t.type); },
               },
               t.value);
    active_terms_[id.index] = false;
  }

 private:
  [[noreturn]] static void fail(term_id id, const std::string& message) {
    throw verify_err{"term_id " + std::to_string(id.index) + ": " + message};
  }
  [[noreturn]] static void fail_binding(term_id id, binding_id binding, const std::string& message) {
    fail(id, "binding_id " + std::to_string(binding.index) + ": " + message);
  }
  void check_type(sema::type_id type, term_id id) {
    if (type.index >= types_.size()) fail(id, "type_id " + std::to_string(type.index) + " out of bounds");
    if (checked_types_[type.index]) return;
    checked_types_[type.index] = true;
    if (const auto* arrow = std::get_if<sema::type_arrow>(&types_.get(type))) {
      check_type(arrow->from, id);
      check_type(arrow->to, id);
    }
  }
  const binding& get_binding(binding_id binding, term_id id) {
    if (binding.index >= nodes_.binding_count()) fail_binding(id, binding, "out of bounds");
    const auto& b = nodes_.get(binding);
    if (b.type.index >= types_.size())
      fail_binding(id, binding, "type_id " + std::to_string(b.type.index) + " out of bounds");
    check_type(b.type, id);
    return b;
  }
  sema::type_arrow get_arrow(sema::type_id type, term_id id) {
    check_type(type, id);
    const auto* arrow = std::get_if<sema::type_arrow>(&types_.get(type));
    if (!arrow) fail(id, "expected arrow type for type_id " + std::to_string(type.index));
    return *arrow;
  }
  void enter(binding_id binding, term_id id) {
    get_binding(binding, id);
    if (scope_[binding.index]) fail_binding(id, binding, "binding already in scope");
    scope_[binding.index] = true;
  }
  void leave(binding_id binding) { scope_[binding.index] = false; }

  void visit_region(const region& r, term_id id, sema::type_id result_type) {
    if (r.blocks.empty()) fail(id, "region is empty");
    if (r.entry.index >= r.blocks.size())
      fail(id, "entry block_id " + std::to_string(r.entry.index) + " out of bounds");
    for (std::size_t i = 0; i < r.blocks.size(); ++i) {
      auto check_target = [&](const jump& j) {
        if (j.target.index >= r.blocks.size())
          fail(id,
               "block_id " + std::to_string(i) + " targets out-of-bounds block_id " + std::to_string(j.target.index));
      };
      std::visit(overloaded{check_target,
                            [&](const branch& b) {
                              check_target(b.then_jump);
                              check_target(b.else_jump);
                            },
                            [](const yield&) {}},
                 r.blocks[i].end);
    }
    if (!is_acyclic(r)) fail(id, "region contains a control-flow cycle");
    auto check_args = [&](const std::vector<term_id>& args, block_id target) {
      const auto& params = r.blocks[target.index].params;
      if (args.size() != params.size())
        fail(id, "argument count mismatch for block_id " + std::to_string(target.index));
      for (std::size_t i = 0; i < args.size(); ++i) {
        visit(args[i]);
        if (nodes_.get(args[i]).type != get_binding(params[i], id).type)
          fail(id, "argument type mismatch for block_id " + std::to_string(target.index));
      }
    };
    check_args(r.entry_args, r.entry);
    for (std::size_t i = 0; i < r.blocks.size(); ++i) {
      const auto& b = r.blocks[i];
      for (auto param : b.params) enter(param, id);
      for (const auto& d : b.definitions) {
        const auto& binding = get_binding(d.binding, id);
        visit(d.value);
        if (binding.type != nodes_.get(d.value).type) fail_binding(id, d.binding, "definition type mismatch");
        enter(d.binding, id);
      }
      auto check_jump = [&](const jump& j) { check_args(j.args, j.target); };
      std::visit(overloaded{
                     check_jump,
                     [&](const branch& x) {
                       visit(x.cond);
                       if (nodes_.get(x.cond).type != types_.boolean())
                         fail(id, "block_id " + std::to_string(i) + ": branch condition must be boolean");
                       check_jump(x.then_jump);
                       check_jump(x.else_jump);
                     },
                     [&](const yield& x) {
                       visit(x.value);
                       if (nodes_.get(x.value).type != result_type)
                         fail(id, "block_id " + std::to_string(i) + ": yield type mismatch");
                     },
                 },
                 b.end);
      for (const auto& d : b.definitions) leave(d.binding);
      for (auto param : b.params) leave(param);
    }
  }

  const arena& nodes_;
  const sema::type_arena& types_;
  std::vector<bool> active_terms_;
  std::vector<bool> scope_;
  std::vector<bool> checked_types_;
};
}  // namespace

void verify(const arena& nodes, term_id root, const sema::type_arena& types) { verifier{nodes, types}.visit(root); }

void verify(const root& program_root, const sema::type_arena& types) {
  verify(program_root.nodes, program_root.term, types);
}
}  // namespace ir
