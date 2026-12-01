#include <gtest/gtest.h>

#include <dump.hpp>
#include <parser.hpp>
#include <sema.hpp>

namespace tests {

TEST(AstDumpLiterals, ValuesDumped) {
  auto integer = parse("0042");
  EXPECT_EQ(dump(integer.first), "li_int value=42\n");
  auto negative = parse("-42");
  EXPECT_EQ(dump(negative.first), "unary op=-\n`-operand: li_int value=42\n");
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
            "`-arg: li_int value=1\n");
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
            "|   `-right: li_int value=4\n"
            "`-body: ifexpr\n"
            "  |-cond: appl\n"
            "  | |-func: var name=f\n"
            "  | `-arg: li_int value=1\n"
            "  |-then: li_int value=2\n"
            "  `-else: li_int value=3\n");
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

TEST(IrDump, TypesAndShadowedBindings) {
  auto parsed = parse("let x = 1 in let x = x + 1 in x");
  auto result = elaborate(parsed.first);
  EXPECT_EQ(dump(result.root, result.types),
            "let type=int binding=x#0:int\n"
            "|-bound: li_int type=int value=1\n"
            "`-body: let type=int binding=x#1:int\n"
            "  |-bound: binop type=int op=+\n"
            "  | |-left: var type=int binding=x#0:int\n"
            "  | `-right: li_int type=int value=1\n"
            "  `-body: var type=int binding=x#1:int\n");
}

TEST(IrDump, ExpressionFormsAndOperators) {
  auto parsed = parse("if true then -(1) else (\\x : int . x) 2");
  auto result = elaborate(parsed.first);
  EXPECT_EQ(dump(result.root, result.types),
            "ifexpr type=int\n"
            "|-cond: li_bool type=bool value=true\n"
            "|-then: unary type=int op=-\n"
            "| `-operand: li_int type=int value=1\n"
            "`-else: appl type=int\n"
            "  |-func: abst type=int -> int param=x#0:int\n"
            "  | `-body: var type=int binding=x#0:int\n"
            "  `-arg: li_int type=int value=2\n");
  for (const auto* op : {"+", "-", "*", "/", "=", "!=", ">", "<"}) {
    auto expression = parse(std::string{"1 "} + op + " 2");
    auto typed = elaborate(expression.first);
    const auto expected_type = op[0] == '=' || op[0] == '!' || op[0] == '>' || op[0] == '<' ? "bool" : "int";
    EXPECT_EQ(dump(typed.root, typed.types),
              std::string{"binop type="} + expected_type + " op=" + op +
                  "\n|-left: li_int type=int value=1\n`-right: li_int type=int value=2\n");
  }
}

TEST(IrDump, GroupedFunctionsAndApplications) {
  auto parsed = parse("(\\x : int . \\y : int . x + y) 1 2");
  auto result = elaborate(parsed.first);
  result.root.term = ir::group_currying(result.root.nodes, result.root.term);
  EXPECT_EQ(dump(result.root, result.types),
            "appl_chain type=int\n"
            "|-func: abst_chain type=int -> int -> int params=[x#0:int, y#1:int]\n"
            "| `-body: binop type=int op=+\n"
            "|   |-left: var type=int binding=x#0:int\n"
            "|   `-right: var type=int binding=y#1:int\n"
            "|-arg[0]: li_int type=int value=1\n"
            "`-arg[1]: li_int type=int value=2\n");
}

TEST(IrDump, LeftNestedFunctionType) {
  auto parsed = parse("\\f : int -> int . f 1");
  auto result = elaborate(parsed.first);
  EXPECT_EQ(dump(result.root, result.types),
            "abst type=(int -> int) -> int param=f#0:int -> int\n"
            "`-body: appl type=int\n"
            "  |-func: var type=int -> int binding=f#0:int -> int\n"
            "  `-arg: li_int type=int value=1\n");
}

TEST(IrDump, RegionControlFlow) {
  sema::type_arena types;
  ir::root root;
  auto integer = types.integer();
  auto param = root.nodes.add(ir::binding{"p", integer, std::nullopt});
  auto local = root.nodes.add(ir::binding{"x", integer, std::nullopt});
  auto joined = root.nodes.add(ir::binding{"joined", integer, std::nullopt});
  auto one = root.nodes.add(ir::term{integer, std::nullopt, ir::li_int{1}});
  auto ref = root.nodes.add(ir::term{integer, std::nullopt, ir::var{local}});
  auto cond = root.nodes.add(ir::term{types.boolean(), std::nullopt, ir::li_bool{true}});
  root.term =
      root.nodes.add(ir::term{integer, std::nullopt,
                              ir::region{{0},
                                         {{{param}, {{local, one}}, ir::branch{cond, {{0}, {ref}}, {{1}, {ref}}}},
                                          {{joined}, {}, ir::yield{one}}},
                                         {one}}});
  EXPECT_EQ(dump(root, types),
            "region type=int entry=bb0\n"
            "|-entry_arg[0]: li_int type=int value=1\n"
            "|-block[0]: block params=[p#0:int]\n"
            "| |-def: binding=x#1:int\n"
            "| | `-value: li_int type=int value=1\n"
            "| `-end: branch\n"
            "|   |-cond: li_bool type=bool value=true\n"
            "|   |-then: jump target=bb0\n"
            "|   | `-arg[0]: var type=int binding=x#1:int\n"
            "|   `-else: jump target=bb1\n"
            "|     `-arg[0]: var type=int binding=x#1:int\n"
            "`-block[1]: block params=[joined#2:int]\n"
            "  `-end: yield\n"
            "    `-value: li_int type=int value=1\n");
}

}  // namespace tests
