#include "sema.hpp"

#include <string>
#include <utility>
#include <vector>

#include "mp.hpp"

namespace sema {
type_arena::type_arena() : types_{type_int{}, type_bool{}} {}

type_id type_arena::arrow(type_id from, type_id to) {
  (void)get(from);
  (void)get(to);
  auto key = std::pair{from.index, to.index};
  if (auto it = arrows_.find(key); it != arrows_.end()) return it->second;
  type_id id{types_.size()};
  types_.emplace_back(type_arrow{from, to});
  arrows_.emplace(key, id);
  return id;
}

std::string format(const type_arena& types, type_id id) {
  return std::visit(overloaded{
                        [](type_int) { return std::string{"int"}; },
                        [](type_bool) { return std::string{"bool"}; },
                        [&](type_arrow a) {
                          auto from = format(types, a.from);
                          if (std::holds_alternative<type_arrow>(types.get(a.from))) from = "(" + from + ")";
                          return from + " -> " + format(types, a.to);
                        },
                    },
                    types.get(id));
}
}  // namespace sema

namespace {
class analyzer {
 public:
  program run(const ast::term& t) && {
    auto expr = synthesize(t);
    auto type = nodes_.get(expr).type;
    return {std::move(types_), type, {std::move(nodes_), expr}};
  }

 private:
  [[noreturn]] static void fail(src_range loc, std::string code, std::string msg) {
    throw sema_err{{loc, std::move(code), std::move(msg), ""}};
  }

  sema::type_id convert(const ast::type& ty) {
    return std::visit(overloaded{
                          [this](ast::type_int) { return types_.integer(); },
                          [this](ast::type_bool) { return types_.boolean(); },
                          [this](ast::type_arrow a) {
                            auto from = convert(*a.from);
                            auto to = convert(*a.to);
                            return types_.arrow(from, to);
                          },
                          [this](ast::type_paren p) { return convert(*p.inner); },
                      },
                      ty);
  }

  void mismatch(src_range loc, sema::type_id expected, sema::type_id actual) const {
    if (actual != expected)
      fail(loc, "C002", "type mismatch: expected " + sema::format(types_, expected) + ", found " +
                            sema::format(types_, actual));
  }

  ir::term_id check(const ast::term& t, sema::type_id expected) {
    return std::visit(overloaded{
                          [&](const ast::paren& p) { return check(*p.inner, expected); },
                          [&](const ast::let_expr& let) {
                            auto value = let.annotation ? check(*let.bound, convert(*let.annotation))
                                                        : synthesize(*let.bound);
                            auto bound = nodes_.add(ir::binding{std::string{let.name}, nodes_.get(value).type,
                                                                std::nullopt});
                            bindings_.push_back(bound);
                            auto body = check(*let.body, expected);
                            bindings_.pop_back();
                            return make(t, expected, ir::let_expr{bound, value, body});
                          },
                          [&](const ast::ifexpr& c) {
                            auto cond = check(*c.cond, types_.boolean());
                            auto then_expr = check(*c.then, expected);
                            auto else_expr = check(*c.els, expected);
                            return make(t, expected, ir::ifexpr{cond, then_expr, else_expr});
                          },
                          [&](const ast::abst& a) {
                            auto* arrow = std::get_if<sema::type_arrow>(&types_.get(expected));
                            if (!arrow) {
                              auto expr = synthesize(t);
                              mismatch(t.loc, expected, nodes_.get(expr).type);
                              return expr;
                            }
                            auto sig = *arrow;
                            auto param_type = convert(a.param_type);
                            mismatch(a.param_type_loc, sig.from, param_type);
                            auto param = nodes_.add(ir::binding{std::string{a.name}, param_type, std::nullopt});
                            bindings_.push_back(param);
                            auto body = check(*a.body, sig.to);
                            bindings_.pop_back();
                            return make(t, expected, ir::abst{param, body});
                          },
                          [&](const auto&) {
                            auto expr = synthesize(t);
                            mismatch(t.loc, expected, nodes_.get(expr).type);
                            return expr;
                          },
                      },
                      t);
  }

  template <class T>
  ir::term_id make(const ast::term& t, sema::type_id type, T value) {
    return nodes_.add(ir::term{type, t.loc, std::move(value)});
  }

  ir::term_id synthesize(const ast::term& t) {
    return std::visit(
        overloaded{
            [this, &t](const ast::var& v) {
              for (auto it = bindings_.rbegin(); it != bindings_.rend(); ++it) {
                const auto& binding = nodes_.get(*it);
                if (binding.name == v.name) return make(t, binding.type, ir::var{*it});
              }
              fail(t.loc, "C001", "unbound name '" + std::string{v.name} + "'");
            },
            [this, &t](const ast::abst& a) {
              auto param_type = convert(a.param_type);
              auto param = nodes_.add(ir::binding{std::string{a.name}, param_type, std::nullopt});
              bindings_.push_back(param);
              auto body = synthesize(*a.body);
              bindings_.pop_back();
              auto type = types_.arrow(param_type, nodes_.get(body).type);
              return make(t, type, ir::abst{param, body});
            },
            [this, &t](const ast::appl& a) {
              auto func = synthesize(*a.func);
              auto func_type = nodes_.get(func).type;
              auto* arrow = std::get_if<sema::type_arrow>(&types_.get(func_type));
              if (!arrow) fail(a.func->loc, "C003", "cannot apply a value of type " + sema::format(types_, func_type));
              auto sig = *arrow;
              auto arg = check(*a.arg, sig.from);
              return make(t, sig.to, ir::appl{func, arg});
            },
            [this, &t](const ast::let_expr& let) {
              ir::term_id value;
              if (let.annotation)
                value = check(*let.bound, convert(*let.annotation));
              else
                value = synthesize(*let.bound);
              auto bound = nodes_.add(ir::binding{std::string{let.name}, nodes_.get(value).type, std::nullopt});
              bindings_.push_back(bound);
              auto body = synthesize(*let.body);
              bindings_.pop_back();
              return make(t, nodes_.get(body).type, ir::let_expr{bound, value, body});
            },
            [this, &t](const ast::unary& u) {
              auto operand = check(*u.operand, types_.integer());
              return make(t, types_.integer(), ir::unary{ir::unary_op::negate, operand});
            },
            [this](const ast::paren& p) { return synthesize(*p.inner); },
            [this, &t](const ast::binop& b) {
              const bool eq = std::holds_alternative<tk::op_eq>(b.op);
              const bool ne = std::holds_alternative<tk::op_ne>(b.op);
              ir::term_id left;
              ir::term_id right;
              if (eq || ne) {
                left = synthesize(*b.left);
                auto left_type = nodes_.get(left).type;
                if (std::holds_alternative<sema::type_arrow>(types_.get(left_type)))
                  fail(b.left->loc, "C004", "function values cannot be compared for equality");
                right = check(*b.right, left_type);
              } else {
                left = check(*b.left, types_.integer());
                right = check(*b.right, types_.integer());
              }
              ir::binary_op op;
              if (eq)
                op = ir::binary_op::equal;
              else if (ne)
                op = ir::binary_op::not_equal;
              else if (std::holds_alternative<tk::op_plus>(b.op))
                op = ir::binary_op::add;
              else if (std::holds_alternative<tk::op_minus>(b.op))
                op = ir::binary_op::subtract;
              else if (std::holds_alternative<tk::op_mul>(b.op))
                op = ir::binary_op::multiply;
              else if (std::holds_alternative<tk::op_div>(b.op))
                op = ir::binary_op::divide;
              else if (std::holds_alternative<tk::op_gt>(b.op))
                op = ir::binary_op::greater;
              else if (std::holds_alternative<tk::op_lt>(b.op))
                op = ir::binary_op::less;
              else
                throw std::logic_error{"invalid binary operator"};
              auto type = (eq || ne || op == ir::binary_op::greater || op == ir::binary_op::less) ? types_.boolean()
                                                                                                  : types_.integer();
              return make(t, type, ir::binop{op, left, right});
            },
            [this, &t](const ast::ifexpr& c) {
              auto cond = check(*c.cond, types_.boolean());
              auto then_expr = synthesize(*c.then);
              auto type = nodes_.get(then_expr).type;
              auto else_expr = check(*c.els, type);
              return make(t, type, ir::ifexpr{cond, then_expr, else_expr});
            },
            [this, &t](ast::li_int i) { return make(t, types_.integer(), ir::li_int{i.value}); },
            [this, &t](ast::li_bool b) { return make(t, types_.boolean(), ir::li_bool{b.value}); },
        },
        t);
  }

  sema::type_arena types_;
  ir::arena nodes_;
  std::vector<ir::binding_id> bindings_;
};
}  // namespace

program elaborate(const ast::term& t) { return analyzer{}.run(t); }
