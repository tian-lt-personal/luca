#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <gtest/gtest.h>

#include "luca/emit.hpp"
#include "luca/ir.hpp"
#include "luca/parser.hpp"

namespace {

std::string emit(std::string source) {
  auto ast = luca::parse(std::move(source));
  auto mod = luca::ir::lower(ast);
  return luca::emit_v(mod, "Luca");
}

TEST(EmitV, Emit_WithSimpleDefinitions_ShouldPreserveNamesAndBuiltinsSucc) {
  EXPECT_EQ(
      emit("function identity(b: Bool) -> Bool = b. test chosen = identity(True)."),
      "From Stdlib Require Import Arith Bool ZArith.\n"
      "Set Elimination Schemes.\n"
      "Set Universe Polymorphism.\n\n"
      "Module Luca.\n\n"
      "Definition identity (b : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=\n"
      "  b.\n\n"
      "Definition chosen : (@Corelib.Init.Datatypes.bool) :=\n"
      "  ((@Luca.identity) (@Corelib.Init.Datatypes.true)).\n\n"
      "End Luca.\n\n"
      "Goal (@Corelib.Init.Logic.eq Corelib.Init.Datatypes.bool (@Luca.chosen) Corelib.Init.Datatypes.true).\n"
      "Proof. exact (@Corelib.Init.Logic.eq_refl Corelib.Init.Datatypes.bool Corelib.Init.Datatypes.true). Qed.\n");
}

TEST(EmitV, Emit_WithTestObligations_ShouldUseAllocatedNamesSucc) {
  auto ast = luca::parse("function Luca() -> Bool = True. test fix = Luca. test Unnamed_thm = True.");
  auto mod = luca::ir::lower(ast);
  auto output = luca::emit_v(mod, "Luca");
  EXPECT_NE(output.find("Definition Luca_luca"), std::string::npos);
  EXPECT_NE(output.find("End Luca."), std::string::npos);
  EXPECT_NE(output.find("(@Luca.fix_luca) Corelib.Init.Datatypes.true"), std::string::npos);
  EXPECT_NE(output.find("(@Luca.Unnamed_thm) Corelib.Init.Datatypes.true"), std::string::npos);
}

TEST(EmitV, Emit_WithRequestedModuleName_ShouldUseItInReferencesSucc) {
  auto ast = luca::parse("function identity(b: Bool) -> Bool = b. test result = identity(True).");
  auto mod = luca::ir::lower(ast);
  auto output = luca::emit_v(mod, "Custom");
  EXPECT_NE(output.find("Module Custom."), std::string::npos);
  EXPECT_NE(output.find("(@Custom.identity)"), std::string::npos);
  EXPECT_NE(output.find("(@Custom.result)"), std::string::npos);
  EXPECT_NE(output.find("End Custom."), std::string::npos);
}

TEST(EmitV, Emit_WithModuleNameMatchingInductiveScheme_ShouldAvoidCollisionSucc) {
  auto ast = luca::parse("inductive Tree : Type { Leaf; }. test good = True.");
  auto mod = luca::ir::lower(ast);
  auto output = luca::emit_v(mod, "Tree_ind");
  EXPECT_NE(output.find("Module Tree_ind."), std::string::npos);
  EXPECT_NE(output.find("Inductive Tree_luca"), std::string::npos);
  EXPECT_NE(output.find("(@Tree_ind.good)"), std::string::npos);
}

TEST(EmitV, RocqModuleName_WithFilenames_ShouldProduceSafeNamesSucc) {
  EXPECT_EQ(luca::rocq_module_name("example"), "example");
  EXPECT_EQ(luca::rocq_module_name("my-file"), "my_file");
  EXPECT_EQ(luca::rocq_module_name("9name"), "Luca_9name");
  EXPECT_EQ(luca::rocq_module_name("Type"), "Luca_Type");
  EXPECT_EQ(luca::rocq_module_name("Import"), "Luca_Import");
  EXPECT_EQ(luca::rocq_module_name("Export"), "Luca_Export");
  EXPECT_EQ(luca::rocq_module_name(""), "Luca_");
  EXPECT_EQ(luca::rocq_module_name("_"), "Luca__");
  EXPECT_EQ(luca::rocq_module_name("\xc3\xa9"), "Luca___");
}

TEST(EmitV, Emit_WithNonAsciiModuleName_ShouldPreserveNameSucc) {
  auto ast = luca::parse("test good = True.");
  auto mod = luca::ir::lower(ast);
  auto output = luca::emit_v(mod, "\xc3\xa9");
  EXPECT_NE(output.find("Module \xc3\xa9."), std::string::npos);
  EXPECT_NE(output.find("(@\xc3\xa9.good)"), std::string::npos);
}

TEST(EmitV, Emit_WithInductiveFallbackSchemeCollisions_ShouldPreserveValidNamesSucc) {
  for (auto source : std::array{R"(
inductive fix(fix_luca_2: Type) : Type { Mark(value: fix_luca_2); }.
function fix_luca_ind() -> Bool = True.
function fix_luca_1_sind() -> Bool = True.
)",
                                R"(
function fix_luca_ind() -> Bool = True.
function fix_luca_1_sind() -> Bool = True.
inductive fix(fix_luca_2: Type) : Type { Mark(value: fix_luca_2); }.
)"}) {
    SCOPED_TRACE(source);
    auto result = emit(source);
    EXPECT_NE(result.find("Inductive fix_luca_2 (fix_luca_2_luca :"), std::string::npos);
    EXPECT_NE(result.find("(@fix_luca_2) fix_luca_2_luca"), std::string::npos);
    EXPECT_NE(result.find("Definition fix_luca_ind"), std::string::npos);
    EXPECT_NE(result.find("Definition fix_luca_1_sind"), std::string::npos);
  }
  auto underscore = emit("inductive _ : Type { Under; }. test luca_underscore_rect = True.");
  EXPECT_NE(underscore.find("Inductive luca_underscore_1"), std::string::npos);
  EXPECT_NE(underscore.find("Definition luca_underscore_rect"), std::string::npos);
}

TEST(EmitV, Emit_WithKeywordAndRecursiveNameCollisions_ShouldAvoidCaptureSucc) {
  auto result = emit(R"(
function fix_luca(value: Bool) -> Bool = value.
function fix(fix_luca_1: Bool, n: Nat) -> Bool decreases n =
  match n { Zero => fix_luca_1; Succ(p) => fix(fix_luca_1, p); }.
)");
  EXPECT_NE(result.find("Definition fix_luca (value"), std::string::npos);
  EXPECT_NE(result.find("Fixpoint fix_luca_1 (fix_luca_1_luca :"), std::string::npos);
  EXPECT_NE(result.find("((@fix_luca_1) fix_luca_1_luca p)"), std::string::npos);
}

TEST(EmitV, Emit_WithLocalShadowingAndModuleCollision_ShouldPreserveBindingsSucc) {
  auto result = emit(R"(
function Luca(x: Bool) -> Bool = x.
function f(x: Bool) -> Bool = let x: Bool = x in Luca(x).
)");
  EXPECT_NE(result.find("Module Luca."), std::string::npos);
  EXPECT_NE(result.find("Definition Luca_luca (x"), std::string::npos);
  EXPECT_NE(result.find("(let x : (@Corelib.Init.Datatypes.bool) := x in ((@Luca.Luca_luca) x))"), std::string::npos);
}

TEST(EmitV, Emit_WithUnresolvedNumber_ShouldReportSourceLocationFail) {
  constexpr std::string_view source = "function ambiguous(A: Type) -> A = 1.";
  auto ast = luca::parse(std::string(source));
  auto mod = luca::ir::lower(ast);
  try {
    (void)luca::emit_v(mod, "Luca");
    FAIL() << "expected an emission error";
  } catch (const luca::emit_error& error) {
    EXPECT_EQ(error.diag.message, "unresolved numeric type");
    EXPECT_EQ(error.diag.loc, (luca::source_range{source.find('1'), source.find('1') + 1}));
  }
}

TEST(EmitV, Emit_WithSharedUniverseMeta_ShouldPreserveItsIdentitySucc) {
  auto ast = luca::parse("function f(A: Type) -> Type = A.");
  auto mod = luca::ir::lower(ast);
  const auto& definition = std::get<luca::ir::definition>(mod.declarations().front());
  auto parameter_type = *mod.get(definition.parameters.front()).type;
  auto& result = const_cast<luca::ir::term&>(mod.get(definition.result_type));
  std::get<luca::ir::sort>(result.value).level = std::get<luca::ir::sort>(mod.get(parameter_type).value).level;
  auto output = luca::emit_v(mod, "Luca");
  EXPECT_NE(output.find("Universe luca_u0."), std::string::npos);
  auto first = output.find("Type@{luca_u0}");
  ASSERT_NE(first, std::string::npos);
  EXPECT_NE(output.find("Type@{luca_u0}", first + 1), std::string::npos);
  EXPECT_EQ(output.find("luca_u1"), std::string::npos);
}

TEST(EmitV, Emit_WithConstructorReferencedInItsInductive_ShouldReportUnsupportedFail) {
  constexpr std::string_view source = "inductive Node : Type { Leaf; Tagged(p: Eq(Node, Leaf, Leaf)); }.";
  auto ast = luca::parse(std::string(source));
  auto mod = luca::ir::lower(ast);
  try {
    (void)luca::emit_v(mod, "Luca");
    FAIL() << "expected an emission error";
  } catch (const luca::emit_error& error) {
    EXPECT_EQ(error.diag.message, "cannot reference a constructor while its inductive is being declared");
    EXPECT_EQ(source.substr(error.diag.loc.begin, error.diag.loc.end - error.diag.loc.begin), "Leaf");
  }
}

TEST(EmitV, Emit_WithExplicitUniverseContext_ShouldRejectRatherThanDiscardFail) {
  auto ast = luca::parse("function f() -> Bool = True.");
  auto mod = luca::ir::lower(ast);
  auto& declaration = const_cast<luca::ir::declaration&>(mod.declarations().front());
  std::get<luca::ir::definition>(declaration).universes = luca::ir::universe_context{};
  try {
    (void)luca::emit_v(mod, "Luca");
    FAIL() << "expected an emission error";
  } catch (const luca::emit_error& error) {
    EXPECT_EQ(error.diag.message, "explicit universe contexts are not supported");
  }
}

TEST(EmitV, Emit_WithExplicitUniverseInstance_ShouldRejectRatherThanDiscardFail) {
  auto ast = luca::parse("function f() -> Bool = True.");
  auto mod = luca::ir::lower(ast);
  const auto& definition = std::get<luca::ir::definition>(mod.declarations().front());
  auto& term = const_cast<luca::ir::term&>(mod.get(definition.body));
  std::get<luca::ir::global_ref>(term.value).universe_instance = std::vector<luca::ir::universe_level>{};
  try {
    (void)luca::emit_v(mod, "Luca");
    FAIL() << "expected an emission error";
  } catch (const luca::emit_error& error) {
    EXPECT_EQ(error.diag.message, "explicit universe instances are not supported");
  }
}

}  // namespace
