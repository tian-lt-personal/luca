#include <gtest/gtest.h>

#include <array>
#include <sema.hpp>
#include <string>
#include <string_view>
#include <utility>

namespace tests {
namespace {

program analyze(std::string source) {
  auto parsed = parse(source);
  return elaborate(parsed.first);
}

void expect_error(std::string source, std::string_view code, std::string_view location) {
  try {
    (void)analyze(source);
    FAIL() << "expected semantic error " << code;
  } catch (const sema_err& error) {
    EXPECT_EQ(error.diag.code, code);
    EXPECT_EQ(source.substr(error.diag.loc.begin, error.diag.loc.len()), location);
    EXPECT_FALSE(error.diag.message.empty());
    EXPECT_NE(render(error.diag, source).find('^'), std::string::npos);
  }
}

}  // namespace

TEST(SemanticTypes, ExpressionFormsAndOperators) {
  for (std::string_view source :
       std::array{"0", "(1)", "-1", "1 + 2", "1 - 2", "1 * 2", "1 / 2", "let x = 1 in x", "let x : int = 1 in x",
                  "(\\x : int . x) 1", "if true then 1 else 2", "let x = 1 in let x = x + 1 in x"}) {
    SCOPED_TRACE(source);
    auto result = analyze(std::string{source});
    EXPECT_TRUE(std::holds_alternative<sema::type_int>(result.types.get(result.type)));
  }
  for (std::string_view source :
       std::array{"true", "false", "1 < 2", "2 > 1", "1 = 2", "1 != 2", "true = false", "true != false",
                  "if false then true else false", "(\\x : int . \\x : bool . x) 1 true"}) {
    SCOPED_TRACE(source);
    auto result = analyze(std::string{source});
    EXPECT_TRUE(std::holds_alternative<sema::type_bool>(result.types.get(result.type)));
  }
}

TEST(SemanticTypes, ArenaStartsWithPrimitiveTypes) {
  sema::type_arena arena;
  ASSERT_EQ(arena.size(), 2);
  EXPECT_TRUE(std::holds_alternative<sema::type_int>(arena.get({0})));
  EXPECT_TRUE(std::holds_alternative<sema::type_bool>(arena.get({1})));
}

TEST(SemanticTypes, InterningAndResultLifetime) {
  auto original = analyze("\\f : ((int) -> bool) . \\g : int -> (bool) . g");
  auto saved_id = original.type;
  auto result = std::move(original);
  EXPECT_EQ(saved_id, result.type);
  EXPECT_TRUE(std::holds_alternative<sema::type_arrow>(result.types.get(saved_id)));
  const auto outer = std::get<sema::type_arrow>(result.types.get(result.type));
  const auto inner = std::get<sema::type_arrow>(result.types.get(outer.to));
  EXPECT_EQ(outer.from, inner.from);
  EXPECT_EQ(inner.from, inner.to);
  const auto signature = std::get<sema::type_arrow>(result.types.get(inner.from));
  EXPECT_NE(signature.from, signature.to);
  EXPECT_NE(signature.from, inner.from);
  EXPECT_TRUE(std::holds_alternative<sema::type_int>(result.types.get(signature.from)));
  EXPECT_TRUE(std::holds_alternative<sema::type_bool>(result.types.get(signature.to)));
}

TEST(SemanticTypes, NestedArrowsRemainDistinct) {
  auto result = analyze("\\f : (int -> bool) -> int . \\g : int -> bool -> int . f");
  auto outer = std::get<sema::type_arrow>(result.types.get(result.type));
  auto inner = std::get<sema::type_arrow>(result.types.get(outer.to));
  EXPECT_NE(outer.from, inner.from);
  EXPECT_EQ(outer.from, inner.to);
}

TEST(SemanticTypes, TopLevelFunctionAndFormatting) {
  auto result = analyze("\\x : int . x");
  EXPECT_EQ(result.root.nodes.get(result.root.term).type, result.type);
  EXPECT_TRUE(std::holds_alternative<ir::abst>(result.root.nodes.get(result.root.term).value));
  EXPECT_EQ(sema::format(result.types, result.type), "int -> int");
  auto left = result.types.arrow(result.type, result.types.integer());
  auto right = result.types.arrow(result.types.integer(), result.type);
  EXPECT_EQ(sema::format(result.types, left), "(int -> int) -> int");
  EXPECT_EQ(sema::format(result.types, right), "int -> int -> int");
}

TEST(SemanticBindings, NonrecursiveAndMonomorphic) {
  expect_error("let x = x in x", "C001", "x");
  expect_error("let id = \\x : int . x in id true", "C002", "true");
  auto result = analyze("let x = 1 in let x = x in x");
  EXPECT_TRUE(std::holds_alternative<sema::type_int>(result.types.get(result.type)));
  auto function = analyze("let id : (int) -> int = \\x : int . x in id 1");
  EXPECT_TRUE(std::holds_alternative<sema::type_int>(function.types.get(function.type)));
  auto higher_order = analyze("(\\f : int -> int . f 1) (\\x : int . let y = \\z : bool . z in x)");
  EXPECT_TRUE(std::holds_alternative<sema::type_int>(higher_order.types.get(higher_order.type)));
}

TEST(SemanticErrors, LocatedDiagnostics) {
  expect_error("1 + missing", "C001", "missing");
  expect_error("1 2", "C003", "1");
  expect_error("(\\x : int . x) true", "C002", "true");
  expect_error("let x : bool = 1 in x", "C002", "1");
  expect_error("let f : int -> bool = \\x : int . x in f", "C002", "x");
  expect_error("-true", "C002", "true");
  expect_error("true + 1", "C002", "true");
  expect_error("1 * false", "C002", "false");
  expect_error("false < 1", "C002", "false");
  expect_error("1 > true", "C002", "true");
  expect_error("1 = false", "C002", "false");
  expect_error("(\\x : int . x) = (\\x : int . x)", "C004", "(\\x : int . x)");
  expect_error("if 1 then 2 else 3", "C002", "1");
  expect_error("if true then 2 else false", "C002", "false");
}

TEST(SemanticErrors, ExpectedTypesReachNestedExpressions) {
  expect_error("let x : int = if 1 then 2 else 3 in x", "C002", "1");
  expect_error("let x : int = if true then false else 1 in x", "C002", "false");
  expect_error("let x : int = if true then 1 else false in x", "C002", "false");
  expect_error("let x : int = let y = 1 in (false) in x", "C002", "false");
  expect_error("let f : int -> int = \\x : bool . 1 in f", "C002", "bool");
  expect_error("let f : int -> bool = \\x : int . (x) in f", "C002", "x");
  expect_error("let f : (int -> int) -> int = \\f : (bool -> int) . 1 in f", "C002", "(bool -> int)");
  expect_error("let f : int -> int = if true then (\\x : bool . 1) else (\\x : int . x) in f", "C002", "bool");
}

TEST(SemanticErrors, FunctionTypesUseSharedFormatting) {
  try {
    (void)analyze("let f : int = \\g : int -> int . g in f");
    FAIL() << "expected semantic error";
  } catch (const sema_err& error) {
    EXPECT_EQ(error.diag.message, "type mismatch: expected int, found (int -> int) -> int -> int");
  }
}

TEST(SemanticErrors, MultilineDiagnosticCanBeRendered) {
  const std::string source = "let x = 1 in\n  missing";
  try {
    (void)analyze(source);
    FAIL() << "expected semantic error";
  } catch (const sema_err& error) {
    EXPECT_EQ(render(error.diag, source, "test.luca"),
              "test.luca:2:3: error: unbound name 'missing'\n"
              "    missing\n"
              "    ^~~~~~~\n");
  }
}

}  // namespace tests
