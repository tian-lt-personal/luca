#include <gtest/gtest.h>

#include <astdump.hpp>
#include <nlohmann/json.hpp>
#include <parser.hpp>

namespace tests {

TEST(AstDumpLiterals, IntegerLiteralDumped) {
  auto result = parse("42");
  EXPECT_EQ(dump(result.first), (nlohmann::json{{"li_int", {{"value", 42}}}}));
}

TEST(AstDumpLiterals, BooleanLiteralDumped) {
  auto result = parse("true");
  EXPECT_EQ(dump(result.first), (nlohmann::json{{"li_bool", {{"value", true}}}}));
}

TEST(AstDumpStructure, LambdaDumped) {
  auto result = parse("(\\x : int . x) 1");
  auto expected = nlohmann::json::parse(
      R"({"appl":{"func":{"abst":{"param_type":{"int":{}},"body":{"var":{"index":0}}}},"arg":{"li_int":{"value":1}}}})");
  EXPECT_EQ(dump(result.first), expected);
}

TEST(AstDumpStructure, BinaryOperatorDumped) {
  auto result = parse("1 + 2");
  auto json = dump(result.first);
  EXPECT_EQ(json["binop"]["op"], "+");
  EXPECT_EQ(json["binop"]["left"]["li_int"]["value"], 1);
  EXPECT_EQ(json["binop"]["right"]["li_int"]["value"], 2);
}

TEST(AstDumpStructure, UnoptimizedTreePreserved) {
  auto result = parse("1 + 2");
  EXPECT_TRUE(std::holds_alternative<ast::binop>(result.first));
}

}  // namespace tests
