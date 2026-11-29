#include "sema.hpp"

#include <limits>
#include <memory_resource>

#include "mp.hpp"

namespace {

template <class T>
ast::type* make_type(ast::context& ctx, T type) {
  std::pmr::polymorphic_allocator<ast::type> alloc{ctx.arena.get()};
  return alloc.new_object<ast::type>(std::move(type));
}

std::optional<ast::type> type_of_impl(const ast::term& term, std::vector<ast::type>& bindings, ast::context& ctx) {
  return std::visit(overloaded{
                        [](const ast::li_int&) -> std::optional<ast::type> { return ast::type{ast::type_int{}}; },
                        [](const ast::li_bool&) -> std::optional<ast::type> { return ast::type{ast::type_bool{}}; },
                        [&](const ast::var& var) -> std::optional<ast::type> {
                          if (var.index < 0 || static_cast<size_t>(var.index) >= bindings.size()) return std::nullopt;
                          return bindings[bindings.size() - 1 - static_cast<size_t>(var.index)];
                        },
                        [&](const ast::abst& abst) -> std::optional<ast::type> {
                          bindings.push_back(abst.param_type);
                          auto body = type_of_impl(*abst.body, bindings, ctx);
                          bindings.pop_back();
                          if (!body) return std::nullopt;
                          return ast::type{ast::type_arrow{make_type(ctx, abst.param_type), make_type(ctx, *body)}};
                        },
                        [&](const ast::appl& appl) -> std::optional<ast::type> {
                          auto fn = type_of_impl(*appl.func, bindings, ctx);
                          if (!fn) return std::nullopt;
                          auto* arrow = std::get_if<ast::type_arrow>(&*fn);
                          return arrow ? std::optional<ast::type>{*arrow->to} : std::nullopt;
                        },
                        [&](const ast::binop& binop) -> std::optional<ast::type> {
                          auto left = type_of_impl(*binop.left, bindings, ctx);
                          auto right = type_of_impl(*binop.right, bindings, ctx);
                          if (!left || !right || !std::holds_alternative<ast::type_int>(*left) ||
                              !std::holds_alternative<ast::type_int>(*right))
                            return std::nullopt;
                          bool comparison = std::holds_alternative<tk::op_eq>(binop.op) ||
                                            std::holds_alternative<tk::op_ne>(binop.op) ||
                                            std::holds_alternative<tk::op_gt>(binop.op) ||
                                            std::holds_alternative<tk::op_lt>(binop.op);
                          return comparison ? ast::type{ast::type_bool{}} : ast::type{ast::type_int{}};
                        },
                        [&](const ast::ifexpr& ifexpr) -> std::optional<ast::type> {
                          auto cond = type_of_impl(*ifexpr.cond, bindings, ctx);
                          auto then_type = type_of_impl(*ifexpr.then, bindings, ctx);
                          auto else_type = type_of_impl(*ifexpr.els, bindings, ctx);
                          if (!cond || !std::holds_alternative<ast::type_bool>(*cond) || !then_type || !else_type ||
                              !same_type(*then_type, *else_type))
                            return std::nullopt;
                          return then_type;
                        },
                    },
                    term);
}

}  // namespace

bool same_type(const ast::type& left, const ast::type& right) noexcept {
  if (left.index() != right.index()) return false;
  if (const auto* left_arrow = std::get_if<ast::type_arrow>(&left)) {
    const auto& right_arrow = std::get<ast::type_arrow>(right);
    return same_type(*left_arrow->from, *right_arrow.from) && same_type(*left_arrow->to, *right_arrow.to);
  }
  return true;
}

int sema::resolve_binding_index(src_range loc, std::string_view name) const {
  for (size_t index = 0; index < bindings_.size(); ++index) {
    if (bindings_[bindings_.size() - 1 - index] == name) {
      if (index > static_cast<size_t>(std::numeric_limits<int>::max()))
        throw std::logic_error{"de Bruijn index is too large"};
      return static_cast<int>(index);
    }
  }
  throw sema_err{{loc, "C001", "unbound identifier '" + std::string{name} + "'",
                  "bind it with a lambda parameter or a let expression"}};
}

void sema::push_binding(std::string_view name, ast::type type) {
  bindings_.push_back(name);
  binding_types_.push_back(std::move(type));
}

void sema::pop_binding() {
  bindings_.pop_back();
  binding_types_.pop_back();
}

std::optional<ast::type> sema::type_of(const ast::term& term) {
  auto bindings = binding_types_;
  return type_of_impl(term, bindings, *ctx_);
}
