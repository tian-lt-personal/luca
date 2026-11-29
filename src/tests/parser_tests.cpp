#include <gtest/gtest.h>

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

}  // namespace

TEST(ParserLiterals, BasicLiteralsParsed) {
  auto integer = parse("42");
  EXPECT_EQ(std::get<ast::li_int>(integer.first).value, 42);
  auto boolean = parse("true");
  EXPECT_TRUE(std::get<ast::li_bool>(boolean.first).value);
}

TEST(ParserBindings, LambdaIndicesResolved) {
  auto result = parse("(\\x : int . \\y : bool . x) 1 false");
  const auto& application = std::get<ast::appl>(result.first);
  const auto& partial_application = std::get<ast::appl>(*application.func);
  const auto& outer = std::get<ast::abst>(*partial_application.func);
  const auto& inner = std::get<ast::abst>(*outer.body);
  EXPECT_TRUE(std::holds_alternative<ast::type_bool>(inner.param_type));
  EXPECT_EQ(std::get<ast::var>(*inner.body).index, 1);
}

TEST(ParserBindings, LetDesugaredToApplication) {
  auto result = parse("let x = 5 in x");
  const auto& application = std::get<ast::appl>(result.first);
  EXPECT_TRUE(std::holds_alternative<ast::abst>(*application.func));
  EXPECT_EQ(std::get<ast::li_int>(*application.arg).value, 5);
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
  EXPECT_TRUE(std::holds_alternative<ast::binop>(*left.right));
}

TEST(ParserControl, AnnotatedLetIfParsed) {
  auto result = parse("let x : int = 5 in if x < 10 then x else 0");
  EXPECT_TRUE(std::holds_alternative<ast::appl>(result.first));
}

TEST(ParserErrors, UnknownNameRejected) { expect_parse_error("missing", "C001"); }

TEST(ParserErrors, ApplicationTypeMismatchRejected) {
  expect_parse_error("1 2", "C002");
  expect_parse_error("(\\x : int . x) true", "C003");
}

TEST(ParserErrors, OperatorTypeMismatchRejected) { expect_parse_error("true + 1", "C008"); }

TEST(ParserErrors, IfTypeMismatchRejected) {
  expect_parse_error("if 1 then 2 else 3", "C004");
  expect_parse_error("if true then 2 else false", "C005");
}

TEST(ParserErrors, LetAnnotationMismatchRejected) { expect_parse_error("let x : bool = 1 in x", "C015"); }

TEST(ParserErrors, TopLevelFunctionRejected) { expect_parse_error("\\x : int . x", "C009"); }

TEST(ParserErrors, RemovedSyntaxRejected) {
  expect_parse_error("type number = Number of int\n1", "C001");
  expect_parse_error("match 1 with Number n . n", "C001");
  expect_parse_error("import \"other.luca\" in 1", "C001");
  expect_parse_error("fix 1", "C001");
  expect_parse_error("(1, 2)", "A001");
}

TEST(ParserErrors, OutOfRangeIntegerRejected) { expect_parse_error("2147483648", "B011"); }

TEST(ParserLiterals, MinimumIntegerAccepted) {
  auto result = parse("-2147483648");
  EXPECT_EQ(std::get<ast::li_int>(result.first).value, std::numeric_limits<int>::min());
}

TEST(ParserErrors, TrailingTokensRejected) { expect_parse_error("1 2 3", "C002"); }

TEST(ParserErrors, IncompleteTypeRejected) { expect_parse_error("\\x :", "B006"); }

}  // namespace tests
