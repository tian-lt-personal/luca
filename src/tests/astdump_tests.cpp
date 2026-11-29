#include <gtest/gtest.h>

#include <astdump.hpp>
#include <parser.hpp>

namespace tests {

TEST(AstDumpLiterals, ValuesDumped) {
  EXPECT_EQ(dump(parse("42").first), "li_int value=42\n");
  EXPECT_EQ(dump(parse("-42").first), "li_int value=-42\n");
  EXPECT_EQ(dump(parse("true").first), "li_bool value=true\n");
  EXPECT_EQ(dump(parse("false").first), "li_bool value=false\n");
}

TEST(AstDumpStructure, LambdaAndApplicationDumped) {
  auto result = parse("(\\x : int . x) 1");
  EXPECT_EQ(dump(result.first),
            "appl\n"
            "|-func: abst\n"
            "| |-param_type: int\n"
            "| `-body: var index=0\n"
            "`-arg: li_int value=1\n");
}

TEST(AstDumpStructure, NestedTypesAndConditionalDumped) {
  auto result = parse("(\\f : (int -> bool) . if f 1 then 2 else 3) (\\x : int . x < 4)");
  EXPECT_EQ(dump(result.first),
            "appl\n"
            "|-func: abst\n"
            "| |-param_type: arrow\n"
            "| | |-from: int\n"
            "| | `-to: bool\n"
            "| `-body: ifexpr\n"
            "|   |-cond: appl\n"
            "|   | |-func: var index=0\n"
            "|   | `-arg: li_int value=1\n"
            "|   |-then: li_int value=2\n"
            "|   `-else: li_int value=3\n"
            "`-arg: abst\n"
            "  |-param_type: int\n"
            "  `-body: binop op=<\n"
            "    |-left: var index=0\n"
            "    `-right: li_int value=4\n");
}

TEST(AstDumpStructure, BinaryOperatorsDumped) {
  for (const auto* op : {"+", "-", "*", "/", "=", "!=", ">", "<"}) {
    auto result = parse(std::string{"1 "} + op + " 2");
    EXPECT_EQ(dump(result.first),
              std::string{"binop op="} + op + "\n|-left: li_int value=1\n`-right: li_int value=2\n");
  }
}

TEST(AstDumpStructure, InvalidOperatorIsVisible) {
  ast::term left{ast::li_int{1}};
  ast::term right{ast::li_int{2}};
  ast::term expression{ast::binop{tk::kw_if{}, &left, &right}};
  EXPECT_EQ(dump(expression), "binop op=<unknown>\n|-left: li_int value=1\n`-right: li_int value=2\n");
}

}  // namespace tests
