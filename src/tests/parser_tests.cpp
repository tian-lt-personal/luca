#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <limits>
#include <parser.hpp>
#include <string>
#include <string_view>

namespace tests {
namespace {

void expect_parse_error(std::string source, std::string_view code) {
  try {
    auto result = parse(source);
    (void)result;
    FAIL() << "expected parse error " << code;
  } catch (const parse_err& error) {
    EXPECT_EQ(error.diag.code, code) << error.what();
  }
}

const ast::term& unparen(const ast::term& term) { return *std::get<ast::paren>(term).inner; }

}  // namespace

TEST(ParserLiterals, BasicLiteralsParsed) {
  auto integer = parse("0042");
  EXPECT_EQ(std::get<ast::li_int>(integer.first).value, 42);
  EXPECT_TRUE(std::get<ast::li_bool>(parse("true").first).value);
}

TEST(ParserLocations, ExpressionRangesAreRetainedOnEveryNode) {
  auto result = parse("  (1 + -2) true");
  EXPECT_EQ(result.first.loc, (src_range{2, 15}));
  const auto& app = std::get<ast::appl>(result.first);
  EXPECT_EQ(app.func->loc, (src_range{2, 10}));
  EXPECT_EQ(app.arg->loc, (src_range{11, 15}));
  const auto& grouped = std::get<ast::paren>(*app.func);
  EXPECT_EQ(grouped.inner->loc, (src_range{3, 9}));
  const auto& sum = std::get<ast::binop>(*grouped.inner);
  EXPECT_EQ(sum.left->loc, (src_range{3, 4}));
  EXPECT_EQ(sum.right->loc, (src_range{7, 9}));
  EXPECT_EQ(std::get<ast::unary>(*sum.right).operand->loc, (src_range{8, 9}));
}

TEST(ParserBindings, NamesAndShadowingPreserved) {
  auto result = parse("(\\x : int . \\x : bool . x) missing");
  const auto& application = std::get<ast::appl>(result.first);
  const auto& outer = std::get<ast::abst>(unparen(*application.func));
  const auto& inner = std::get<ast::abst>(*outer.body);
  EXPECT_EQ(outer.name, "x");
  EXPECT_EQ(inner.name, "x");
  EXPECT_TRUE(std::holds_alternative<ast::type_bool>(inner.param_type));
  EXPECT_EQ(std::get<ast::var>(*inner.body).name, "x");
  EXPECT_EQ(std::get<ast::var>(*application.arg).name, "missing");
}

TEST(ParserBindings, LambdaIsAnIdentifier) {
  auto result = parse("let lambda = 1 in lambda");
  const auto& binding = std::get<ast::let_expr>(result.first);
  EXPECT_EQ(binding.name, "lambda");
  EXPECT_EQ(std::get<ast::var>(*binding.body).name, "lambda");
  expect_parse_error("lambda x : int . x", "B001");
}

TEST(ParserPrecedence, SubtractionNeedsNoWhitespace) {
  auto result = parse("x-1-y");
  const auto& subtraction = std::get<ast::binop>(result.first);
  EXPECT_TRUE(std::holds_alternative<tk::op_minus>(subtraction.op));
  EXPECT_EQ(std::get<ast::var>(*subtraction.right).name, "y");
  const auto& left = std::get<ast::binop>(*subtraction.left);
  EXPECT_EQ(std::get<ast::var>(*left.left).name, "x");
  EXPECT_EQ(std::get<ast::li_int>(*left.right).value, 1);
}

TEST(ParserBindings, LetAndAnnotationsPreserved) {
  auto result = parse("let x : (int -> bool) = y in let x = x in x");
  const auto& outer = std::get<ast::let_expr>(result.first);
  EXPECT_EQ(outer.name, "x");
  ASSERT_TRUE(outer.annotation);
  const auto& grouping = std::get<ast::type_paren>(*outer.annotation);
  EXPECT_TRUE(std::holds_alternative<ast::type_arrow>(*grouping.inner));
  EXPECT_EQ(std::get<ast::var>(*outer.bound).name, "y");
  const auto& inner = std::get<ast::let_expr>(*outer.body);
  EXPECT_EQ(inner.name, "x");
  EXPECT_FALSE(inner.annotation);
  EXPECT_EQ(std::get<ast::var>(*inner.bound).name, "x");
  EXPECT_EQ(std::get<ast::var>(*inner.body).name, "x");
}

TEST(ParserBindings, NamesOutliveSource) {
  auto result = parse(std::string{"let long_identifier = 00042 in long_identifier"});
  std::string overwrite(1000, 'z');
  const auto& binding = std::get<ast::let_expr>(result.first);
  EXPECT_EQ(binding.name, "long_identifier");
  EXPECT_EQ(std::get<ast::var>(*binding.body).name, "long_identifier");
  EXPECT_EQ(std::get<ast::li_int>(*binding.bound).value, 42);
}

TEST(ParserPrecedence, ApplicationBindsTightly) {
  auto result = parse("(\\x : int . x * x) 3 + 1");
  const auto& addition = std::get<ast::binop>(result.first);
  EXPECT_TRUE(std::holds_alternative<tk::op_plus>(addition.op));
  EXPECT_TRUE(std::holds_alternative<ast::appl>(*addition.left));
  EXPECT_EQ(std::get<ast::li_int>(*addition.right).value, 1);
}

TEST(ParserPrecedence, ArithmeticAssociatesCorrectly) {
  auto result = parse("10 - 2 * 3 - 1");
  const auto& subtraction = std::get<ast::binop>(result.first);
  EXPECT_TRUE(std::holds_alternative<tk::op_minus>(subtraction.op));
  const auto& left = std::get<ast::binop>(*subtraction.left);
  EXPECT_TRUE(std::holds_alternative<tk::op_minus>(left.op));
  EXPECT_TRUE(std::holds_alternative<tk::op_mul>(std::get<ast::binop>(*left.right).op));
}

TEST(ParserPrecedence, DivisionAndComparisonAssociateLeft) {
  auto division = parse("24 / 4 / 2");
  EXPECT_TRUE(std::holds_alternative<tk::op_div>(std::get<ast::binop>(*std::get<ast::binop>(division.first).left).op));
  auto comparison = parse("1 < 2 < 3");
  const auto& outer = std::get<ast::binop>(comparison.first);
  EXPECT_TRUE(std::holds_alternative<tk::op_lt>(outer.op));
  EXPECT_TRUE(std::holds_alternative<tk::op_lt>(std::get<ast::binop>(*outer.left).op));
}

TEST(ParserPrecedence, ComparisonBindsLessTightlyThanArithmetic) {
  auto result = parse("1 + 2 * 3 < 10 - 4 / 2");
  const auto& comparison = std::get<ast::binop>(result.first);
  EXPECT_TRUE(std::holds_alternative<tk::op_lt>(comparison.op));
  const auto& addition = std::get<ast::binop>(*comparison.left);
  EXPECT_TRUE(std::holds_alternative<tk::op_plus>(addition.op));
  EXPECT_TRUE(std::holds_alternative<tk::op_mul>(std::get<ast::binop>(*addition.right).op));
  const auto& subtraction = std::get<ast::binop>(*comparison.right);
  EXPECT_TRUE(std::holds_alternative<tk::op_minus>(subtraction.op));
  EXPECT_TRUE(std::holds_alternative<tk::op_div>(std::get<ast::binop>(*subtraction.right).op));
}

TEST(ParserPrecedence, ApplicationBindsMoreTightlyThanUnaryMinus) {
  auto result = parse("-f 2 * 3");
  const auto& multiplication = std::get<ast::binop>(result.first);
  const auto& negation = std::get<ast::unary>(*multiplication.left);
  EXPECT_TRUE(std::holds_alternative<tk::op_minus>(negation.op));
  EXPECT_TRUE(std::holds_alternative<ast::appl>(*negation.operand));
  auto literal_application = parse("-42 x");
  EXPECT_TRUE(std::holds_alternative<ast::appl>(*std::get<ast::unary>(literal_application.first).operand));
}

TEST(ParserPrecedence, FunctionTypesAssociateRight) {
  auto result = parse("\\f : int -> bool -> int . f");
  const auto& type = std::get<ast::type_arrow>(std::get<ast::abst>(result.first).param_type);
  EXPECT_TRUE(std::holds_alternative<ast::type_int>(*type.from));
  const auto& result_type = std::get<ast::type_arrow>(*type.to);
  EXPECT_TRUE(std::holds_alternative<ast::type_bool>(*result_type.from));
  EXPECT_TRUE(std::holds_alternative<ast::type_int>(*result_type.to));
}

TEST(ParserControl, AnnotatedLetIfParsed) {
  auto result = parse("let x : int = 5 in if x < 10 then x else 0");
  const auto& let = std::get<ast::let_expr>(result.first);
  ASSERT_TRUE(let.annotation);
  EXPECT_TRUE(std::holds_alternative<ast::type_int>(*let.annotation));
  EXPECT_TRUE(std::holds_alternative<ast::ifexpr>(*let.body));
}

TEST(ParserSyntax, SemanticallyInvalidExpressionsStillParse) {
  for (std::string_view source : std::array{"missing", "1 2", "(\\x : int . x) true", "true + 1", "-true",
                                            "if 1 then 2 else false", "let x : bool = 1 in x", "\\x : int . x"}) {
    SCOPED_TRACE(source);
    EXPECT_NO_THROW((void)parse(std::string{source}));
  }
}

TEST(ParserLiterals, UnaryMinusAndLargestIntegerPreserved) {
  auto result = parse("-2147483647");
  const auto& negation = std::get<ast::unary>(result.first);
  EXPECT_TRUE(std::holds_alternative<tk::op_minus>(negation.op));
  EXPECT_EQ(std::get<ast::li_int>(*negation.operand).value, 2147483647);
  EXPECT_EQ(std::get<ast::li_int>(parse("2147483647").first).value, std::numeric_limits<std::int32_t>::max());
  auto minimum = parse("-2147483648");
  EXPECT_EQ(std::get<ast::li_int>(minimum.first).value, std::numeric_limits<std::int32_t>::min());
  EXPECT_EQ(minimum.first.loc, (src_range{0, 11}));
  EXPECT_EQ(std::get<ast::li_int>(parse("-0002147483648").first).value, std::numeric_limits<std::int32_t>::min());
}

TEST(ParserErrors, SyntaxAndRangeErrors) {
  expect_parse_error("2147483648", "B011");
  expect_parse_error("-(2147483648)", "B011");
  expect_parse_error("-2147483649", "B011");
  expect_parse_error("-2147483648 x", "B011");
  expect_parse_error("999999999999999999999999999999999999", "B011");
  expect_parse_error("(1, 2)", "A001");
  expect_parse_error("1 then 2", "B001");
  expect_parse_error("\\x :", "B006");
  expect_parse_error("let = 1 in 2", "B003");
  expect_parse_error("if true then 1", "B005");
}

}  // namespace tests
