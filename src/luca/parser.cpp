#include "parser.hpp"

#include <cassert>
#include <charconv>
#include <flat_map>
#include <limits>
#include <memory_resource>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>

#include "mp.hpp"
#include "sema.hpp"

namespace {

template <class... Ts>
constexpr bool holds_one_of(const token& value) noexcept {
  return (std::holds_alternative<Ts>(value) || ...);
}

constexpr bool starts_expr(const token& value) noexcept {
  return holds_one_of<tk::id, tk::li_int, tk::kw_lambda, tk::kw_if, tk::kw_true, tk::kw_false, tk::kw_let, tk::lparen>(
      value);
}

// Ordered from weakest to strongest; operators at the same level share a value.
enum class prec_level { lowest, cmp, add, mul, unary, app };
enum class assoc_kind { left, right };

struct infix_info {
  prec_level prec;
  assoc_kind assoc;
};

const std::flat_map<token, infix_info> infix_ops{
    {tk::op_plus{}, {prec_level::add, assoc_kind::left}}, {tk::op_minus{}, {prec_level::add, assoc_kind::left}},
    {tk::op_mul{}, {prec_level::mul, assoc_kind::left}},  {tk::op_div{}, {prec_level::mul, assoc_kind::left}},
    {tk::op_eq{}, {prec_level::cmp, assoc_kind::left}},   {tk::op_ne{}, {prec_level::cmp, assoc_kind::left}},
    {tk::op_gt{}, {prec_level::cmp, assoc_kind::left}},   {tk::op_lt{}, {prec_level::cmp, assoc_kind::left}},
};

std::optional<infix_info> infix_op(const token& value) noexcept {
  auto it = infix_ops.find(value);
  return it == infix_ops.end() ? std::nullopt : std::optional{it->second};
}

constexpr bool binds_in_rhs(prec_level next, prec_level current, assoc_kind assoc) noexcept {
  // Equal precedence belongs to the right operand only for right-associative operators.
  return next > current || (next == current && assoc == assoc_kind::right);
}

template <class T>
ast::term* make_term(ast::context& ctx, T value) {
  std::pmr::polymorphic_allocator<ast::term> alloc{ctx.arena.get()};
  return alloc.new_object<ast::term>(std::move(value));
}

template <class T>
ast::type* make_type(ast::context& ctx, T value) {
  std::pmr::polymorphic_allocator<ast::type> alloc{ctx.arena.get()};
  return alloc.new_object<ast::type>(std::move(value));
}

struct parsed {
  ast::term term;
  src_range loc;
};

std::string found_text(const lex_result& current) {
  if (current.has_value()) return "'" + token_text(current->t) + "'";
  if (std::holds_alternative<lex_err_eof>(current.error())) return "end of input";
  return "an invalid character";
}

src_range err_loc(const lex_err& err) noexcept {
  return std::visit([](const auto& value) { return value.loc; }, err);
}

diagnostic lex_err_diag(const lex_err& err) {
  auto [code, message, hint] = std::visit(
      overloaded{
          [](const lex_err_eof&) { return std::tuple{"A001", "unexpected end of input", ""}; },
          [](const lex_err_char&) { return std::tuple{"A001", "unexpected character", ""}; },
          [](const lex_err_glued&) { return std::tuple{"A003", "identifiers cannot start with a digit", ""}; },
      },
      err);
  return {err_loc(err), code, message, hint};
}

[[noreturn]] void fail(diagnostic diagnostic) { throw parse_err{std::move(diagnostic)}; }

class parser {
 public:
  explicit parser(const std::string& src)
      : lex_{src},
        ctx_{std::make_unique<std::pmr::monotonic_buffer_resource>()},
        sema_{ctx_},
        cur_{lex_.next()},
        next_{lex_.next()} {}

  parse_result run() && {
    auto expr = parse_expr(prec_level::lowest, assoc_kind::left);
    if (cur_.has_value())
      fail({cur_->loc, "B001", "unexpected token '" + token_text(cur_->t) + "' after the top-level expression", ""});
    if (auto type = sema_.type_of(expr.term); type && std::holds_alternative<ast::type_arrow>(*type))
      fail({expr.loc, "C009", "top-level expression must have a value type, got '" + type_name(*type) + "'",
            "apply the function to an argument"});
    return {std::move(expr.term), std::move(ctx_)};
  }

 private:
  parsed parse_expr(prec_level current, assoc_kind assoc) {
    auto left = parse_prefix_expr();
    while (true) {
      if (!cur_.has_value()) {
        if (std::holds_alternative<lex_err_eof>(cur_.error())) break;
        fail(lex_err_diag(cur_.error()));
      }
      if (auto info = infix_op(peek()); info && binds_in_rhs(info->prec, current, assoc)) {
        auto op = peek();
        advance();
        left = parse_infix_expr(std::move(left), std::move(op), *info);
        continue;
      }
      if (starts_expr(peek()) && binds_in_rhs(prec_level::app, current, assoc)) {
        auto arg = parse_expr(prec_level::app, assoc_kind::left);
        if (auto fn_type = sema_.type_of(left.term)) {
          auto* arrow = std::get_if<ast::type_arrow>(&*fn_type);
          if (!arrow)
            fail({left.loc, "C002", "cannot apply value of type '" + type_name(*fn_type) + "'",
                  "only functions can be applied"});
          if (auto arg_type = sema_.type_of(arg.term); arg_type && !same_type(*arrow->from, *arg_type))
            fail({arg.loc, "C003",
                  "cannot pass value of type '" + type_name(*arg_type) + "' to parameter of type '" +
                      type_name(*arrow->from) + "'",
                  "pass an argument of the parameter type"});
        }
        auto start = left.loc.begin;
        auto end = arg.loc.end;
        left = {ast::term{ast::appl{make_term(ctx_, std::move(left.term)), make_term(ctx_, std::move(arg.term))}},
                {start, end}};
        continue;
      }
      break;
    }
    return left;
  }

  parsed parse_prefix_expr() {
    if (!cur_.has_value()) {
      if (std::holds_alternative<lex_err_eof>(cur_.error()))
        fail({err_loc(cur_.error()), "B006", "unexpected end of input", "complete the expression"});
      fail(lex_err_diag(cur_.error()));
    }
    return std::visit(overloaded{
                          [this](tk::kw_lambda) { return parse_lambda(); },
                          [this](tk::kw_let) { return parse_let(); },
                          [this](tk::kw_if) { return parse_if(); },
                          [this](tk::lparen) { return parse_paren_expr(); },
                          [this](tk::op_minus) -> parsed {
                            auto start = cur_->loc.begin;
                            advance();
                            if (cur_.has_value()) {
                              if (auto* lit = std::get_if<tk::li_int>(&cur_->t)) {
                                long long mag = 0;
                                auto [end, err] =
                                    std::from_chars(lit->value.data(), lit->value.data() + lit->value.size(), mag);
                                if (err != std::errc{} || end != lit->value.data() + lit->value.size() ||
                                    mag > static_cast<long long>(std::numeric_limits<int>::max()) + 1)
                                  fail({cur_->loc, "B011", "integer literal is out of range",
                                        "use a value between -2147483648 and 2147483647"});
                                auto end_loc = cur_->loc.end;
                                advance();
                                return {ast::term{ast::li_int{static_cast<int>(-mag)}}, {start, end_loc}};
                              }
                            }
                            auto rhs = parse_expr(prec_level::unary, assoc_kind::right);
                            auto end = rhs.loc.end;
                            return {ast::term{ast::binop{tk::op_minus{}, make_term(ctx_, ast::li_int{0}),
                                                         make_term(ctx_, std::move(rhs.term))}},
                                    {start, end}};
                          },
                          [this](auto) { return parse_atom(); },
                      },
                      cur_->t);
  }

  parsed parse_atom() {
    auto value = peek();
    auto loc = cur_->loc;
    advance();
    return std::visit(
        overloaded{
            [this, loc](tk::id id) -> parsed {
              return {ast::term{ast::var{sema_.resolve_binding_index(loc, id.name)}}, loc};
            },
            [loc](tk::li_int lit) -> parsed {
              int value = 0;
              auto [end, err] = std::from_chars(lit.value.data(), lit.value.data() + lit.value.size(), value);
              if (err != std::errc{} || end != lit.value.data() + lit.value.size())
                fail({loc, "B011", "integer literal is out of range", "use an integer between 0 and 2147483647"});
              return {ast::term{ast::li_int{value}}, loc};
            },
            [loc](tk::kw_true) -> parsed { return {ast::term{ast::li_bool{true}}, loc}; },
            [loc](tk::kw_false) -> parsed { return {ast::term{ast::li_bool{false}}, loc}; },
            [value, loc](auto) -> parsed {
              fail({loc, "B001", "unexpected token '" + token_text(value) + "'", "expected an expression"});
            },
        },
        value);
  }

  parsed parse_paren_expr() {
    auto start = cur_->loc.begin;
    advance();
    auto expr = parse_expr(prec_level::lowest, assoc_kind::left);
    auto end = cur_.has_value() ? cur_->loc.end : expr.loc.end;
    expect<tk::rparen>("')'");
    expr.loc = {start, end};
    return expr;
  }

  ast::type parse_type() {
    check_cur();
    ast::type type = std::visit(overloaded{
                                    [this](tk::kw_int) -> ast::type {
                                      advance();
                                      return ast::type{ast::type_int{}};
                                    },
                                    [this](tk::kw_bool) -> ast::type {
                                      advance();
                                      return ast::type{ast::type_bool{}};
                                    },
                                    [this](tk::lparen) -> ast::type {
                                      advance();
                                      auto nested = parse_type();
                                      expect<tk::rparen>("')'");
                                      return nested;
                                    },
                                    [this](auto) -> ast::type {
                                      fail({cur_->loc, "B002", "expected a type, found " + found_text(cur_),
                                            "types are int, bool, and function types"});
                                    },
                                },
                                peek());
    if (cur_.has_value() && std::holds_alternative<tk::op_arrow>(cur_->t)) {
      advance();
      return ast::type{ast::type_arrow{make_type(ctx_, std::move(type)), make_type(ctx_, parse_type())}};
    }
    return type;
  }

  parsed parse_lambda() {
    auto start = cur_->loc.begin;
    advance();
    check_cur();
    auto* id = std::get_if<tk::id>(&peek());
    if (!id)
      fail({cur_->loc, "B003", "expected an identifier after '\\', found " + found_text(cur_),
            "write \\name : type . body"});
    auto name = id->name;
    advance();
    expect<tk::op_colon>("':'");
    auto param_type = parse_type();
    expect<tk::op_dot>("'.'");
    sema_.push_binding(name, param_type);
    auto body = parse_expr(prec_level::lowest, assoc_kind::left);
    sema_.pop_binding();
    auto end = body.loc.end;
    return {ast::term{ast::abst{std::move(param_type), make_term(ctx_, std::move(body.term))}}, {start, end}};
  }

  parsed parse_let() {
    auto start = cur_->loc.begin;
    advance();
    check_cur();
    auto* id = std::get_if<tk::id>(&peek());
    if (!id)
      fail({cur_->loc, "B003", "expected a name after 'let', found " + found_text(cur_),
            "write let name = value in body"});
    auto name = id->name;
    advance();
    std::optional<ast::type> decl_type;
    if (cur_.has_value() && std::holds_alternative<tk::op_colon>(cur_->t)) {
      advance();
      decl_type = parse_type();
    }
    expect<tk::op_eq>("'='");
    auto bound = parse_expr(prec_level::lowest, assoc_kind::left);
    auto bound_type = sema_.type_of(bound.term);
    if (!bound_type)
      fail({bound.loc, "C006", "cannot determine the type of the bound expression", "add a type annotation"});
    if (decl_type && !same_type(*decl_type, *bound_type))
      fail({bound.loc, "C015",
            "value has type '" + type_name(*bound_type) + "', expected '" + type_name(*decl_type) + "'",
            "make the value match the annotation"});
    auto bind_type = decl_type ? std::move(*decl_type) : std::move(*bound_type);
    expect<tk::kw_in>("'in'");
    sema_.push_binding(name, bind_type);
    auto body = parse_expr(prec_level::lowest, assoc_kind::left);
    sema_.pop_binding();
    auto end = body.loc.end;
    auto abstr = ast::term{ast::abst{std::move(bind_type), make_term(ctx_, std::move(body.term))}};
    return {ast::term{ast::appl{make_term(ctx_, std::move(abstr)), make_term(ctx_, std::move(bound.term))}},
            {start, end}};
  }

  parsed parse_if() {
    auto start = cur_->loc.begin;
    advance();
    auto cond = parse_expr(prec_level::lowest, assoc_kind::left);
    if (auto type = sema_.type_of(cond.term); type && !std::holds_alternative<ast::type_bool>(*type))
      fail({cond.loc, "C004", "if condition must be 'bool', found '" + type_name(*type) + "'", ""});
    expect<tk::kw_then>("'then'");
    auto then_expr = parse_expr(prec_level::lowest, assoc_kind::left);
    expect<tk::kw_else>("'else'");
    auto else_expr = parse_expr(prec_level::lowest, assoc_kind::left);
    auto then_type = sema_.type_of(then_expr.term);
    auto else_type = sema_.type_of(else_expr.term);
    if (then_type && else_type && !same_type(*then_type, *else_type))
      fail({else_expr.loc, "C005",
            "if branches must have the same type: '" + type_name(*then_type) + "' vs '" + type_name(*else_type) + "'",
            "make both branches produce the same type"});
    auto end = else_expr.loc.end;
    return {ast::term{ast::ifexpr{make_term(ctx_, std::move(cond.term)), make_term(ctx_, std::move(then_expr.term)),
                                  make_term(ctx_, std::move(else_expr.term))}},
            {start, end}};
  }

  parsed parse_infix_expr(parsed left, token op, infix_info info) {
    auto right = parse_expr(info.prec, info.assoc);
    auto lhs_type = sema_.type_of(left.term);
    auto rhs_type = sema_.type_of(right.term);
    if (lhs_type && rhs_type &&
        (!std::holds_alternative<ast::type_int>(*lhs_type) || !std::holds_alternative<ast::type_int>(*rhs_type))) {
      bool lhs_is_int = std::holds_alternative<ast::type_int>(*lhs_type);
      const auto& bad_type = lhs_is_int ? *rhs_type : *lhs_type;
      fail({lhs_is_int ? right.loc : left.loc, "C008",
            "operator '" + token_text(op) + "' expects 'int' operands, found '" + type_name(bad_type) + "'",
            "arithmetic and comparison operators require int operands"});
    }
    auto start = left.loc.begin;
    auto end = right.loc.end;
    return {ast::term{ast::binop{std::move(op), make_term(ctx_, std::move(left.term)),
                                 make_term(ctx_, std::move(right.term))}},
            {start, end}};
  }

  const token& peek() const noexcept {
    assert(cur_.has_value());
    return cur_->t;
  }

  void advance() noexcept {
    cur_ = next_;
    next_ = lex_.next();
  }

  void check_cur() const {
    if (!cur_.has_value()) {
      if (std::holds_alternative<lex_err_eof>(cur_.error()))
        fail({err_loc(cur_.error()), "B006", "unexpected end of input", "complete the expression"});
      fail(lex_err_diag(cur_.error()));
    }
  }

  template <class T>
  void expect(std::string_view expected) {
    if (!cur_.has_value()) {
      if (std::holds_alternative<lex_err_eof>(cur_.error()))
        fail({err_loc(cur_.error()), "B005", "expected " + std::string{expected} + ", found end of input", ""});
      fail(lex_err_diag(cur_.error()));
    }
    if (!std::holds_alternative<T>(cur_->t))
      fail({cur_->loc, "B005", "expected " + std::string{expected} + ", found " + found_text(cur_), ""});
    advance();
  }

  lexer lex_;
  ast::context ctx_;
  sema sema_;
  lex_result cur_;
  lex_result next_;
};

}  // namespace

parse_result parse(const std::string& src) { return parser{src}.run(); }
