#include "parser.hpp"

#include <cassert>
#include <charconv>
#include <limits>
#include <memory_resource>
#include <optional>
#include <string>
#include <tuple>

#include "mp.hpp"
#include "sema.hpp"

namespace {

template <class... Ts>
constexpr bool holds_one_of(const token& value) noexcept {
  return (std::holds_alternative<Ts>(value) || ...);
}

constexpr bool is_start_of_expr(const token& value) noexcept {
  return holds_one_of<tk::id, tk::li_int, tk::kw_lambda, tk::kw_if, tk::kw_true, tk::kw_false, tk::kw_let, tk::lparen>(
      value);
}

constexpr int prec_unary_minus = 40;
constexpr int prec_application = 50;

std::optional<int> infix_precedence(const token& value) noexcept {
  return std::visit(overloaded{
                        [](const tk::op_eq&) -> std::optional<int> { return 10; },
                        [](const tk::op_ne&) -> std::optional<int> { return 10; },
                        [](const tk::op_gt&) -> std::optional<int> { return 10; },
                        [](const tk::op_lt&) -> std::optional<int> { return 10; },
                        [](const tk::op_plus&) -> std::optional<int> { return 20; },
                        [](const tk::op_minus&) -> std::optional<int> { return 20; },
                        [](const tk::op_mul&) -> std::optional<int> { return 30; },
                        [](const tk::op_div&) -> std::optional<int> { return 30; },
                        [](const auto&) -> std::optional<int> { return std::nullopt; },
                    },
                    value);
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

std::string type_name(const ast::type& type) {
  return std::visit(
      overloaded{
          [](const ast::type_int&) { return std::string{"int"}; },
          [](const ast::type_bool&) { return std::string{"bool"}; },
          [](const ast::type_arrow& arrow) { return type_name(*arrow.from) + " -> " + type_name(*arrow.to); },
      },
      type);
}

std::string token_text(const token& value) {
  return std::visit(overloaded{
                        [](const tk::id& id) { return std::string{id.name}; },
                        [](const tk::li_int& number) { return std::string{number.value}; },
                        [](const tk::kw_lambda&) { return std::string{"\\"}; },
                        [](const tk::kw_let&) { return std::string{"let"}; },
                        [](const tk::kw_in&) { return std::string{"in"}; },
                        [](const tk::kw_if&) { return std::string{"if"}; },
                        [](const tk::kw_then&) { return std::string{"then"}; },
                        [](const tk::kw_else&) { return std::string{"else"}; },
                        [](const tk::kw_true&) { return std::string{"true"}; },
                        [](const tk::kw_false&) { return std::string{"false"}; },
                        [](const tk::kw_bool&) { return std::string{"bool"}; },
                        [](const tk::kw_int&) { return std::string{"int"}; },
                        [](const tk::op_plus&) { return std::string{"+"}; },
                        [](const tk::op_minus&) { return std::string{"-"}; },
                        [](const tk::op_mul&) { return std::string{"*"}; },
                        [](const tk::op_div&) { return std::string{"/"}; },
                        [](const tk::op_eq&) { return std::string{"="}; },
                        [](const tk::op_ne&) { return std::string{"!="}; },
                        [](const tk::op_gt&) { return std::string{">"}; },
                        [](const tk::op_lt&) { return std::string{"<"}; },
                        [](const tk::op_arrow&) { return std::string{"->"}; },
                        [](const tk::op_colon&) { return std::string{":"}; },
                        [](const tk::op_dot&) { return std::string{"."}; },
                        [](const tk::lparen&) { return std::string{"("}; },
                        [](const tk::rparen&) { return std::string{")"}; },
                    },
                    value);
}

std::string found_text(const lex_result& current) {
  if (current.has_value()) return "'" + token_text(current->t) + "'";
  if (std::holds_alternative<lex_err_eof>(current.error())) return "end of input";
  return "an invalid character";
}

src_range err_loc(const lex_err& error) noexcept {
  return std::visit([](const auto& value) { return value.loc; }, error);
}

diagnostic lex_err_diag(const lex_err& error) {
  auto [code, message, hint] = std::visit(
      overloaded{
          [](const lex_err_eof&) { return std::tuple{"A001", "unexpected end of input", ""}; },
          [](const lex_err_char&) { return std::tuple{"A001", "unexpected character", ""}; },
          [](const lex_err_glued&) { return std::tuple{"A003", "identifiers cannot start with a digit", ""}; },
      },
      error);
  return {err_loc(error), code, message, hint};
}

[[noreturn]] void fail(diagnostic diagnostic) { throw parse_err{std::move(diagnostic)}; }

class parser {
 public:
  explicit parser(const std::string& source)
      : lex_{source},
        ctx_{std::make_unique<std::pmr::monotonic_buffer_resource>()},
        sema_{ctx_},
        current_{lex_.next()},
        next_{lex_.next()} {}

  parse_result run() && {
    auto expression = parse_expr(0);
    if (current_.has_value())
      fail({current_->loc, "B001", "unexpected token '" + token_text(current_->t) + "' after the top-level expression",
            ""});
    if (auto type = sema_.type_of(expression.term); type && std::holds_alternative<ast::type_arrow>(*type))
      fail({expression.loc, "C009", "top-level expression must have a value type, got '" + type_name(*type) + "'",
            "apply the function to an argument"});
    return {std::move(expression.term), std::move(ctx_)};
  }

 private:
  parsed parse_expr(int precedence) {
    auto left = parse_prefix();
    while (true) {
      if (!current_.has_value()) {
        if (std::holds_alternative<lex_err_eof>(current_.error())) break;
        fail(lex_err_diag(current_.error()));
      }
      if (auto prec = infix_precedence(peek()); prec && *prec > precedence) {
        auto op = peek();
        advance();
        left = parse_infix(std::move(left), std::move(op));
        continue;
      }
      if (is_start_of_expr(peek()) && prec_application > precedence) {
        auto argument = parse_expr(prec_application);
        if (auto fn_type = sema_.type_of(left.term)) {
          auto* arrow = std::get_if<ast::type_arrow>(&*fn_type);
          if (!arrow)
            fail({left.loc, "C002", "cannot apply value of type '" + type_name(*fn_type) + "'",
                  "only functions can be applied"});
          if (auto arg_type = sema_.type_of(argument.term); arg_type && !same_type(*arrow->from, *arg_type))
            fail({argument.loc, "C003",
                  "cannot pass value of type '" + type_name(*arg_type) + "' to parameter of type '" +
                      type_name(*arrow->from) + "'",
                  "pass an argument of the parameter type"});
        }
        auto start = left.loc.begin;
        auto end = argument.loc.end;
        left = {ast::term{ast::appl{make_term(ctx_, std::move(left.term)), make_term(ctx_, std::move(argument.term))}},
                {start, end}};
        continue;
      }
      break;
    }
    return left;
  }

  parsed parse_prefix() {
    if (!current_.has_value()) {
      if (std::holds_alternative<lex_err_eof>(current_.error()))
        fail({err_loc(current_.error()), "B006", "unexpected end of input", "complete the expression"});
      fail(lex_err_diag(current_.error()));
    }
    return std::visit(overloaded{
                          [this](tk::kw_lambda) { return parse_lambda(); },
                          [this](tk::kw_let) { return parse_let(); },
                          [this](tk::kw_if) { return parse_if(); },
                          [this](tk::lparen) { return parse_parenthesized(); },
                          [this](tk::op_minus) -> parsed {
                            auto start = current_->loc.begin;
                            advance();
                            if (current_.has_value()) {
                              if (auto* literal = std::get_if<tk::li_int>(&current_->t)) {
                                long long magnitude = 0;
                                auto [end, error] = std::from_chars(
                                    literal->value.data(), literal->value.data() + literal->value.size(), magnitude);
                                if (error != std::errc{} || end != literal->value.data() + literal->value.size() ||
                                    magnitude > static_cast<long long>(std::numeric_limits<int>::max()) + 1)
                                  fail({current_->loc, "B011", "integer literal is out of range",
                                        "use a value between -2147483648 and 2147483647"});
                                auto end_loc = current_->loc.end;
                                advance();
                                return {ast::term{ast::li_int{static_cast<int>(-magnitude)}}, {start, end_loc}};
                              }
                            }
                            auto operand = parse_expr(prec_unary_minus);
                            auto end = operand.loc.end;
                            return {ast::term{ast::binop{tk::op_minus{}, make_term(ctx_, ast::li_int{0}),
                                                         make_term(ctx_, std::move(operand.term))}},
                                    {start, end}};
                          },
                          [this](auto) { return parse_atom(); },
                      },
                      current_->t);
  }

  parsed parse_atom() {
    auto value = peek();
    auto loc = current_->loc;
    advance();
    return std::visit(
        overloaded{
            [this, loc](tk::id id) -> parsed {
              return {ast::term{ast::var{sema_.resolve_binding_index(loc, id.name)}}, loc};
            },
            [loc](tk::li_int literal) -> parsed {
              int value = 0;
              auto [end, error] =
                  std::from_chars(literal.value.data(), literal.value.data() + literal.value.size(), value);
              if (error != std::errc{} || end != literal.value.data() + literal.value.size())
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

  parsed parse_parenthesized() {
    auto start = current_->loc.begin;
    advance();
    auto expression = parse_expr(0);
    auto end = current_.has_value() ? current_->loc.end : expression.loc.end;
    expect<tk::rparen>("')'");
    expression.loc = {start, end};
    return expression;
  }

  ast::type parse_type() {
    check_current();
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
                                      fail({current_->loc, "B002", "expected a type, found " + found_text(current_),
                                            "types are int, bool, and function types"});
                                    },
                                },
                                peek());
    if (current_.has_value() && std::holds_alternative<tk::op_arrow>(current_->t)) {
      advance();
      return ast::type{ast::type_arrow{make_type(ctx_, std::move(type)), make_type(ctx_, parse_type())}};
    }
    return type;
  }

  parsed parse_lambda() {
    auto start = current_->loc.begin;
    advance();
    check_current();
    auto* id = std::get_if<tk::id>(&peek());
    if (!id)
      fail({current_->loc, "B003", "expected an identifier after '\\', found " + found_text(current_),
            "write \\name : type . body"});
    auto name = id->name;
    advance();
    expect<tk::op_colon>("':'");
    auto param_type = parse_type();
    expect<tk::op_dot>("'.'");
    sema_.push_binding(name, param_type);
    auto body = parse_expr(0);
    sema_.pop_binding();
    auto end = body.loc.end;
    return {ast::term{ast::abst{std::move(param_type), make_term(ctx_, std::move(body.term))}}, {start, end}};
  }

  parsed parse_let() {
    auto start = current_->loc.begin;
    advance();
    check_current();
    auto* id = std::get_if<tk::id>(&peek());
    if (!id)
      fail({current_->loc, "B003", "expected a name after 'let', found " + found_text(current_),
            "write let name = value in body"});
    auto name = id->name;
    advance();
    std::optional<ast::type> declared_type;
    if (current_.has_value() && std::holds_alternative<tk::op_colon>(current_->t)) {
      advance();
      declared_type = parse_type();
    }
    expect<tk::op_eq>("'='");
    auto bound = parse_expr(0);
    auto bound_type = sema_.type_of(bound.term);
    if (!bound_type)
      fail({bound.loc, "C006", "cannot determine the type of the bound expression", "add a type annotation"});
    if (declared_type && !same_type(*declared_type, *bound_type))
      fail({bound.loc, "C015",
            "value has type '" + type_name(*bound_type) + "', expected '" + type_name(*declared_type) + "'",
            "make the value match the annotation"});
    auto binding_type = declared_type ? std::move(*declared_type) : std::move(*bound_type);
    expect<tk::kw_in>("'in'");
    sema_.push_binding(name, binding_type);
    auto body = parse_expr(0);
    sema_.pop_binding();
    auto end = body.loc.end;
    auto abstraction = ast::term{ast::abst{std::move(binding_type), make_term(ctx_, std::move(body.term))}};
    return {ast::term{ast::appl{make_term(ctx_, std::move(abstraction)), make_term(ctx_, std::move(bound.term))}},
            {start, end}};
  }

  parsed parse_if() {
    auto start = current_->loc.begin;
    advance();
    auto condition = parse_expr(0);
    if (auto type = sema_.type_of(condition.term); type && !std::holds_alternative<ast::type_bool>(*type))
      fail({condition.loc, "C004", "if condition must be 'bool', found '" + type_name(*type) + "'", ""});
    expect<tk::kw_then>("'then'");
    auto then_branch = parse_expr(0);
    expect<tk::kw_else>("'else'");
    auto else_branch = parse_expr(0);
    auto then_type = sema_.type_of(then_branch.term);
    auto else_type = sema_.type_of(else_branch.term);
    if (then_type && else_type && !same_type(*then_type, *else_type))
      fail({else_branch.loc, "C005",
            "if branches must have the same type: '" + type_name(*then_type) + "' vs '" + type_name(*else_type) + "'",
            "make both branches produce the same type"});
    auto end = else_branch.loc.end;
    return {
        ast::term{ast::ifexpr{make_term(ctx_, std::move(condition.term)), make_term(ctx_, std::move(then_branch.term)),
                              make_term(ctx_, std::move(else_branch.term))}},
        {start, end}};
  }

  parsed parse_infix(parsed left, token op) {
    int precedence = *infix_precedence(op);
    auto right = parse_expr(precedence);
    auto left_type = sema_.type_of(left.term);
    auto right_type = sema_.type_of(right.term);
    if (left_type && right_type &&
        (!std::holds_alternative<ast::type_int>(*left_type) || !std::holds_alternative<ast::type_int>(*right_type))) {
      bool left_is_int = std::holds_alternative<ast::type_int>(*left_type);
      const auto& bad_type = left_is_int ? *right_type : *left_type;
      fail({left_is_int ? right.loc : left.loc, "C008",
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
    assert(current_.has_value());
    return current_->t;
  }

  void advance() noexcept {
    current_ = next_;
    next_ = lex_.next();
  }

  void check_current() const {
    if (!current_.has_value()) {
      if (std::holds_alternative<lex_err_eof>(current_.error()))
        fail({err_loc(current_.error()), "B006", "unexpected end of input", "complete the expression"});
      fail(lex_err_diag(current_.error()));
    }
  }

  template <class T>
  void expect(std::string_view expected) {
    if (!current_.has_value()) {
      if (std::holds_alternative<lex_err_eof>(current_.error()))
        fail({err_loc(current_.error()), "B005", "expected " + std::string{expected} + ", found end of input", ""});
      fail(lex_err_diag(current_.error()));
    }
    if (!std::holds_alternative<T>(current_->t))
      fail({current_->loc, "B005", "expected " + std::string{expected} + ", found " + found_text(current_), ""});
    advance();
  }

  lexer lex_;
  ast::context ctx_;
  sema sema_;
  lex_result current_;
  lex_result next_;
};

}  // namespace

parse_result parse(const std::string& source) { return parser{source}.run(); }
