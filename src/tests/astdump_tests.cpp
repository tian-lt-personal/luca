#include <gtest/gtest.h>

#include <astdump.hpp>
#include <parser.hpp>

namespace tests {

TEST(AstDumpLiterals, ValuesDumped) {
  auto integer = parse("0042");
  EXPECT_EQ(dump(integer.first), "li_int value=42 spelling=0042\n");
  auto negative = parse("-42");
  EXPECT_EQ(dump(negative.first), "unary op=-\n`-operand: li_int value=42 spelling=42\n");
  EXPECT_EQ(dump(parse("true").first), "li_bool value=true\n");
  EXPECT_EQ(dump(parse("false").first), "li_bool value=false\n");
}

TEST(AstDumpStructure, LambdaAndApplicationDumped) {
  auto result = parse("(\\x : int . x) 1");
  EXPECT_EQ(dump(result.first),
            "appl\n"
            "|-func: paren\n"
            "| `-inner: abst name=x\n"
            "|   |-param_type: int\n"
            "|   `-body: var name=x\n"
            "`-arg: li_int value=1 spelling=1\n");
}

TEST(AstDumpStructure, LetTypesAndConditionalDumped) {
  auto result = parse("let f : (int -> bool) = \\x : int . x < 4 in if f 1 then 2 else 3");
  EXPECT_EQ(dump(result.first),
            "let name=f\n"
            "|-annotation: type_paren\n"
            "| `-inner: arrow\n"
            "|   |-from: int\n"
            "|   `-to: bool\n"
            "|-bound: abst name=x\n"
            "| |-param_type: int\n"
            "| `-body: binop op=<\n"
            "|   |-left: var name=x\n"
            "|   `-right: li_int value=4 spelling=4\n"
            "`-body: ifexpr\n"
            "  |-cond: appl\n"
            "  | |-func: var name=f\n"
            "  | `-arg: li_int value=1 spelling=1\n"
            "  |-then: li_int value=2 spelling=2\n"
            "  `-else: li_int value=3 spelling=3\n");
}

TEST(AstDumpStructure, BinaryOperatorsDumped) {
  for (const auto* op : {"+", "-", "*", "/", "=", "!=", ">", "<"}) {
    auto result = parse(std::string{"1 "} + op + " 2");
    EXPECT_EQ(dump(result.first), std::string{"binop op="} + op +
                                      "\n|-left: li_int value=1 spelling=1\n`-right: li_int value=2 spelling=2\n");
  }
}

TEST(AstDumpStructure, InvalidOperatorIsVisible) {
  ast::term left{ast::li_int{1, "1"}};
  ast::term right{ast::li_int{2, "2"}};
  ast::term expression{ast::binop{tk::kw_if{}, &left, &right}};
  EXPECT_EQ(dump(expression),
            "binop op=<unknown>\n|-left: li_int value=1 spelling=1\n`-right: li_int value=2 spelling=2\n");
}

}  // namespace tests
