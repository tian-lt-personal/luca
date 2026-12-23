#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "luca/parser.hpp"
#include "luca/utils.hpp"

namespace luca {

namespace {

struct parse_state {
  lexer input;
  std::optional<token> cur;
  std::optional<token> next;
  std::deque<ast::expr> nodes;
  std::size_t expression_depth = 0;
};

// Read ahead only as needed, preserving the first syntax or lexer error.
token peek(parse_state& p) {
  if (!p.cur) p.cur = p.input.next();
  return *p.cur;
}

token peek_next(parse_state& p) {
  peek(p);
  if (!p.next) p.next = p.input.next();
  return *p.next;
}

token take(parse_state& p) {
  auto result = peek(p);
  p.cur = std::exchange(p.next, std::nullopt);
  return result;
}

bool consume(parse_state& p, token_kind kind) {
  if (peek(p).kind != kind) return false;
  take(p);
  return true;
}

[[noreturn]] void fail_expected(parse_state& p, std::string_view description) {
  const auto current = peek(p);
  auto found = current.kind == token_kind::end
                   ? std::string("end of input")
                   : "'" + std::string(p.input.source().substr(current.begin, current.end - current.begin)) + "'";
  throw parse_error(source_range{.begin = current.begin, .end = current.end},
                    "expected " + std::string(description) + ", found " + found);
}

token expect(parse_state& p, token_kind kind, std::string_view description) {
  if (peek(p).kind != kind) fail_expected(p, description);
  return take(p);
}

ast::identifier parse_identifier(parse_state& p) {
  const auto t = expect(p, token_kind::identifier, "an identifier");
  return {.loc = {.begin = t.begin, .end = t.end}};
}

template <class T>
ast::expr& make_expr(parse_state& p, std::size_t begin, std::size_t end, T value) {
  return p.nodes.emplace_back(ast::expr{.loc = {.begin = begin, .end = end}, .value = std::move(value)});
}

ast::expr& parse_expr(parse_state& p);

// The opening parenthesis has already been consumed.
ast::expr& parse_parenthesized(parse_state& p, std::size_t begin) {
  auto& inner = parse_expr(p);
  const auto end = expect(p, token_kind::right_paren, "')'").end;
  return make_expr(p, begin, end, ast::parenthesized_expr{.inner = inner});
}

ast::binder parse_binder(parse_state& p) {
  auto name = parse_identifier(p);
  const auto begin = name.loc.begin;
  expect(p, token_kind::colon, "':'");
  auto& type = parse_expr(p);
  const auto end = type.loc.end;
  return {.name = std::move(name), .type = type, .loc = {.begin = begin, .end = end}};
}

std::vector<ast::binder> parse_binder_sequence(parse_state& p) {
  std::vector<ast::binder> result;
  result.push_back(parse_binder(p));
  while (consume(p, token_kind::comma)) result.push_back(parse_binder(p));
  return result;
}

std::vector<ast::identifier> parse_name_sequence(parse_state& p) {
  std::vector<ast::identifier> result;
  result.push_back(parse_identifier(p));
  while (consume(p, token_kind::comma)) result.push_back(parse_identifier(p));
  return result;
}

// If parentheses are present, empty lists are permitted only for declarations
// whose grammar requires them (functions and theorems).
std::vector<ast::binder> parse_parameters(parse_state& p, bool allow_empty) {
  expect(p, token_kind::left_paren, "'('");
  std::vector<ast::binder> result;
  if (!allow_empty || peek(p).kind != token_kind::right_paren) result = parse_binder_sequence(p);
  expect(p, token_kind::right_paren, "')'");
  return result;
}

std::vector<ast::binder> parse_optional_parameters(parse_state& p) {
  if (peek(p).kind != token_kind::left_paren) return {};
  return parse_parameters(p, false);
}

std::vector<ast::identifier> parse_optional_names(parse_state& p) {
  if (!consume(p, token_kind::left_paren)) return {};
  auto result = parse_name_sequence(p);
  expect(p, token_kind::right_paren, "')'");
  return result;
}

ast::expr& parse_atom(parse_state& p) {
  const auto t = peek(p);
  switch (t.kind) {
    case token_kind::identifier: {
      auto name = parse_identifier(p);
      return make_expr(p, t.begin, t.end, ast::name_expr{.name = std::move(name)});
    }
    case token_kind::integer_literal: {
      take(p);
      return make_expr(p, t.begin, t.end, ast::integer_expr{});
    }
    case token_kind::kw_type:
    case token_kind::kw_prop:
      take(p);
      return make_expr(p, t.begin, t.end,
                       ast::sort_expr{.value = t.kind == token_kind::kw_type ? ast::sort::type : ast::sort::prop});
    case token_kind::left_paren: {
      take(p);
      return parse_parenthesized(p, t.begin);
    }
    default:
      fail_expected(p, "an expression");
  }
}

ast::expr& continue_application(parse_state& p, ast::expr& initial_callee) {
  auto* callee = &initial_callee;
  while (consume(p, token_kind::left_paren)) {
    std::vector<std::reference_wrapper<ast::expr>> arguments;
    arguments.push_back(parse_expr(p));
    while (consume(p, token_kind::comma)) arguments.push_back(parse_expr(p));
    const auto end = expect(p, token_kind::right_paren, "')'").end;
    const auto begin = callee->loc.begin;
    callee = &make_expr(p, begin, end, ast::application_expr{.callee = *callee, .arguments = std::move(arguments)});
  }
  return *callee;
}

ast::expr& parse_application(parse_state& p) { return continue_application(p, parse_atom(p)); }

ast::expr& parse_operand(parse_state& p) {
  std::vector<token> operators;
  while (peek(p).kind == token_kind::plus || peek(p).kind == token_kind::minus) operators.push_back(take(p));
  auto* operand = &parse_application(p);
  for (auto it = operators.rbegin(); it != operators.rend(); ++it)
    operand = &make_expr(p, it->begin, operand->loc.end, ast::unary_expr{.op = it->kind, .operand = *operand});
  return *operand;
}

// The operator grammar has two left-associative levels, as on main.
int precedence(token_kind kind) {
  switch (kind) {
    case token_kind::plus:
    case token_kind::minus:
      return 1;
    case token_kind::star:
    case token_kind::slash:
    case token_kind::percent:
      return 2;
    default:
      return 0;
  }
}

ast::expr& parse_operators(parse_state& p, int minimum);

ast::expr& continue_operators(parse_state& p, ast::expr& initial_left, int minimum) {
  auto* left = &initial_left;
  while (const auto level = precedence(peek(p).kind)) {
    if (level < minimum) break;
    const auto op = take(p);
    auto& right = parse_operators(p, level + 1);
    const auto begin = left->loc.begin;
    const auto end = right.loc.end;
    left = &make_expr(p, begin, end, ast::binary_expr{.op = op.kind, .left = *left, .right = right});
  }
  return *left;
}

ast::expr& parse_operators(parse_state& p, int minimum) { return continue_operators(p, parse_operand(p), minimum); }

ast::expr& parse_function(parse_state& p) {
  const auto begin = take(p).begin;
  auto parameters = parse_parameters(p, false);
  expect(p, token_kind::fat_arrow, "'=>'");
  auto& body = parse_expr(p);
  const auto end = body.loc.end;
  return make_expr(p, begin, end, ast::function_expr{.parameters = std::move(parameters), .body = body});
}

ast::expr& parse_let(parse_state& p) {
  const auto begin = take(p).begin;
  auto binding = parse_binder(p);
  expect(p, token_kind::equals, "'='");
  auto& value = parse_expr(p);
  expect(p, token_kind::kw_in, "'in'");
  auto& body = parse_expr(p);
  const auto end = body.loc.end;
  return make_expr(p, begin, end, ast::let_expr{.binding = std::move(binding), .value = value, .body = body});
}

ast::match_branch parse_branch(parse_state& p) {
  auto name = parse_identifier(p);
  const auto begin = name.loc.begin;
  auto parameters = parse_optional_names(p);
  expect(p, token_kind::fat_arrow, "'=>'");
  auto& body = parse_expr(p);
  const auto end = expect(p, token_kind::semicolon, "';'").end;
  return {
      .ctor = std::move(name), .parameters = std::move(parameters), .body = body, .loc = {.begin = begin, .end = end}};
}

ast::expr& parse_match(parse_state& p) {
  const auto begin = take(p).begin;
  auto& scrutinee = parse_expr(p);
  std::optional<ast::identifier> as_name;
  if (consume(p, token_kind::kw_as)) as_name = parse_identifier(p);
  std::optional<ast::match_in> in;
  if (peek(p).kind == token_kind::kw_in) {
    const auto in_begin = take(p).begin;
    auto family = parse_identifier(p);
    expect(p, token_kind::left_paren, "'('");
    auto indices = parse_name_sequence(p);
    const auto in_end = expect(p, token_kind::right_paren, "')'").end;
    in = ast::match_in{
        .family = std::move(family), .indices = std::move(indices), .loc = {.begin = in_begin, .end = in_end}};
  }
  std::optional<std::reference_wrapper<ast::expr>> return_type;
  if (consume(p, token_kind::kw_return)) return_type = parse_expr(p);
  expect(p, token_kind::left_brace, "'{'");
  std::vector<ast::match_branch> branches;
  while (peek(p).kind != token_kind::right_brace && peek(p).kind != token_kind::end)
    branches.push_back(parse_branch(p));
  const auto end = expect(p, token_kind::right_brace, "'}'").end;
  return make_expr(p, begin, end,
                   ast::match_expr{.scrutinee = scrutinee,
                                   .as_name = std::move(as_name),
                                   .in = std::move(in),
                                   .return_type = return_type,
                                   .branches = std::move(branches)});
}

ast::expr& parse_expr(parse_state& p) {
  detail::nesting_guard<max_expression_nesting> depth{p.expression_depth, [&] {
                                                        const auto current = peek(p);
                                                        return parse_error(
                                                            source_range{.begin = current.begin, .end = current.end},
                                                            "expression nesting limit exceeded");
                                                      }};
  struct arrow_prefix {
    std::size_t begin;
    std::variant<ast::expr*, ast::binder> domain;
  };
  std::vector<arrow_prefix> prefixes;
  ast::expr* result;
  for (;;) {
    const auto current = peek(p);
    switch (current.kind) {
      case token_kind::kw_function:
        result = &parse_function(p);
        break;
      case token_kind::kw_let:
        result = &parse_let(p);
        break;
      case token_kind::kw_match:
        result = &parse_match(p);
        break;
      default: {
        ast::expr* domain;
        if (current.kind == token_kind::left_paren) {
          take(p);
          // After '(', one token of lookahead distinguishes a binder from a group.
          if (peek(p).kind == token_kind::identifier && peek_next(p).kind == token_kind::colon) {
            auto parameter = parse_binder(p);
            expect(p, token_kind::right_paren, "')'");
            expect(p, token_kind::arrow, "'->'");
            prefixes.push_back({.begin = current.begin, .domain = std::move(parameter)});
            continue;
          }
          auto& grouped = parse_parenthesized(p, current.begin);
          domain = &continue_operators(p, continue_application(p, grouped), 1);
        } else {
          domain = &parse_operators(p, 1);
        }
        if (consume(p, token_kind::arrow)) {
          prefixes.push_back({.begin = domain->loc.begin, .domain = domain});
          continue;
        }
        result = domain;
        break;
      }
    }
    break;
  }

  // Fold right, preserving the grammar's right associativity without recursion
  // for long sequences of arrows.
  for (auto it = prefixes.rbegin(); it != prefixes.rend(); ++it) {
    const auto end = result->loc.end;
    if (auto* parameter = std::get_if<ast::binder>(&it->domain))
      result = &make_expr(p, it->begin, end,
                          ast::dependent_arrow_expr{.parameter = std::move(*parameter), .codomain = *result});
    else
      result = &make_expr(p, it->begin, end,
                          ast::arrow_expr{.domain = *std::get<ast::expr*>(it->domain), .codomain = *result});
  }
  return *result;
}

ast::ctor parse_ctor(parse_state& p) {
  auto name = parse_identifier(p);
  const auto begin = name.loc.begin;
  auto parameters = parse_optional_parameters(p);
  std::optional<std::reference_wrapper<ast::expr>> type;
  if (consume(p, token_kind::colon)) type = parse_expr(p);
  const auto end = expect(p, token_kind::semicolon, "';'").end;
  return {
      .name = std::move(name), .parameters = std::move(parameters), .type = type, .loc = {.begin = begin, .end = end}};
}

ast::inductive_dcl parse_inductive(parse_state& p) {
  const auto begin = take(p).begin;
  auto name = parse_identifier(p);
  auto parameters = parse_optional_parameters(p);
  expect(p, token_kind::colon, "':'");
  auto& type = parse_expr(p);
  expect(p, token_kind::left_brace, "'{'");
  std::vector<ast::ctor> ctors;
  while (peek(p).kind != token_kind::right_brace && peek(p).kind != token_kind::end) ctors.push_back(parse_ctor(p));
  expect(p, token_kind::right_brace, "'}'");
  const auto end = expect(p, token_kind::dot, "'.'").end;
  return {.name = std::move(name),
          .parameters = std::move(parameters),
          .type = type,
          .ctors = std::move(ctors),
          .loc = {.begin = begin, .end = end}};
}

std::optional<ast::identifier> parse_decreases(parse_state& p) {
  if (!consume(p, token_kind::kw_decreases)) return std::nullopt;
  return parse_identifier(p);
}

ast::dcl parse_dcl(parse_state& p) {
  const auto keyword = peek(p);
  switch (keyword.kind) {
    case token_kind::kw_inductive:
      return parse_inductive(p);
    case token_kind::kw_test: {
      take(p);
      auto name = parse_identifier(p);
      expect(p, token_kind::equals, "'='");
      auto& body = parse_expr(p);
      const auto end = expect(p, token_kind::dot, "'.'").end;
      return ast::test_dcl{.name = std::move(name), .body = body, .loc = {.begin = keyword.begin, .end = end}};
    }
    case token_kind::kw_function:
    case token_kind::kw_theorem: {
      take(p);
      auto name = parse_identifier(p);
      auto parameters = parse_parameters(p, true);
      expect(p, keyword.kind == token_kind::kw_function ? token_kind::arrow : token_kind::colon,
             keyword.kind == token_kind::kw_function ? "'->'" : "':'");
      auto& type = parse_expr(p);
      auto decreases = parse_decreases(p);
      expect(p, token_kind::equals, "'='");
      auto& body = parse_expr(p);
      const auto end = expect(p, token_kind::dot, "'.'").end;
      if (keyword.kind == token_kind::kw_function)
        return ast::function_dcl{.name = std::move(name),
                                 .parameters = std::move(parameters),
                                 .result_type = type,
                                 .decreases = std::move(decreases),
                                 .body = body,
                                 .loc = {.begin = keyword.begin, .end = end}};
      return ast::theorem_dcl{.name = std::move(name),
                              .parameters = std::move(parameters),
                              .proposition = type,
                              .decreases = std::move(decreases),
                              .body = body,
                              .loc = {.begin = keyword.begin, .end = end}};
    }
    default:
      fail_expected(p, "a declaration");
  }
}

}  // namespace

ast::program parse(std::string source) {
  parse_state p{.input = lexer{std::move(source)}, .cur = {}, .next = {}, .nodes = {}, .expression_depth = 0};
  std::vector<ast::dcl> dcls;
  while (peek(p).kind != token_kind::end) dcls.push_back(parse_dcl(p));
  return ast::program{std::move(dcls), std::move(p.nodes), take_source(std::move(p.input))};
}

}  // namespace luca
