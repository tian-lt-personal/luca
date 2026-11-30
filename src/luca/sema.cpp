#include "sema.hpp"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mp.hpp"

namespace sema {
type_arena::type_arena() : types_{type_int{}, type_bool{}} {}

type_id type_arena::arrow(type_id from, type_id to) {
  auto key = std::pair{from.index, to.index};
  if (auto it = arrows_.find(key); it != arrows_.end()) return it->second;
  type_id id{types_.size()};
  types_.emplace_back(type_arrow{from, to});
  arrows_.emplace(key, id);
  return id;
}

class type_arena_access {
 public:
  static type_id integer(const type_arena& a) { return a.integer(); }
  static type_id boolean(const type_arena& a) { return a.boolean(); }
  static type_id arrow(type_arena& a, type_id from, type_id to) { return a.arrow(from, to); }
};
}  // namespace sema

namespace {
class analyzer {
 public:
  digest_result run(const ast::term& t) {
    auto id = synthesize(t);
    return {std::move(types_), id, {}};
  }

 private:
  [[noreturn]] static void fail(src_range loc, std::string code, std::string msg) {
    throw sema_err{{loc, std::move(code), std::move(msg), ""}};
  }

  sema::type_id convert(const ast::type& ty) {
    return std::visit(overloaded{
                          [this](ast::type_int) { return sema::type_arena_access::integer(types_); },
                          [this](ast::type_bool) { return sema::type_arena_access::boolean(types_); },
                          [this](ast::type_arrow a) {
                            auto from = convert(*a.from);
                            auto to = convert(*a.to);
                            return sema::type_arena_access::arrow(types_, from, to);
                          },
                          [this](ast::type_paren p) { return convert(*p.inner); },
                      },
                      ty);
  }

  std::string describe(sema::type_id id) const {
    return std::visit(overloaded{
                          [](sema::type_int) { return std::string{"int"}; },
                          [](sema::type_bool) { return std::string{"bool"}; },
                          [this](sema::type_arrow a) { return "(" + describe(a.from) + " -> " + describe(a.to) + ")"; },
                      },
                      types_.get(id));
  }

  void check(const ast::term& t, sema::type_id expected) {
    auto actual = synthesize(t);
    if (actual != expected)
      fail(t.loc, "C002", "type mismatch: expected " + describe(expected) + ", found " + describe(actual));
  }

  sema::type_id synthesize(const ast::term& t) {
    return std::visit(overloaded{
                          [this, &t](const ast::var& v) {
                            for (auto it = bindings_.rbegin(); it != bindings_.rend(); ++it)
                              if (it->first == v.name) return it->second;
                            fail(t.loc, "C001", "unbound name '" + std::string{v.name} + "'");
                          },
                          [this](const ast::abst& a) {
                            auto param = convert(a.param_type);
                            bindings_.emplace_back(a.name, param);
                            auto body = synthesize(*a.body);
                            bindings_.pop_back();
                            return sema::type_arena_access::arrow(types_, param, body);
                          },
                          [this](const ast::appl& a) {
                            auto func = synthesize(*a.func);
                            auto* arrow = std::get_if<sema::type_arrow>(&types_.get(func));
                            if (!arrow) fail(a.func->loc, "C003", "cannot apply a value of type " + describe(func));
                            auto sig = *arrow;
                            check(*a.arg, sig.from);
                            return sig.to;
                          },
                          [this](const ast::let_expr& let) {
                            sema::type_id bound;
                            if (let.annotation) {
                              bound = convert(*let.annotation);
                              check(*let.bound, bound);
                            } else {
                              bound = synthesize(*let.bound);
                            }
                            bindings_.emplace_back(let.name, bound);
                            auto body = synthesize(*let.body);
                            bindings_.pop_back();
                            return body;
                          },
                          [this](const ast::unary& u) {
                            auto int_ty = sema::type_arena_access::integer(types_);
                            check(*u.operand, int_ty);
                            return int_ty;
                          },
                          [this](const ast::paren& p) { return synthesize(*p.inner); },
                          [this](const ast::binop& b) {
                            if (std::holds_alternative<tk::op_eq>(b.op) || std::holds_alternative<tk::op_ne>(b.op)) {
                              auto left = synthesize(*b.left);
                              if (std::holds_alternative<sema::type_arrow>(types_.get(left)))
                                fail(b.left->loc, "C004", "function values cannot be compared for equality");
                              check(*b.right, left);
                              return sema::type_arena_access::boolean(types_);
                            }
                            auto int_ty = sema::type_arena_access::integer(types_);
                            check(*b.left, int_ty);
                            check(*b.right, int_ty);
                            if (std::holds_alternative<tk::op_gt>(b.op) || std::holds_alternative<tk::op_lt>(b.op))
                              return sema::type_arena_access::boolean(types_);
                            return int_ty;
                          },
                          [this](const ast::ifexpr& c) {
                            check(*c.cond, sema::type_arena_access::boolean(types_));
                            auto then_ty = synthesize(*c.then);
                            check(*c.els, then_ty);
                            return then_ty;
                          },
                          [this](ast::li_int) { return sema::type_arena_access::integer(types_); },
                          [this](ast::li_bool) { return sema::type_arena_access::boolean(types_); },
                      },
                      t);
  }

  sema::type_arena types_;
  std::vector<std::pair<std::string_view, sema::type_id>> bindings_;
};
}  // namespace

digest_result digest(const ast::term& t) { return analyzer{}.run(t); }
