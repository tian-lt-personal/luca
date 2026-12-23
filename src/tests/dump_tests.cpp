#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

#include <gtest/gtest.h>

#include "luca/dump.hpp"
#include "luca/ir.hpp"
#include "luca/parser.hpp"

namespace {

TEST(Dump, Dump_WithEmptyRoots_ShouldPrintRootLabelsSucc) {
  const auto program = luca::parse("");
  EXPECT_EQ(luca::dump(program), "prog\n");
  EXPECT_EQ(luca::dump(luca::ir::lower(program)), "mod\n");
}

TEST(Dump, Dump_WithSurfaceDeclarationsAndMatches_ShouldPreserveStructureAndLiteralSpellingSucc) {
  const auto program = luca::parse(R"(
inductive Maybe(A: Type) : Type { None; Some(value: A): Maybe(A); }.
theorem sample(A: Type) : Eq(A, A, A) = refl(A, A).
test t = match x as y in Vec(k) return Type { Nil => 0003; Cons(m, b, tail) => -b; }.
)");
  EXPECT_EQ(luca::dump(program),
            "prog\n"
            "|-dcl[0]: ind name=Maybe\n"
            "| |-param[0]: bnd name=A\n"
            "| | `-ty: Type\n"
            "| |-ty: Type\n"
            "| |-ctor[0]: ctor name=None\n"
            "| `-ctor[1]: ctor name=Some\n"
            "|   |-param[0]: bnd name=value\n"
            "|   | `-ty: name val=A\n"
            "|   `-res: app\n"
            "|     |-func: name val=Maybe\n"
            "|     `-arg[0]: name val=A\n"
            "|-dcl[1]: thm name=sample\n"
            "| |-param[0]: bnd name=A\n"
            "| | `-ty: Type\n"
            "| |-res: app\n"
            "| | |-func: name val=Eq\n"
            "| | |-arg[0]: name val=A\n"
            "| | |-arg[1]: name val=A\n"
            "| | `-arg[2]: name val=A\n"
            "| `-body: app\n"
            "|   |-func: name val=refl\n"
            "|   |-arg[0]: name val=A\n"
            "|   `-arg[1]: name val=A\n"
            "`-dcl[2]: test name=t\n"
            "  `-body: match as=y in=Vec idxs=[k]\n"
            "    |-scrut: name val=x\n"
            "    |-ret: Type\n"
            "    |-br[0]: br ctor=Nil flds=[]\n"
            "    | `-body: int val=0003\n"
            "    `-br[1]: br ctor=Cons flds=[m, b, tail]\n"
            "      `-body: un op=-\n"
            "        `-arg: name val=b\n");
}

TEST(Dump, Dump_WithEmptyCaseAndInferredMotive_ShouldPrintIrTreeSucc) {
  const auto ast = luca::parse("inductive Empty : Prop {}. function absurd(e: Empty) -> Bool = match e {}.");
  const auto program = luca::ir::lower(ast);
  EXPECT_EQ(luca::dump(program),
            "mod\n"
            "|-dcl[0]: ind name=Empty#g10 univ=?\n"
            "| `-sort: Prop\n"
            "`-dcl[1]: func name=absurd#g11 univ=? vis=transparent\n"
            "  |-param[0]: bnd name=e#l0\n"
            "  | `-ty: glob name=Empty#g10 inst=?\n"
            "  |-res: glob name=Bool#g4 inst=?\n"
            "  `-body: case fam=Empty#g10 params=0 idxs=0\n"
            "    |-scrut: loc name=e#l0\n"
            "    `-mot: mot orig=inferred\n"
            "      |-subj: bnd name=<anonymous>#l1\n"
            "      | `-ty: glob name=Empty#g10 inst=?\n"
            "      `-res: glob name=Bool#g4 inst=?\n");
}

TEST(Dump, Dump_WithExplicitMotiveAndUnresolvedNumericType_ShouldShowMetadataSucc) {
  const auto match_ast =
      luca::parse("function f(b: Bool) -> Bool = match b as z return Bool { BFalse => BTrue; BTrue => BFalse; }.");
  const auto explicit_match = luca::ir::lower(match_ast);
  EXPECT_EQ(luca::dump(explicit_match),
            "mod\n"
            "`-dcl[0]: func name=f#g10 univ=? vis=transparent\n"
            "  |-param[0]: bnd name=b#l0\n"
            "  | `-ty: glob name=Bool#g4 inst=?\n"
            "  |-res: glob name=Bool#g4 inst=?\n"
            "  `-body: case fam=Bool#g4 params=0 idxs=0\n"
            "    |-scrut: loc name=b#l0\n"
            "    |-mot: mot orig=explicit\n"
            "    | |-subj: bnd name=z#l1\n"
            "    | | `-ty: glob name=Bool#g4 inst=?\n"
            "    | `-res: glob name=Bool#g4 inst=?\n"
            "    |-br[0]: br ctor=BFalse#g5\n"
            "    | `-body: glob name=BTrue#g6 inst=?\n"
            "    `-br[1]: br ctor=BTrue#g6\n"
            "      `-body: glob name=BFalse#g5 inst=?\n");
  const auto numeric_ast = luca::parse("test t = 1 + 2.");
  EXPECT_EQ(luca::dump(luca::ir::lower(numeric_ast)),
            "mod\n"
            "`-dcl[0]: test name=t#g10 univ=? vis=transparent\n"
            "  |-res: glob name=Bool#g4 inst=?\n"
            "  `-body: arith op=+ num=?\n"
            "    |-arg[0]: int val=1 num=?\n"
            "    `-arg[1]: int val=2 num=?\n");
}

TEST(Dump, Dump_WithUnknownOperator_ShouldShowPlaceholderSucc) {
  auto program = luca::parse("test t = a + b.");
  auto& expression = std::get<luca::ast::test_dcl>(program.dcls[0]).body;
  std::get<luca::ast::binary_expr>(expression.value).op = luca::token_kind::kw_prop;
  EXPECT_EQ(luca::dump(program),
            "prog\n"
            "`-dcl[0]: test name=t\n"
            "  `-body: bin op=<unknown>\n"
            "    |-lhs: name val=a\n"
            "    `-rhs: name val=b\n");
}

TEST(Dump, Dump_WithMovedRoots_ShouldPreserveOutputSucc) {
  auto original_ast = luca::parse("function f(x: Bool) -> Bool = x.");
  auto ast_dump = luca::dump(original_ast);
  auto moved_ast = std::move(original_ast);
  auto original_ir = luca::ir::lower(moved_ast);
  auto ir_dump = luca::dump(original_ir);
  auto moved_ir = std::move(original_ir);
  EXPECT_EQ(luca::dump(moved_ast), ast_dump);
  EXPECT_EQ(luca::dump(moved_ir), ir_dump);
}

TEST(Dump, Dump_WithMaximumParserNesting_ShouldPrintTreeSucc) {
  const auto count = luca::max_expression_nesting - 1;
  const auto source = "test t = " + std::string(count, '(') + "x" + std::string(count, ')') + ".";
  const auto program = luca::parse(source);
  EXPECT_NO_THROW((void)luca::dump(program));
}

TEST(Dump, Dump_WithExcessiveNesting_ShouldThrowFail) {
  std::string source = "test t = a";
  for (std::size_t i = 0; i < luca::max_dump_nesting + 1; ++i) source += "+a";
  source += '.';
  const auto program = luca::parse(std::move(source));
  EXPECT_THROW((void)luca::dump(program), std::length_error);
}

}  // namespace
