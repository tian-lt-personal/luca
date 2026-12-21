#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include <gtest/gtest.h>

#include <luca/parser.hpp>

namespace {

namespace ast = luca::ast;
using luca::token_kind;

const ast::expr& test_body(const ast::program& program, std::size_t index = 0) {
  return std::get<ast::test_dcl>(program.dcls.at(index)).body;
}

ast::program parse_body(std::string_view source) { return luca::parse("test example = " + std::string(source) + "."); }

std::string long_binary_chain() {
  std::string source = "test t = a";
  for (int i = 0; i < 100000; ++i) source += "+a";
  return source;
}

std::string long_arrow_chain() {
  std::string source = "test t = ";
  for (int i = 0; i < 50000; ++i) source += "A -> ";
  return source;
}

std::string nested_parentheses(std::size_t count) {
  return "test t = " + std::string(count, '(') + "x" + std::string(count, ')') + ".";
}

template <class T>
const T& node(const ast::expr& expression) {
  return std::get<T>(expression.value);
}

std::string_view name(const ast::program& program, const ast::identifier& identifier) {
  return ast::source_text(program, identifier.loc);
}

std::string_view name(const ast::program& program, const ast::expr& expression) {
  return name(program, node<ast::name_expr>(expression).name);
}

std::string_view integer_text(const ast::program& program, const ast::expr& expression) {
  node<ast::integer_expr>(expression);
  return ast::source_text(program, expression.loc);
}

void expect_range(std::string_view source, ast::source_range loc, std::string_view spelling) {
  ASSERT_LE(loc.begin, loc.end);
  ASSERT_LE(loc.end, source.size());
  EXPECT_EQ(source.substr(loc.begin, loc.end - loc.begin), spelling);
}

void expect_parse_error(std::string_view source, std::size_t offset, std::string_view message) {
  try {
    (void)luca::parse(std::string(source));
    FAIL() << "expected a parse error";
  } catch (const luca::parse_error& error) {
    EXPECT_EQ(error.offset(), offset);
    EXPECT_EQ(error.what(), std::string(message) + " at byte " + std::to_string(offset));
  }
}

TEST(Parser, Parse_WithEmptyAndTriviaOnlyInput_ShouldReturnEmptyProgramSucc) {
  for (std::string_view source : std::array{"", " \t\r\n", "// comment\n// end"}) {
    SCOPED_TRACE(source);
    const auto program = luca::parse(std::string(source));
    EXPECT_TRUE(program.dcls.empty());
    EXPECT_EQ(ast::source_text(program), source);
  }
}

TEST(Parser, Parse_WithGrammarExamples_ShouldBuildSurfaceAstSucc) {
  constexpr std::string_view source = R"(
inductive Maybe(A: Type) : Type {
  None;
  Some(value: A);
}.
inductive Vec(A: Type) : (n: Nat) -> Type {
  Nil : Vec(A, Zero);
  Cons(n: Nat, head: A, tail: Vec(A, n)) : Vec(A, Succ(n));
}.
function negate(b: Bool) -> Bool =
  match b { BFalse => BTrue; BTrue => BFalse; }.
function increment(n: Nat) -> Nat = n + 1.
function flip(n: Nat, xs: Vec(Bool, n)) -> Vec(Bool, n) decreases xs =
  match xs as ys in Vec(k) return Vec(Bool, k) {
    Nil => Nil(Bool);
    Cons(m, b, tail) => Cons(Bool, m, negate(b), flip(m, tail));
  }.
theorem flip_nil() : Eq(Vec(Bool, Zero), flip(Zero, Nil(Bool)), Nil(Bool)) =
  refl(Vec(Bool, Zero), Nil(Bool)).
theorem arithmetic_precedence() : Eq(Int, 2 + 3 * 4, 14) = refl(Int, 14).
theorem negative_division() : Eq(Int, -7 / 3, -2) = refl(Int, -2).
theorem natural_subtraction() : Eq(Nat, 2 - 3, 0) = refl(Nat, 0).
test negate_false_is_true = negate(BFalse).
test flip_true = match flip(Succ(Zero), Cons(Bool, Zero, BTrue, Nil(Bool))) {
  Nil => BFalse;
  Cons(m, b, tail) => negate(b);
}.
)";
  const auto program = luca::parse(std::string(source));
  ASSERT_EQ(program.dcls.size(), 11);
  const auto& maybe = std::get<ast::inductive_dcl>(program.dcls[0]);
  ASSERT_EQ(maybe.ctors.size(), 2);
  EXPECT_FALSE(maybe.ctors[0].type);
  EXPECT_FALSE(maybe.ctors[1].type);
  const auto& vec = std::get<ast::inductive_dcl>(program.dcls[1]);
  EXPECT_EQ(name(program, vec.name), "Vec");
  ASSERT_EQ(vec.parameters.size(), 1);
  EXPECT_EQ(name(program, vec.parameters[0].name), "A");
  EXPECT_EQ(node<ast::sort_expr>(vec.parameters[0].type).value, ast::sort::type);
  const auto& arity = node<ast::dependent_arrow_expr>(vec.type);
  EXPECT_EQ(name(program, arity.parameter.name), "n");
  EXPECT_EQ(name(program, arity.parameter.type), "Nat");
  ASSERT_EQ(vec.ctors.size(), 2);
  EXPECT_EQ(name(program, vec.ctors[0].name), "Nil");
  EXPECT_TRUE(vec.ctors[0].parameters.empty());
  EXPECT_EQ(name(program, vec.ctors[1].name), "Cons");
  ASSERT_EQ(vec.ctors[1].parameters.size(), 3);
  EXPECT_EQ(name(program, vec.ctors[1].parameters[2].name), "tail");
  const auto vec_begin = source.find("inductive Vec");
  expect_range(source, vec.loc, source.substr(vec_begin, source.find('}', vec_begin) + 2 - vec_begin));
  expect_range(source, vec.name.loc, "Vec");
  expect_range(source, vec.parameters[0].loc, "A: Type");
  expect_range(source, vec.type.loc, "(n: Nat) -> Type");
  expect_range(source, arity.parameter.loc, "n: Nat");
  expect_range(source, vec.ctors[0].loc, "Nil : Vec(A, Zero);");

  const auto& flip = std::get<ast::function_dcl>(program.dcls[4]);
  ASSERT_EQ(flip.parameters.size(), 2);
  ASSERT_TRUE(flip.decreases);
  EXPECT_EQ(name(program, *flip.decreases), "xs");
  const auto& match = node<ast::match_expr>(flip.body);
  EXPECT_EQ(name(program, match.scrutinee), "xs");
  ASSERT_TRUE(match.as_name);
  EXPECT_EQ(name(program, *match.as_name), "ys");
  ASSERT_TRUE(match.in);
  ASSERT_TRUE(match.return_type);
  EXPECT_TRUE(std::holds_alternative<ast::application_expr>(match.return_type->get().value));
  EXPECT_EQ(name(program, match.in->family), "Vec");
  ASSERT_EQ(match.in->indices.size(), 1);
  EXPECT_EQ(name(program, match.in->indices[0]), "k");
  expect_range(source, match.in->loc, "in Vec(k)");
  ASSERT_EQ(match.branches.size(), 2);
  EXPECT_EQ(name(program, match.branches[0].ctor), "Nil");
  ASSERT_EQ(match.branches[1].parameters.size(), 3);
  EXPECT_EQ(name(program, match.branches[1].parameters[0]), "m");
  EXPECT_EQ(name(program, match.branches[1].parameters[1]), "b");
  EXPECT_EQ(name(program, match.branches[1].parameters[2]), "tail");
  expect_range(source, match.branches[0].loc, "Nil => Nil(Bool);");
  EXPECT_TRUE(std::holds_alternative<ast::application_expr>(match.branches[1].body.value));

  const auto& theorem = std::get<ast::theorem_dcl>(program.dcls[5]);
  EXPECT_EQ(name(program, theorem.name), "flip_nil");
  EXPECT_TRUE(theorem.parameters.empty());
  EXPECT_FALSE(theorem.decreases);
  EXPECT_TRUE(std::holds_alternative<ast::application_expr>(theorem.proposition.value));
  EXPECT_EQ(name(program, std::get<ast::test_dcl>(program.dcls[10]).name), "flip_true");
}

TEST(Parser, Parse_WithOptionalDclForms_ShouldPreserveContentAndRangesSucc) {
  constexpr std::string_view source = R"(inductive Empty : Prop {}.
inductive One(A: Type) : Type { only(x: A): One(A); }.
function f() -> Type = Prop.
theorem t(x: Type) : Prop decreases x = x.
test _ = 007.)";
  const auto program = luca::parse(std::string(source));
  ASSERT_EQ(program.dcls.size(), 5);
  const auto& empty = std::get<ast::inductive_dcl>(program.dcls[0]);
  EXPECT_TRUE(empty.parameters.empty());
  EXPECT_TRUE(empty.ctors.empty());
  EXPECT_EQ(node<ast::sort_expr>(empty.type).value, ast::sort::prop);
  expect_range(source, empty.loc, "inductive Empty : Prop {}.");
  const auto& one = std::get<ast::inductive_dcl>(program.dcls[1]);
  EXPECT_EQ(name(program, one.ctors[0].parameters[0].name), "x");
  const auto& function = std::get<ast::function_dcl>(program.dcls[2]);
  EXPECT_TRUE(function.parameters.empty());
  EXPECT_FALSE(function.decreases);
  EXPECT_EQ(node<ast::sort_expr>(function.body).value, ast::sort::prop);
  expect_range(source, function.loc, "function f() -> Type = Prop.");
  const auto& theorem = std::get<ast::theorem_dcl>(program.dcls[3]);
  ASSERT_TRUE(theorem.decreases);
  EXPECT_EQ(name(program, *theorem.decreases), "x");
  EXPECT_EQ(name(program, theorem.parameters[0].name), "x");
  expect_range(source, theorem.loc, "theorem t(x: Type) : Prop decreases x = x.");
  const auto& test = std::get<ast::test_dcl>(program.dcls[4]);
  EXPECT_EQ(name(program, test.name), "_");
  EXPECT_EQ(integer_text(program, test.body), "007");
  expect_range(source, test.loc, "test _ = 007.");
}

TEST(Parser, Parse_WithDotTerminatedDcls_ShouldPreserveRangesSucc) {
  constexpr std::string_view source = "inductive X:Type{A:X;B:X;}.function f()->X=A.theorem p():X=A.test t=A.";
  const auto program = luca::parse(std::string(source));
  ASSERT_EQ(program.dcls.size(), 4);
  const auto& inductive = std::get<ast::inductive_dcl>(program.dcls[0]);
  ASSERT_EQ(inductive.ctors.size(), 2);
  expect_range(source, inductive.loc, "inductive X:Type{A:X;B:X;}.");
  expect_range(source, inductive.ctors[0].loc, "A:X;");
  expect_range(source, inductive.ctors[1].loc, "B:X;");
  expect_range(source, std::get<ast::function_dcl>(program.dcls[1]).loc, "function f()->X=A.");
  expect_range(source, std::get<ast::theorem_dcl>(program.dcls[2]).loc, "theorem p():X=A.");
  expect_range(source, std::get<ast::test_dcl>(program.dcls[3]).loc, "test t=A.");
}

TEST(Parser, Parse_WithOptionalConstructorResults_ShouldPreserveAbsenceAndRangesSucc) {
  constexpr std::string_view source = R"(inductive Option(A:Type):Type {
  None;
  Some(value:A);
  Explicit(value:A):Option(A);
}.
inductive Indexed:(n:Nat)->Type { Missing; }.)";
  const auto program = luca::parse(std::string(source));
  ASSERT_EQ(program.dcls.size(), 2);
  const auto& option = std::get<ast::inductive_dcl>(program.dcls[0]);
  ASSERT_EQ(option.ctors.size(), 3);
  EXPECT_FALSE(option.ctors[0].type);
  EXPECT_FALSE(option.ctors[1].type);
  ASSERT_TRUE(option.ctors[2].type);
  EXPECT_TRUE(std::holds_alternative<ast::application_expr>(option.ctors[2].type->get().value));
  expect_range(source, option.ctors[0].loc, "None;");
  expect_range(source, option.ctors[1].loc, "Some(value:A);");
  expect_range(source, option.ctors[2].loc, "Explicit(value:A):Option(A);");
  const auto& indexed = std::get<ast::inductive_dcl>(program.dcls[1]);
  EXPECT_FALSE(indexed.ctors[0].type);  // The parser does not enforce the indexed-family rule.
}

TEST(Parser, Parse_WithOptionalMatchMotive_ShouldPreservePresenceAndScopesSucc) {
  constexpr std::string_view source = R"(test inferred=match xs as ys in Vec(k) { Nil=>x; Cons(n,y,tail)=>y; }.
test explicit=match xs as ys in Vec(k) return Vec(Bool,k) { Nil=>x; Cons(n,y,tail)=>y; }.)";
  const auto program = luca::parse(std::string(source));
  ASSERT_EQ(program.dcls.size(), 2);
  const auto& inferred = node<ast::match_expr>(std::get<ast::test_dcl>(program.dcls[0]).body);
  ASSERT_TRUE(inferred.as_name);
  ASSERT_TRUE(inferred.in);
  EXPECT_EQ(name(program, *inferred.as_name), "ys");
  EXPECT_EQ(name(program, inferred.in->indices[0]), "k");
  EXPECT_FALSE(inferred.return_type);
  const auto& explicit_match = node<ast::match_expr>(std::get<ast::test_dcl>(program.dcls[1]).body);
  ASSERT_TRUE(explicit_match.return_type);
  expect_range(source, explicit_match.return_type->get().loc, "Vec(Bool,k)");
}

TEST(Parser, Parse_WithBraceEndedDcls_ShouldPreserveDotAndRangesSucc) {
  constexpr std::string_view source =
      R"(inductive X:Type{A;B;}.function f(x:X)->X=match x {A=>A;B=>B; }.theorem p():X=match A {A=>A;B=>B; }.
test t=let x:X=A in match x {A=>A;B=>B; }. // trailing comment
test next=A.)";
  const auto program = luca::parse(std::string(source));
  ASSERT_EQ(program.dcls.size(), 5);
  expect_range(source, std::get<ast::inductive_dcl>(program.dcls[0]).loc, "inductive X:Type{A;B;}.");
  expect_range(source, std::get<ast::function_dcl>(program.dcls[1]).loc, "function f(x:X)->X=match x {A=>A;B=>B; }.");
  expect_range(source, std::get<ast::theorem_dcl>(program.dcls[2]).loc, "theorem p():X=match A {A=>A;B=>B; }.");
  expect_range(source, std::get<ast::test_dcl>(program.dcls[3]).loc, "test t=let x:X=A in match x {A=>A;B=>B; }.");
  expect_range(source, std::get<ast::test_dcl>(program.dcls[4]).loc, "test next=A.");
}

TEST(Parser, Parse_WithNestedBraces_ShouldSeparateInductiveAndMatchBodiesSucc) {
  constexpr std::string_view source = R"(inductive X:match b {BFalse=>Type;BTrue=>Type;} {A;}.
test t=match a {A=>match b {BFalse=>BFalse;BTrue=>BTrue;};}.)";
  const auto program = luca::parse(std::string(source));
  ASSERT_EQ(program.dcls.size(), 2);
  const auto& inductive = std::get<ast::inductive_dcl>(program.dcls[0]);
  EXPECT_TRUE(std::holds_alternative<ast::match_expr>(inductive.type.value));
  ASSERT_EQ(inductive.ctors.size(), 1);
  const auto& outer = node<ast::match_expr>(std::get<ast::test_dcl>(program.dcls[1]).body);
  ASSERT_EQ(outer.branches.size(), 1);
  EXPECT_TRUE(std::holds_alternative<ast::match_expr>(outer.branches[0].body.value));
}

TEST(Parser, Parse_WithMissingDeclarationDot_ShouldRejectInputFail) {
  for (std::string_view source :
       std::array{"inductive X:Type{}", "function f()->T=x", "theorem p():T=x", "test t=x",
                  "function f()->T=match x {}", "theorem p():T=match x {}", "test t=match x {}",
                  "test t=let x:T=y in match x {}", "test t=(match x {})", "test t=f(match x {})"}) {
    SCOPED_TRACE(source);
    expect_parse_error(source, source.size(), "expected '.', found end of input");
  }
  constexpr std::string_view next = "test t=x test next=x.";
  expect_parse_error(next, next.find("test", 1), "expected '.', found 'test'");
  constexpr std::string_view next_after_brace = "inductive X:Type{}test next=x.";
  expect_parse_error(next_after_brace, next_after_brace.find("test"), "expected '.', found 'test'");
  constexpr std::string_view next_after_match = "test t=match x {} // comment\nfunction f()->T=x.";
  expect_parse_error(next_after_match, next_after_match.find("function"), "expected '.', found 'function'");
}

TEST(Parser, Parse_WithSemicolonTerminatedDcls_ShouldRejectInputFail) {
  for (std::string_view source : std::array{"function f()->T=x;", "theorem p():T=x;", "test t=x;"}) {
    SCOPED_TRACE(source);
    expect_parse_error(source, source.rfind(';'), "expected '.', found ';'");
  }
  constexpr std::string_view brace_source = "test t=match x return T { C=>x; };";
  expect_parse_error(brace_source, brace_source.rfind(';'), "expected '.', found ';'");
  constexpr std::string_view inductive_source = "inductive X:Type{C;};";
  expect_parse_error(inductive_source, inductive_source.rfind(';'), "expected '.', found ';'");
}

TEST(Parser, Parse_WithDotTerminatedCtor_ShouldRejectInputFail) {
  constexpr std::string_view source = "inductive X:Type{C:X.}";
  expect_parse_error(source, source.find('.'), "expected ';', found '.'");
}

TEST(Parser, Parse_WithDotTerminatedMatchBranch_ShouldRejectInputFail) {
  constexpr std::string_view source = "test t=match x return T { C=>x. }.";
  expect_parse_error(source, source.find('.'), "expected ';', found '.'");
}

TEST(Parser, Parse_WithMixedOperators_ShouldPreservePrecedenceAssociativityAndRangesSucc) {
  constexpr std::string_view source = "test t = 10 - 2 * f(x, y)(z) / +--3 % 4 - 1.";
  const auto program = luca::parse(std::string(source));
  const auto& result = test_body(program);
  expect_range(source, result.loc, "10 - 2 * f(x, y)(z) / +--3 % 4 - 1");
  const auto& last_sub = node<ast::binary_expr>(result);
  EXPECT_EQ(last_sub.op, token_kind::minus);
  EXPECT_EQ(integer_text(program, last_sub.right), "1");
  const auto& first_sub = node<ast::binary_expr>(last_sub.left);
  EXPECT_EQ(first_sub.op, token_kind::minus);
  EXPECT_EQ(integer_text(program, first_sub.left), "10");
  const auto& remainder = node<ast::binary_expr>(first_sub.right);
  EXPECT_EQ(remainder.op, token_kind::percent);
  const auto& division = node<ast::binary_expr>(remainder.left);
  EXPECT_EQ(division.op, token_kind::slash);
  const auto& multiplication = node<ast::binary_expr>(division.left);
  EXPECT_EQ(multiplication.op, token_kind::star);
  const auto& application = node<ast::application_expr>(multiplication.right);
  ASSERT_EQ(application.arguments.size(), 1);
  EXPECT_EQ(name(program, application.arguments[0].get()), "z");
  const auto& first_call = node<ast::application_expr>(application.callee);
  ASSERT_EQ(first_call.arguments.size(), 2);
  EXPECT_EQ(name(program, first_call.callee), "f");
  EXPECT_EQ(name(program, first_call.arguments[0].get()), "x");
  EXPECT_EQ(name(program, first_call.arguments[1].get()), "y");
  expect_range(source, application.callee.loc, "f(x, y)");
  const auto& plus = node<ast::unary_expr>(division.right);
  EXPECT_EQ(plus.op, token_kind::plus);
  const auto& minus1 = node<ast::unary_expr>(plus.operand);
  EXPECT_EQ(minus1.op, token_kind::minus);
  const auto& minus2 = node<ast::unary_expr>(minus1.operand);
  EXPECT_EQ(minus2.op, token_kind::minus);
  EXPECT_EQ(integer_text(program, minus2.operand), "3");
  expect_range(source, division.right.loc, "+--3");
}

TEST(Parser, Parse_WithArithmeticOperators_ShouldPreserveOperatorsAndApplicationPrecedenceSucc) {
  for (const auto& [spelling, kind] :
       std::array{std::pair{"+", token_kind::plus}, std::pair{"-", token_kind::minus}, std::pair{"*", token_kind::star},
                  std::pair{"/", token_kind::slash}, std::pair{"%", token_kind::percent}}) {
    SCOPED_TRACE(spelling);
    const auto program = parse_body(std::string("a ") + spelling + " b");
    const auto& binary = node<ast::binary_expr>(test_body(program));
    EXPECT_EQ(binary.op, kind);
    EXPECT_EQ(name(program, binary.left), "a");
    EXPECT_EQ(name(program, binary.right), "b");
  }
  const auto program = parse_body("-f(x)");
  const auto& unary = node<ast::unary_expr>(test_body(program));
  EXPECT_TRUE(std::holds_alternative<ast::application_expr>(unary.operand.value));
}

TEST(Parser, Parse_WithBinaryOperatorPairs_ShouldRespectPrecedenceAndAssociativitySucc) {
  struct op {
    std::string_view spelling;
    token_kind kind;
    int precedence;
  };
  constexpr std::array operators{op{"+", token_kind::plus, 1}, op{"-", token_kind::minus, 1},
                                 op{"*", token_kind::star, 2}, op{"/", token_kind::slash, 2},
                                 op{"%", token_kind::percent, 2}};
  for (const auto& first : operators) {
    for (const auto& second : operators) {
      const auto source = "a " + std::string(first.spelling) + " b " + std::string(second.spelling) + " c";
      SCOPED_TRACE(source);
      const auto program = parse_body(source);
      const auto& root = node<ast::binary_expr>(test_body(program));
      if (first.precedence >= second.precedence) {
        EXPECT_EQ(root.op, second.kind);
        EXPECT_EQ(name(program, root.right), "c");
        const auto& nested = node<ast::binary_expr>(root.left);
        EXPECT_EQ(nested.op, first.kind);
        EXPECT_EQ(name(program, nested.left), "a");
        EXPECT_EQ(name(program, nested.right), "b");
      } else {
        EXPECT_EQ(root.op, first.kind);
        EXPECT_EQ(name(program, root.left), "a");
        const auto& nested = node<ast::binary_expr>(root.right);
        EXPECT_EQ(nested.op, second.kind);
        EXPECT_EQ(name(program, nested.left), "b");
        EXPECT_EQ(name(program, nested.right), "c");
      }
    }
  }
}

TEST(Parser, Parse_WithArrowsAndParentheses_ShouldPreserveGroupingAndAssociativitySucc) {
  auto program = parse_body("A -> B -> (x: C -> D) -> x");
  const auto& outer = node<ast::arrow_expr>(test_body(program));
  EXPECT_EQ(name(program, outer.domain), "A");
  const auto& inner = node<ast::arrow_expr>(outer.codomain);
  EXPECT_EQ(name(program, inner.domain), "B");
  const auto& dependent = node<ast::dependent_arrow_expr>(inner.codomain);
  EXPECT_EQ(name(program, dependent.parameter.name), "x");
  EXPECT_TRUE(std::holds_alternative<ast::arrow_expr>(dependent.parameter.type.value));
  EXPECT_EQ(name(program, dependent.codomain), "x");

  program = parse_body("((x: A) -> x)(y) + (A -> B)");
  const auto& plus = node<ast::binary_expr>(test_body(program));
  const auto& app = node<ast::application_expr>(plus.left);
  EXPECT_TRUE(std::holds_alternative<ast::dependent_arrow_expr>(node<ast::parenthesized_expr>(app.callee).inner.value));
  EXPECT_TRUE(std::holds_alternative<ast::arrow_expr>(node<ast::parenthesized_expr>(plus.right).inner.value));

  program = parse_body("(x) -> y");
  const auto& arrow = node<ast::arrow_expr>(test_body(program));
  EXPECT_EQ(name(program, node<ast::parenthesized_expr>(arrow.domain).inner), "x");
}

TEST(Parser, Parse_WithArrowFollowedByCompoundExpr_ShouldPreserveStructureSucc) {
  const auto function = parse_body("A -> function(x: T) => x");
  const auto& function_arrow = node<ast::arrow_expr>(test_body(function));
  EXPECT_EQ(name(function, function_arrow.domain), "A");
  EXPECT_TRUE(std::holds_alternative<ast::function_expr>(function_arrow.codomain.value));

  const auto let = parse_body("A -> let x: T = y in x");
  const auto& let_arrow = node<ast::arrow_expr>(test_body(let));
  EXPECT_EQ(name(let, let_arrow.domain), "A");
  EXPECT_TRUE(std::holds_alternative<ast::let_expr>(let_arrow.codomain.value));

  const auto match = parse_body("(x: T) -> match x return T { C => x; }");
  const auto& match_arrow = node<ast::dependent_arrow_expr>(test_body(match));
  EXPECT_EQ(name(match, match_arrow.parameter.name), "x");
  EXPECT_TRUE(std::holds_alternative<ast::match_expr>(match_arrow.codomain.value));
}

TEST(Parser, Parse_WithArrowFollowedByIncompleteCompoundExpr_ShouldRejectInputFail) {
  for (std::string_view expression :
       std::array{"A -> function(x: T) x", "A -> let x: T = y", "(x: T) -> match x return T { C => x }"}) {
    SCOPED_TRACE(expression);
    EXPECT_THROW(parse_body(expression), luca::parse_error);
  }
}

TEST(Parser, Parse_WithGroupedApplicationAndArrow_ShouldRespectPrecedenceSucc) {
  constexpr std::string_view source = "test t = (f)(x, y) * z + w -> (n: T) -> n.";
  const auto program = luca::parse(std::string(source));
  const auto& arrow = node<ast::arrow_expr>(test_body(program));
  const auto& sum = node<ast::binary_expr>(arrow.domain);
  EXPECT_EQ(sum.op, token_kind::plus);
  EXPECT_EQ(name(program, sum.right), "w");
  const auto& product = node<ast::binary_expr>(sum.left);
  EXPECT_EQ(product.op, token_kind::star);
  EXPECT_EQ(name(program, product.right), "z");
  const auto& application = node<ast::application_expr>(product.left);
  EXPECT_EQ(name(program, node<ast::parenthesized_expr>(application.callee).inner), "f");
  ASSERT_EQ(application.arguments.size(), 2);
  EXPECT_EQ(name(program, application.arguments[0].get()), "x");
  EXPECT_EQ(name(program, application.arguments[1].get()), "y");
  expect_range(source, product.left.loc, "(f)(x, y)");
  const auto& dependent = node<ast::dependent_arrow_expr>(arrow.codomain);
  EXPECT_EQ(name(program, dependent.parameter.name), "n");
  EXPECT_EQ(name(program, dependent.parameter.type), "T");
  EXPECT_EQ(name(program, dependent.codomain), "n");
}

TEST(Parser, Parse_WithNestedFunctionLetAndMatch_ShouldPreserveStructureSucc) {
  constexpr std::string_view source =
      "test t = function(a: Type, b: a) => let x: a = match b return a { C => b; } in x.";
  const auto program = luca::parse(std::string(source));
  const auto& function = node<ast::function_expr>(test_body(program));
  ASSERT_EQ(function.parameters.size(), 2);
  EXPECT_EQ(name(program, function.parameters[0].name), "a");
  EXPECT_EQ(name(program, function.parameters[1].name), "b");
  const auto& let = node<ast::let_expr>(function.body);
  EXPECT_EQ(name(program, let.binding.name), "x");
  EXPECT_EQ(name(program, let.binding.type), "a");
  EXPECT_EQ(name(program, let.body), "x");
  const auto& match = node<ast::match_expr>(let.value);
  EXPECT_FALSE(match.as_name);
  EXPECT_FALSE(match.in);
  ASSERT_EQ(match.branches.size(), 1);
  EXPECT_TRUE(match.branches[0].parameters.empty());
  expect_range(source, function.body.loc, "let x: a = match b return a { C => b; } in x");

  const auto nested = parse_body("match let x: T = v in x in Family(i, j) return T {}");
  const auto& nested_match = node<ast::match_expr>(test_body(nested));
  EXPECT_TRUE(std::holds_alternative<ast::let_expr>(nested_match.scrutinee.value));
  ASSERT_TRUE(nested_match.in);
  ASSERT_EQ(nested_match.in->indices.size(), 2);
  EXPECT_EQ(name(nested, nested_match.in->indices[1]), "j");
  EXPECT_TRUE(nested_match.branches.empty());
}

TEST(Parser, Parse_WithTemporarySourceAndLargeInteger_ShouldRetainSpellingSucc) {
  const std::string literal = "000" + std::string(2000, '9');
  auto program = luca::parse("test name_that_outlives_source = " + literal + ".");
  std::string overwrite(4000, 'x');
  auto moved = std::move(program);
  const auto& test = std::get<ast::test_dcl>(moved.dcls[0]);
  EXPECT_EQ(name(moved, test.name), "name_that_outlives_source");
  EXPECT_EQ(integer_text(moved, test.body), literal);
}

TEST(Parser, Parse_WithMovedSource_ShouldRetainSourceSucc) {
  struct example {
    std::string_view source;
    std::string_view identifier;
    std::string_view integer;
  };
  constexpr std::array examples{
      example{.source = "test t=a+1.", .identifier = "a", .integer = "1"},
      example{.source = "test t=long_identifier_name+12345678901234567890.",
              .identifier = "long_identifier_name",
              .integer = "12345678901234567890"},
  };
  for (const auto& [input, identifier, integer] : examples) {
    SCOPED_TRACE(input);
    std::string source(input);
    const auto program = luca::parse(std::move(source));
    source.assign(512, 'x');
    EXPECT_EQ(ast::source_text(program), input);
    const auto& test = std::get<ast::test_dcl>(program.dcls[0]);
    EXPECT_EQ(name(program, test.name), "t");
    const auto& sum = node<ast::binary_expr>(test.body);
    EXPECT_EQ(name(program, sum.left), identifier);
    EXPECT_EQ(integer_text(program, sum.right), integer);
  }
}

TEST(Parser, Parse_WithCommentsAndWhitespace_ShouldRetainSourceSucc) {
  constexpr std::string_view source = "// \xc3\xa9\r\n test t = alpha + 123. // tail\n";
  const auto program = luca::parse(std::string(source));
  EXPECT_EQ(ast::source_text(program), source);
  const auto& test = std::get<ast::test_dcl>(program.dcls[0]);
  EXPECT_EQ(ast::source_text(program, test.body.loc), "alpha + 123");
  const luca::diagnostic diagnostic{.loc = test.body.loc, .message = "problem"};
  EXPECT_EQ(luca::render(diagnostic, ast::source_text(program)),
            "2:11: error: problem\n"
            "   test t = alpha + 123. // tail\n"
            "            ^~~~~~~~~~~\n");
}

TEST(Parser, SourceText_WithInvalidRange_ShouldThrowFail) {
  const auto program = luca::parse("test t=x.");
  const auto size = ast::source_text(program).size();
  EXPECT_EQ(ast::source_text(program, {.begin = size, .end = size}), "");
  EXPECT_THROW((void)ast::source_text(program, {.begin = 2, .end = 1}), std::out_of_range);
  EXPECT_THROW((void)ast::source_text(program, {.begin = 0, .end = size + 1}), std::out_of_range);
  EXPECT_THROW((void)ast::source_text(program, {.begin = size + 1, .end = size + 1}), std::out_of_range);
}

TEST(Parser, Parse_WithMovedInvalidSource_ShouldReportLocationFail) {
  std::string source = "test t = name extra.";
  const auto offset = source.find("extra");
  try {
    (void)luca::parse(std::move(source));
    FAIL() << "expected a parse error";
  } catch (const luca::parse_error& error) {
    EXPECT_EQ(error.offset(), offset);
    EXPECT_EQ(error.diag.message, "expected '.', found 'extra'");
  }
}

TEST(Parser, Parse_WithManyArguments_ShouldPreserveExprReferencesSucc) {
  constexpr std::size_t count = 2048;
  std::string source = "f(";
  for (std::size_t i = 0; i < count; ++i) {
    if (i != 0) source += ", ";
    source += "arg" + std::to_string(i);
  }
  source += ')';

  const auto program = parse_body(source);
  const auto& app = node<ast::application_expr>(test_body(program));
  EXPECT_EQ(name(program, app.callee), "f");
  ASSERT_EQ(app.arguments.size(), count);
  for (std::size_t i = 0; i < count; ++i) EXPECT_EQ(name(program, app.arguments[i].get()), "arg" + std::to_string(i));
}

TEST(Parser, Move_WithParsedSource_ShouldPreserveSourceRangesSucc) {
  struct example {
    std::string_view source;
    std::string_view identifier;
  };
  constexpr std::array examples{
      example{.source = "test t=x.", .identifier = "x"},
      example{.source = "test t=long_identifier_that_does_not_fit_in_a_small_string.",
              .identifier = "long_identifier_that_does_not_fit_in_a_small_string"},
  };
  for (const auto& [input, identifier] : examples) {
    SCOPED_TRACE(input);
    auto initial = luca::parse(std::string(input));
    const auto loc = node<ast::name_expr>(test_body(initial)).name.loc;
    auto moved = std::move(initial);
    EXPECT_EQ(ast::source_text(moved), input);
    EXPECT_EQ(ast::source_text(moved, loc), identifier);

    auto assigned = luca::parse("test t=discarded.");
    assigned = std::move(moved);
    EXPECT_EQ(ast::source_text(assigned), input);
    EXPECT_EQ(ast::source_text(assigned, loc), identifier);
    auto& alias = assigned;
    assigned = std::move(alias);
    EXPECT_EQ(ast::source_text(assigned), input);
    EXPECT_EQ(ast::source_text(assigned, loc), identifier);
  }
}

TEST(Parser, Move_WithParsedProgram_ShouldPreserveExprReferencesSucc) {
  const ast::expr* original = nullptr;
  const ast::expr* original_callee = nullptr;
  const ast::expr* original_argument = nullptr;
  std::optional<ast::program> moved;
  {
    auto initial = parse_body("f(x + 1)");
    original = &std::get<ast::test_dcl>(initial.dcls[0]).body;
    const auto& app = node<ast::application_expr>(*original);
    ASSERT_EQ(app.arguments.size(), 1);
    original_callee = &app.callee;
    original_argument = &app.arguments[0].get();
    moved.emplace(std::move(initial));
  }
  EXPECT_EQ(&test_body(*moved), original);
  const auto& app = node<ast::application_expr>(*original);
  ASSERT_EQ(app.arguments.size(), 1);
  EXPECT_EQ(&app.callee, original_callee);
  EXPECT_EQ(&app.arguments[0].get(), original_argument);
  EXPECT_EQ(name(*moved, app.callee), "f");
  EXPECT_EQ(name(*moved, node<ast::binary_expr>(app.arguments[0].get()).left), "x");

  auto assigned = parse_body("discarded");
  assigned = std::move(*moved);
  EXPECT_EQ(&test_body(assigned), original);
  const auto& assigned_app = node<ast::application_expr>(test_body(assigned));
  ASSERT_EQ(assigned_app.arguments.size(), 1);
  EXPECT_EQ(&assigned_app.callee, original_callee);
  EXPECT_EQ(&assigned_app.arguments[0].get(), original_argument);
  EXPECT_EQ(name(assigned, assigned_app.callee), "f");
  auto& alias = assigned;
  assigned = std::move(alias);
  EXPECT_EQ(&test_body(assigned), original);
  EXPECT_EQ(name(assigned, node<ast::application_expr>(*original).callee), "f");
}

TEST(Parser, Move_WithOptionalExprReferences_ShouldPreserveThemSucc) {
  auto initial = luca::parse("inductive X:Type{C:X;D;}. test t=match x return X {C=>x;D=>x;}.");
  const auto& ctor = std::get<ast::inductive_dcl>(initial.dcls[0]).ctors[0];
  const auto& match = node<ast::match_expr>(std::get<ast::test_dcl>(initial.dcls[1]).body);
  ASSERT_TRUE(ctor.type);
  ASSERT_TRUE(match.return_type);
  const auto* result_type = &ctor.type->get();
  const auto* motive = &match.return_type->get();

  auto moved = std::move(initial);
  const auto& moved_ctor = std::get<ast::inductive_dcl>(moved.dcls[0]).ctors[0];
  const auto& moved_match = node<ast::match_expr>(std::get<ast::test_dcl>(moved.dcls[1]).body);
  ASSERT_TRUE(moved_ctor.type);
  ASSERT_TRUE(moved_match.return_type);
  EXPECT_EQ(&moved_ctor.type->get(), result_type);
  EXPECT_EQ(&moved_match.return_type->get(), motive);
  EXPECT_EQ(name(moved, *result_type), "X");
  EXPECT_EQ(name(moved, *motive), "X");
}

TEST(Parser, Parse_WithLongBinaryChain_ShouldBuildAstSucc) {
  const auto program = luca::parse(long_binary_chain() + ".");
  EXPECT_TRUE(std::holds_alternative<ast::binary_expr>(test_body(program).value));
}

TEST(Parser, Parse_WithLongBinaryChainMissingOperand_ShouldRejectInputFail) {
  EXPECT_THROW((void)luca::parse(long_binary_chain() + "+."), luca::parse_error);
}

TEST(Parser, Parse_WithLongUnaryAndArrowChains_ShouldBuildAstSucc) {
  {
    const auto unary = luca::parse("test t = " + std::string(50000, '-') + "x.");
    EXPECT_TRUE(std::holds_alternative<ast::unary_expr>(test_body(unary).value));
  }
  const auto arrow = luca::parse(long_arrow_chain() + "A.");
  EXPECT_TRUE(std::holds_alternative<ast::arrow_expr>(test_body(arrow).value));
}

TEST(Parser, Parse_WithLongUnaryAndArrowChainsMissingOperands_ShouldRejectInputFail) {
  EXPECT_THROW((void)luca::parse("test t = " + std::string(50000, '-') + "."), luca::parse_error);
  EXPECT_THROW((void)luca::parse(long_arrow_chain() + "."), luca::parse_error);
}

TEST(Parser, Parse_WithSemanticallyInvalidExpressions_ShouldBuildAstSucc) {
  for (std::string_view expression : std::array{"missing", "1(2)", "Type + Prop", "-Type", "function(x: x) => x",
                                                "let x: Prop = 1 in missing", "match 0 return Prop {}", "x -> 123"}) {
    SCOPED_TRACE(expression);
    EXPECT_NO_THROW(parse_body(expression));
  }
}

TEST(Parser, Parse_WithMissingRequiredSyntax_ShouldReportLocationFail) {
  struct example {
    std::string_view source;
    std::string_view marker;
    std::string_view message;
  };
  constexpr std::array examples{
      example{"name", "name", "expected a declaration, found 'name'"},
      example{";", ";", "expected a declaration, found ';'"},
      example{"test = x.", "=", "expected an identifier, found '='"},
      example{"test x y.", "y", "expected '=', found 'y'"},
      example{"test x = .", ".", "expected an expression, found '.'"},
      example{"test x = y", "", "expected '.', found end of input"},
      example{"function f -> T = x.", "->", "expected '(', found '->'"},
      example{"function f() : T = x.", ":", "expected '->', found ':'"},
      example{"theorem t() -> T = x.", "->", "expected ':', found '->'"},
      example{"function f(x T) -> T = x.", "T", "expected ':', found 'T'"},
      example{"function f(x: ) -> T = x.", ")", "expected an expression, found ')'"},
      example{"function f() -> T decreases = x.", "=", "expected an identifier, found '='"},
      example{"inductive X Type {}", "Type", "expected ':', found 'Type'"},
      example{"inductive X : Type { C : X }", "}", "expected ';', found '}'"},
      example{"inductive X : Type { C : ; }", ";", "expected an expression, found ';'"},
      example{"inductive X : Type {", "", "expected '}', found end of input"},
      example{"test x = (a.", ".", "expected ')', found '.'"},
      example{"test x = (a. @", ".", "expected ')', found '.'"},
      example{"test x = (a", "", "expected ')', found end of input"},
      example{"test x = (a + ).", ")", "expected an expression, found ')'"},
      example{"test x = (a: T).", ".", "expected '->', found '.'"},
      example{"test x = (a: T)(b).", "(b)", "expected '->', found '('"},
      example{"test x = . @", ".", "expected an expression, found '.'"},
      example{"test x = a -> .", ".", "expected an expression, found '.'"},
      example{"test x = function(a: T) x.", "x.", "expected '=>', found 'x'"},
      example{"test x = let a: T = b a.", "a.", "expected 'in', found 'a'"},
      example{"test x = match a return {} .", "{", "expected an expression, found '{'"},
      example{"test x = match a return T { C => x } .", "}", "expected ';', found '}'"},
      example{"test x = match a return T { C => x;", "", "expected '}', found end of input"},
  };
  for (const auto& [source, marker, message] : examples) {
    SCOPED_TRACE(source);
    const auto offset = marker.empty() ? source.size() : source.find(marker);
    ASSERT_NE(offset, std::string_view::npos);
    expect_parse_error(source, offset, message);
  }
}

TEST(Parser, Parse_WithInvalidListsAndDelimiters_ShouldRejectInputFail) {
  constexpr std::array invalid{
      "inductive X() : Type {}.",
      "inductive X : Type { C() : X; }.",
      "function f(x: T,) -> T = x.",
      "theorem t(,x: T) : T = x.",
      "test x = f().",
      "test x = f(a,).",
      "test x = f(,a).",
      "test x = function() => y.",
      "test x = function(a: T,) => y.",
      "test x = let a = b in a.",
      "test x = match a in Family() return T {}.",
      "test x = match a in Family(i,) return T {}.",
      "test x = match a return T { C() => y; }.",
      "test x = match a return T { C(i,) => y; }.",
      "test x = match a return T { C => y }.",
      "test x = (a, b).",
      "test x = a b.",
      "test x = a +.",
      "test x = a. unexpected",
      "test x = function(a: T) => a +.",
      "test x = (a: T, b: T) -> T.",
  };
  for (std::string_view source : invalid) {
    SCOPED_TRACE(source);
    EXPECT_THROW((void)luca::parse(std::string(source)), luca::parse_error);
  }
}

TEST(Parser, Parse_WithMaximumNesting_ShouldBuildAstSucc) {
  EXPECT_NO_THROW((void)luca::parse(nested_parentheses(luca::max_expression_nesting - 1)));
}

TEST(Parser, Parse_WithExcessiveNesting_ShouldRejectInputFail) {
  constexpr std::string_view prefix = "test t = ";
  expect_parse_error(nested_parentheses(luca::max_expression_nesting), prefix.size() + luca::max_expression_nesting,
                     "expression nesting limit exceeded");

  std::string lambdas = "test t = ";
  for (std::size_t i = 0; i < luca::max_expression_nesting; ++i) lambdas += "function(x: T) => ";
  EXPECT_THROW((void)luca::parse(lambdas + "x."), luca::parse_error);
}

TEST(Parser, Parse_WithLexerErrors_ShouldPropagateExceptionsFail) {
  for (const auto& [source, offset] :
       std::array{std::pair{std::string("@"), std::size_t{0}}, std::pair{std::string("test x = a. @"), std::size_t{12}},
                  std::pair{std::string("test x = \xff."), std::size_t{9}},
                  std::pair{std::string("test x = (a @"), std::size_t{12}},
                  std::pair{std::string("// \xff"), std::size_t{3}}}) {
    SCOPED_TRACE(testing::PrintToString(source));
    try {
      (void)luca::parse(source);
      FAIL() << "expected lexer_error";
    } catch (const luca::lexer_error& error) {
      EXPECT_EQ(error.offset(), offset);
    }
  }
}

}  // namespace
