#include "parser.hpp"

#include <algorithm>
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

namespace {

template <class... Ts>
constexpr bool holds_one_of(const token& value) noexcept {
  return (std::holds_alternative<Ts>(value) || ...);
}

constexpr bool starts_expr(const token& value) noexcept {
  return holds_one_of<tk::id, tk::li_int, tk::backslash, tk::kw_if, tk::kw_true, tk::kw_false, tk::kw_let, tk::lparen>(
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

std::string_view copy_text(ast::context& ctx, std::string_view text) {
  std::pmr::polymorphic_allocator<char> alloc{ctx.arena.get()};
  auto* data = alloc.allocate(text.size());
  std::copy(text.begin(), text.end(), data);
  return {data, text.size()};
}

struct parsed {
  ast::term term;
  src_range loc;

  parsed(ast::term value, src_range range) : term{std::move(value)}, loc{range} { term.loc = range; }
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
        cur_{lex_.next()},
        next_{lex_.next()} {}

  parse_result run() && {
    auto expr = parse_expr(prec_level::lowest, assoc_kind::left);
    if (cur_.has_value())
      fail({cur_->loc, "B001", "unexpected token '" + token_text(cur_->t) + "' after the top-level expression", ""});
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
                          [this](tk::backslash) { return parse_lambda(); },
                          [this](tk::kw_let) { return parse_let(); },
                          [this](tk::kw_if) { return parse_if(); },
                          [this](tk::lparen) { return parse_paren_expr(); },
                          [this](tk::op_minus) -> parsed {
                            auto start = cur_->loc.begin;
                            advance();
                            // The one extra magnitude allowed under unary minus has no
                            // positive int representation. Keep application precedence.
                            if (cur_.has_value()) {
                              if (auto* lit = std::get_if<tk::li_int>(&cur_->t)) {
                                std::uint64_t magnitude = 0;
                                auto [end, err] = std::from_chars(lit->value.data(),
                                                                  lit->value.data() + lit->value.size(), magnitude);
                                if (err == std::errc{} && end == lit->value.data() + lit->value.size() &&
                                    magnitude == std::uint64_t{std::numeric_limits<std::int32_t>::max()} + 1 &&
                                    (!next_.has_value() || !starts_expr(next_->t))) {
                                  auto loc = src_range{start, cur_->loc.end};
                                  advance();
                                  return {ast::term{ast::li_int{std::numeric_limits<std::int32_t>::min()}}, loc};
                                }
                              }
                            }
                            auto rhs = parse_expr(prec_level::unary, assoc_kind::right);
                            auto end = rhs.loc.end;
                            return {ast::term{ast::unary{tk::op_minus{}, make_term(ctx_, std::move(rhs.term))}},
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
            [this, loc](tk::id id) -> parsed { return {ast::term{ast::var{copy_text(ctx_, id.name)}}, loc}; },
            [loc](tk::li_int lit) -> parsed {
              std::int32_t value = 0;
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
    return {ast::term{ast::paren{make_term(ctx_, std::move(expr.term))}}, {start, end}};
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
                                      return ast::type{ast::type_paren{make_type(ctx_, std::move(nested))}};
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
    auto name = copy_text(ctx_, id->name);
    advance();
    expect<tk::op_colon>("':'");
    check_cur();
    auto type_start = cur_->loc.begin;
    auto param_type = parse_type();
    auto type_end = previous_loc_.end;
    expect<tk::op_dot>("'.'");
    auto body = parse_expr(prec_level::lowest, assoc_kind::left);
    auto end = body.loc.end;
    return {ast::term{ast::abst{name, std::move(param_type), make_term(ctx_, std::move(body.term)),
                                {type_start, type_end}}}, {start, end}};
  }

  parsed parse_let() {
    auto start = cur_->loc.begin;
    advance();
    check_cur();
    auto* id = std::get_if<tk::id>(&peek());
    if (!id)
      fail({cur_->loc, "B003", "expected a name after 'let', found " + found_text(cur_),
            "write let name = value in body"});
    auto name = copy_text(ctx_, id->name);
    advance();
    std::optional<ast::type> decl_type;
    if (cur_.has_value() && std::holds_alternative<tk::op_colon>(cur_->t)) {
      advance();
      decl_type = parse_type();
    }
    expect<tk::op_eq>("'='");
    auto bound = parse_expr(prec_level::lowest, assoc_kind::left);
    expect<tk::kw_in>("'in'");
    auto body = parse_expr(prec_level::lowest, assoc_kind::left);
    auto end = body.loc.end;
    return {ast::term{ast::let_expr{name, std::move(decl_type), make_term(ctx_, std::move(bound.term)),
                                    make_term(ctx_, std::move(body.term))}},
            {start, end}};
  }

  parsed parse_if() {
    auto start = cur_->loc.begin;
    advance();
    auto cond = parse_expr(prec_level::lowest, assoc_kind::left);
    expect<tk::kw_then>("'then'");
    auto then_expr = parse_expr(prec_level::lowest, assoc_kind::left);
    expect<tk::kw_else>("'else'");
    auto else_expr = parse_expr(prec_level::lowest, assoc_kind::left);
    auto end = else_expr.loc.end;
    return {ast::term{ast::ifexpr{make_term(ctx_, std::move(cond.term)), make_term(ctx_, std::move(then_expr.term)),
                                  make_term(ctx_, std::move(else_expr.term))}},
            {start, end}};
  }

  parsed parse_infix_expr(parsed left, token op, infix_info info) {
    auto right = parse_expr(info.prec, info.assoc);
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
    if (cur_.has_value()) previous_loc_ = cur_->loc;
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
  lex_result cur_;
  lex_result next_;
  src_range previous_loc_{};
};

}  // namespace

parse_result parse(const std::string& src) { return parser{src}.run(); }
