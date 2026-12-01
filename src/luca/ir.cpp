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
  std::vector<unsigned char> state(r.blocks.size());
  auto visit = [&](this auto&& visit, block_id id) -> bool {
    if (id.index >= r.blocks.size() || state[id.index] == 1) return false;
    if (state[id.index] == 2) return true;
    state[id.index] = 1;
    bool ok = std::visit(overloaded{
                             [&](const jump& j) { return visit(j.target); },
                             [&](const branch& b) { return visit(b.then_jump.target) && visit(b.else_jump.target); },
                             [](const yield&) { return true; },
                         },
                         r.blocks[id.index].end);
    state[id.index] = 2;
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
}  // namespace ir
