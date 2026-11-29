#include <gtest/gtest.h>

#include <eval.hpp>
#include <parser.hpp>
#include <string>

namespace tests {
namespace {

value evaluate_source(const std::string& source) {
  auto program = parse(source);
  return evaluate(program.first);
}

int evaluate_int(const std::string& source) { return std::get<int>(evaluate_source(source)); }

bool evaluate_bool(const std::string& source) { return std::get<bool>(evaluate_source(source)); }

}  // namespace

TEST(EvalOperators, ArithmeticEvaluates) { EXPECT_EQ(evaluate_int("1 + 2 * 3 - 4"), 3); }

TEST(EvalOperators, ComparisonsProduceBooleans) {
  EXPECT_TRUE(evaluate_bool("3 > 2"));
  EXPECT_FALSE(evaluate_bool("4 = 5"));
  EXPECT_TRUE(evaluate_bool("4 != 5"));
}

TEST(EvalControl, LazyIfSelectsBranch) {
  EXPECT_EQ(evaluate_int("if true then 42 else 1 / 0"), 42);
  EXPECT_EQ(evaluate_int("if false then 1 / 0 else 7"), 7);
}

TEST(EvalFunctions, ClosureCapturesEnvironment) {
  EXPECT_EQ(evaluate_int("let base = 40 in let add = \\x : int . base + x in add 2"), 42);
}

TEST(EvalFunctions, ApplicationEvaluatesLeftToRight) { EXPECT_EQ(evaluate_int("(\\x : int . x * x) (2 + 3)"), 25); }

TEST(EvalErrors, OverflowRaisesError) {
  auto program = parse("2147483647 + 1");
  EXPECT_THROW(evaluate(program.first), eval_err);
}

TEST(EvalErrors, DivideByZeroRaisesError) {
  auto program = parse("1 / 0");
  EXPECT_THROW(evaluate(program.first), eval_err);
}

TEST(EvalErrors, MinDivideRaisesError) {
  auto program = parse("-2147483648 / -1");
  EXPECT_THROW(evaluate(program.first), eval_err);
}

}  // namespace tests
