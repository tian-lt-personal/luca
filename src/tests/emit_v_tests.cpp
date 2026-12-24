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
  auto module = luca::ir::lower(ast);
  return luca::emit_v(module);
}

TEST(EmitV, Emit_WithSimpleDefinitions_ShouldPreserveNamesAndBuiltinsSucc) {
  EXPECT_EQ(emit("function identity(b: Bool) -> Bool = b. test chosen = identity(True)."),
            "From Stdlib Require Import Arith Bool ZArith.\n"
            "Set Elimination Schemes.\n"
            "Set Universe Polymorphism.\n\n"
            "Module Luca.\n\n"
            "Definition identity (b : (@Corelib.Init.Datatypes.bool)) : (@Corelib.Init.Datatypes.bool) :=\n"
            "  b.\n\n"
            "Definition chosen : (@Corelib.Init.Datatypes.bool) :=\n"
            "  ((@Luca.identity) (@Corelib.Init.Datatypes.true)).\n\n"
            "End Luca.\n");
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
  EXPECT_NE(result.find("Module Luca_1."), std::string::npos);
  EXPECT_NE(result.find("Definition Luca (x"), std::string::npos);
  EXPECT_NE(result.find("(let x : (@Corelib.Init.Datatypes.bool) := x in ((@Luca_1.Luca) x))"), std::string::npos);
}

TEST(EmitV, Emit_WithUnresolvedNumber_ShouldReportSourceLocationFail) {
  constexpr std::string_view source = "function ambiguous(A: Type) -> A = 1.";
  auto ast = luca::parse(std::string(source));
  auto module = luca::ir::lower(ast);
  try {
    (void)luca::emit_v(module);
    FAIL() << "expected an emission error";
  } catch (const luca::emit_error& error) {
    EXPECT_EQ(error.diag.message, "unresolved numeric type");
    EXPECT_EQ(error.diag.loc, (luca::source_range{source.find('1'), source.find('1') + 1}));
  }
}

TEST(EmitV, Emit_WithSharedUniverseMeta_ShouldPreserveItsIdentitySucc) {
  auto ast = luca::parse("function f(A: Type) -> Type = A.");
  auto module = luca::ir::lower(ast);
  const auto& definition = std::get<luca::ir::definition>(module.declarations().front());
  const auto parameter_type = *module.get(definition.parameters.front()).type;
  auto& result = const_cast<luca::ir::term&>(module.get(definition.result_type));
  std::get<luca::ir::sort>(result.value).level = std::get<luca::ir::sort>(module.get(parameter_type).value).level;
  auto output = luca::emit_v(module);
  EXPECT_NE(output.find("Universe luca_u0."), std::string::npos);
  const auto first = output.find("Type@{luca_u0}");
  ASSERT_NE(first, std::string::npos);
  EXPECT_NE(output.find("Type@{luca_u0}", first + 1), std::string::npos);
  EXPECT_EQ(output.find("luca_u1"), std::string::npos);
}

TEST(EmitV, Emit_WithConstructorReferencedInItsInductive_ShouldReportUnsupportedFail) {
  constexpr std::string_view source = "inductive Node : Type { Leaf; Tagged(p: Eq(Node, Leaf, Leaf)); }.";
  auto ast = luca::parse(std::string(source));
  auto module = luca::ir::lower(ast);
  try {
    (void)luca::emit_v(module);
    FAIL() << "expected an emission error";
  } catch (const luca::emit_error& error) {
    EXPECT_EQ(error.diag.message, "cannot reference a constructor while its inductive is being declared");
    EXPECT_EQ(source.substr(error.diag.loc.begin, error.diag.loc.end - error.diag.loc.begin), "Leaf");
  }
}

TEST(EmitV, Emit_WithExplicitUniverseContext_ShouldRejectRatherThanDiscardFail) {
  auto ast = luca::parse("function f() -> Bool = True.");
  auto module = luca::ir::lower(ast);
  auto& declaration = const_cast<luca::ir::declaration&>(module.declarations().front());
  std::get<luca::ir::definition>(declaration).universes = luca::ir::universe_context{};
  try {
    (void)luca::emit_v(module);
    FAIL() << "expected an emission error";
  } catch (const luca::emit_error& error) {
    EXPECT_EQ(error.diag.message, "explicit universe contexts are not supported");
  }
}

TEST(EmitV, Emit_WithExplicitUniverseInstance_ShouldRejectRatherThanDiscardFail) {
  auto ast = luca::parse("function f() -> Bool = True.");
  auto module = luca::ir::lower(ast);
  const auto& definition = std::get<luca::ir::definition>(module.declarations().front());
  auto& term = const_cast<luca::ir::term&>(module.get(definition.body));
  std::get<luca::ir::global_ref>(term.value).universe_instance = std::vector<luca::ir::universe_level>{};
  try {
    (void)luca::emit_v(module);
    FAIL() << "expected an emission error";
  } catch (const luca::emit_error& error) {
    EXPECT_EQ(error.diag.message, "explicit universe instances are not supported");
  }
}

}  // namespace
