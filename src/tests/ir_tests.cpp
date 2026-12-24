#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include <gtest/gtest.h>

#include "luca/dump.hpp"
#include "luca/ir.hpp"
#include "luca/parser.hpp"

namespace {
namespace ir = luca::ir;

template <class T>
const T& value(const ir::core_module& program, ir::term_id id) {
  return std::get<T>(program.get(id).value);
}

const ir::definition& definition(const ir::core_module& program, std::size_t index) {
  return std::get<ir::definition>(program.declarations().at(index));
}

const ir::inductive& inductive(const ir::core_module& program, std::size_t index) {
  return std::get<ir::inductive>(program.declarations().at(index));
}

void expect_error(std::string_view source, std::string_view diagnostic, std::string_view at) {
  try {
    auto ast = luca::parse(std::string(source));
    (void)ir::lower(ast);
    FAIL() << "expected an IR error";
  } catch (const ir::ir_error& error) {
    EXPECT_NE(error.diag.message.find(diagnostic), std::string::npos) << error.diag.message;
    ASSERT_LE(error.diag.loc.end, source.size());
    EXPECT_EQ(source.substr(error.diag.loc.begin, error.diag.loc.end - error.diag.loc.begin), at);
  }
}

TEST(Ir, Lower_WithIndexedDeclarationsAndMatch_ShouldPreserveStructureAndScopesSucc) {
  constexpr std::string_view source = R"(
inductive Vec(A: Type) : (n: Nat) -> Type {
  Nil : Vec(A, Zero);
  Cons(n: Nat, head: A, tail: Vec(A, n)) : Vec(A, Succ(n));
}.
function flip(n: Nat, xs: Vec(Bool, n)) -> Vec(Bool, n) decreases xs =
  match xs as ys in Vec(k) return Vec(Bool, k) {
    Nil => Nil(Bool);
    Cons(m, b, tail) => Cons(Bool, m, b, flip(m, tail));
  }.
)";
  auto ast = luca::parse(std::string(source));
  auto program = ir::lower(ast);
  EXPECT_EQ(luca::dump(program), R"(mod
|-dcl[0]: ind name=Vec#g10 univ=?
| |-param[0]: bnd name=A#l0
| | `-ty: Type lvl=?u0
| |-idx[0]: bnd name=n#l1
| | `-ty: glob name=Nat#g0 inst=?
| |-sort: Type lvl=?u1
| |-ctor[0]: ctor name=Nil#g11 fam=Vec#g10
| | `-res: app
| |   |-func: glob name=Vec#g10 inst=?
| |   |-arg[0]: loc name=A#l0
| |   `-arg[1]: glob name=Zero#g1 inst=?
| `-ctor[1]: ctor name=Cons#g12 fam=Vec#g10
|   |-fld[0]: bnd name=n#l2
|   | `-ty: glob name=Nat#g0 inst=?
|   |-fld[1]: bnd name=head#l3
|   | `-ty: loc name=A#l0
|   |-fld[2]: bnd name=tail#l4
|   | `-ty: app
|   |   |-func: glob name=Vec#g10 inst=?
|   |   |-arg[0]: loc name=A#l0
|   |   `-arg[1]: loc name=n#l2
|   `-res: app
|     |-func: glob name=Vec#g10 inst=?
|     |-arg[0]: loc name=A#l0
|     `-arg[1]: app
|       |-func: glob name=Succ#g2 inst=?
|       `-arg[0]: loc name=n#l2
`-dcl[1]: func name=flip#g13 univ=? vis=transparent decr=xs#l6
  |-param[0]: bnd name=n#l5
  | `-ty: glob name=Nat#g0 inst=?
  |-param[1]: bnd name=xs#l6
  | `-ty: app
  |   |-func: glob name=Vec#g10 inst=?
  |   |-arg[0]: glob name=Bool#g4 inst=?
  |   `-arg[1]: loc name=n#l5
  |-res: app
  | |-func: glob name=Vec#g10 inst=?
  | |-arg[0]: glob name=Bool#g4 inst=?
  | `-arg[1]: loc name=n#l5
  `-body: case fam=Vec#g10 params=1 idxs=1
    |-scrut: loc name=xs#l6
    |-param[0]: glob name=Bool#g4 inst=?
    |-sidx[0]: loc name=n#l5
    |-mot: mot orig=explicit
    | |-idx[0]: bnd name=k#l8
    | | `-ty: glob name=Nat#g0 inst=?
    | |-subj: bnd name=ys#l7
    | | `-ty: app
    | |   |-func: glob name=Vec#g10 inst=?
    | |   |-arg[0]: glob name=Bool#g4 inst=?
    | |   `-arg[1]: loc name=k#l8
    | `-res: app
    |   |-func: glob name=Vec#g10 inst=?
    |   |-arg[0]: glob name=Bool#g4 inst=?
    |   `-arg[1]: loc name=k#l8
    |-br[0]: br ctor=Nil#g11
    | `-body: app
    |   |-func: glob name=Nil#g11 inst=?
    |   `-arg[0]: glob name=Bool#g4 inst=?
    `-br[1]: br ctor=Cons#g12
      |-fld[0]: bnd name=m#l9
      | `-ty: glob name=Nat#g0 inst=?
      |-fld[1]: bnd name=b#l10
      | `-ty: glob name=Bool#g4 inst=?
      |-fld[2]: bnd name=tail#l11
      | `-ty: app
      |   |-func: glob name=Vec#g10 inst=?
      |   |-arg[0]: glob name=Bool#g4 inst=?
      |   `-arg[1]: loc name=m#l9
      `-body: app
        |-func: glob name=Cons#g12 inst=?
        |-arg[0]: glob name=Bool#g4 inst=?
        |-arg[1]: loc name=m#l9
        |-arg[2]: loc name=b#l10
        `-arg[3]: app
          |-func: glob name=flip#g13 inst=?
          |-arg[0]: loc name=m#l9
          `-arg[1]: loc name=tail#l11
)");
  EXPECT_EQ(program.source(), source);
  EXPECT_GE(program.universe_meta_count(), 2);
}

TEST(Ir, Lower_WithIndexedMatches_ShouldInferMotivesFromExpectedTypesSucc) {
  auto ast = luca::parse(R"(
inductive Vec(A: Type) : (n: Nat) -> Type {
  Nil : Vec(A, Zero);
  Cons(n: Nat, head: A, tail: Vec(A, n)) : Vec(A, Succ(n));
}.
function identity(n: Nat, v: Vec(Bool, n)) -> Vec(Bool, n) =
  match v { Nil => Nil(Bool); Cons(m, b, tail) => Cons(Bool, m, b, tail); }.
theorem same(n: Nat, v: Vec(Bool, n)) : Eq(Vec(Bool, n), v, v) =
  match v {
    Nil => refl(Vec(Bool, Zero), Nil(Bool));
    Cons(m, b, tail) => refl(Vec(Bool, Succ(m)), Cons(Bool, m, b, tail));
  }.
)");
  auto program = ir::lower(ast);
  const auto& match = value<ir::case_expr>(program, definition(program, 1).body);
  EXPECT_EQ(match.return_motive.origin, ir::motive_origin::inferred);
  ASSERT_TRUE(match.return_motive.result);
  const auto& inferred = value<ir::application>(program, *match.return_motive.result);
  EXPECT_EQ(value<ir::local_ref>(program, inferred.arguments[1]).id, match.return_motive.indices[0]);
  const auto& proof_match = value<ir::case_expr>(program, definition(program, 2).body);
  EXPECT_EQ(proof_match.return_motive.origin, ir::motive_origin::inferred);
  const auto& proof_type = value<ir::application>(program, *proof_match.return_motive.result);
  const auto& vector_type = value<ir::application>(program, proof_type.arguments[0]);
  EXPECT_EQ(value<ir::local_ref>(program, vector_type.arguments[1]).id, proof_match.return_motive.indices[0]);
  EXPECT_EQ(value<ir::local_ref>(program, proof_type.arguments[1]).id, proof_match.return_motive.subject);
  EXPECT_EQ(value<ir::local_ref>(program, proof_type.arguments[2]).id, proof_match.return_motive.subject);
}

TEST(Ir, Lower_WithLambdaAndLet_ShouldPropagateExpectedTypesSucc) {
  auto ast = luca::parse(R"(
function f() -> Bool -> Bool =
  function (b: Bool) => let x: Bool = b in match x { False => False; True => True; }.
)");
  auto program = ir::lower(ast);
  EXPECT_EQ(luca::dump(program),
            "mod\n"
            "`-dcl[0]: func name=f#g10 univ=? vis=transparent\n"
            "  |-res: pi\n"
            "  | |-param: bnd name=<anonymous>#l0\n"
            "  | | `-ty: glob name=Bool#g4 inst=?\n"
            "  | `-body: glob name=Bool#g4 inst=?\n"
            "  `-body: lam\n"
            "    |-param: bnd name=b#l1\n"
            "    | `-ty: glob name=Bool#g4 inst=?\n"
            "    `-body: let\n"
            "      |-bind: bnd name=x#l2\n"
            "      | `-ty: glob name=Bool#g4 inst=?\n"
            "      |-val: loc name=b#l1\n"
            "      `-body: case fam=Bool#g4 params=0 idxs=0\n"
            "        |-scrut: loc name=x#l2\n"
            "        |-mot: mot orig=inferred\n"
            "        | |-subj: bnd name=<anonymous>#l3\n"
            "        | | `-ty: glob name=Bool#g4 inst=?\n"
            "        | `-res: glob name=Bool#g4 inst=?\n"
            "        |-br[0]: br ctor=False#g5\n"
            "        | `-body: glob name=False#g5 inst=?\n"
            "        `-br[1]: br ctor=True#g6\n"
            "          `-body: glob name=True#g6 inst=?\n");
}

TEST(Ir, Lower_WithRepeatedIndices_ShouldLeaveMotiveUnresolvedSucc) {
  auto ast = luca::parse(R"(
inductive Pair : (x: Nat) -> (y: Nat) -> Type { Make : Pair(Zero, Zero); }.
function f(n: Nat, p: Pair(n, n)) -> Bool = match p { Make => True; }.
)");
  auto program = ir::lower(ast);
  EXPECT_EQ(luca::dump(program), R"(mod
|-dcl[0]: ind name=Pair#g10 univ=?
| |-idx[0]: bnd name=x#l0
| | `-ty: glob name=Nat#g0 inst=?
| |-idx[1]: bnd name=y#l1
| | `-ty: glob name=Nat#g0 inst=?
| |-sort: Type lvl=?u0
| `-ctor[0]: ctor name=Make#g11 fam=Pair#g10
|   `-res: app
|     |-func: glob name=Pair#g10 inst=?
|     |-arg[0]: glob name=Zero#g1 inst=?
|     `-arg[1]: glob name=Zero#g1 inst=?
`-dcl[1]: func name=f#g12 univ=? vis=transparent
  |-param[0]: bnd name=n#l2
  | `-ty: glob name=Nat#g0 inst=?
  |-param[1]: bnd name=p#l3
  | `-ty: app
  |   |-func: glob name=Pair#g10 inst=?
  |   |-arg[0]: loc name=n#l2
  |   `-arg[1]: loc name=n#l2
  |-res: glob name=Bool#g4 inst=?
  `-body: case fam=Pair#g10 params=0 idxs=2
    |-scrut: loc name=p#l3
    |-sidx[0]: loc name=n#l2
    |-sidx[1]: loc name=n#l2
    |-mot: mot orig=unresolved res=?
    | |-idx[0]: bnd name=<anonymous>#l5
    | | `-ty: glob name=Nat#g0 inst=?
    | |-idx[1]: bnd name=<anonymous>#l6
    | | `-ty: glob name=Nat#g0 inst=?
    | `-subj: bnd name=<anonymous>#l4
    |   `-ty: app
    |     |-func: glob name=Pair#g10 inst=?
    |     |-arg[0]: loc name=<anonymous>#l5
    |     `-arg[1]: loc name=<anonymous>#l6
    `-br[0]: br ctor=Make#g11
      `-body: glob name=True#g6 inst=?
)");
}

TEST(Ir, Lower_WithDependentIndicesAndFields_ShouldInstantiateTypesInScopeSucc) {
  auto ast = luca::parse(R"(
inductive D(A: Type) : (x: A) -> (y: A) -> Type {
  C(x: A, y: A, proof: Eq(A, x, y)) : D(A, x, y);
}.
function f(n: Nat, v: D(Nat, n, n)) -> Nat =
  match v as subject in D(a, b) return Nat { C(first, second, proof) => first; }.
)");
  auto program = ir::lower(ast);
  const auto& match = value<ir::case_expr>(program, definition(program, 1).body);
  ASSERT_EQ(match.return_motive.indices.size(), 2);
  for (auto index : match.return_motive.indices) {
    ASSERT_TRUE(program.get(index).type);
    EXPECT_EQ(program.get(value<ir::global_ref>(program, *program.get(index).type).id).primitive, ir::builtin::nat);
  }
  const auto& fields = match.branches[0].fields;
  ASSERT_EQ(fields.size(), 3);
  ASSERT_TRUE(program.get(fields[0]).type);
  EXPECT_EQ(program.get(value<ir::global_ref>(program, *program.get(fields[0]).type).id).primitive, ir::builtin::nat);
  ASSERT_TRUE(program.get(fields[2]).type);
  const auto& proof_type = value<ir::application>(program, *program.get(fields[2]).type);
  ASSERT_EQ(proof_type.arguments.size(), 3);
  EXPECT_EQ(value<ir::local_ref>(program, proof_type.arguments[1]).id, fields[0]);
  EXPECT_EQ(value<ir::local_ref>(program, proof_type.arguments[2]).id, fields[1]);
  const auto& subject_type = value<ir::application>(program, *program.get(match.return_motive.subject).type);
  EXPECT_EQ(value<ir::local_ref>(program, subject_type.arguments[1]).id, match.return_motive.indices[0]);
  EXPECT_EQ(value<ir::local_ref>(program, subject_type.arguments[2]).id, match.return_motive.indices[1]);
}

TEST(Ir, Lower_WithUnsupportedFieldType_ShouldLeaveTypeUnresolvedSucc) {
  auto ast = luca::parse(R"(
inductive Wrap(A: Type) : Type { WrapFn(f: A -> A); }.
function f(w: Wrap(Bool)) -> Bool = match w { WrapFn(g) => True; }.
)");
  auto program = ir::lower(ast);
  const auto& match = value<ir::case_expr>(program, definition(program, 1).body);
  EXPECT_FALSE(program.get(match.branches[0].fields[0]).type);
}

TEST(Ir, Lower_WithUniverseDependentField_ShouldLeaveTypeUnresolvedSucc) {
  auto ast = luca::parse(R"(
inductive Box : Type { Pack(A: Type, x: A); }.
function f(b: Box) -> Bool = match b { Pack(A, x) => True; }.
)");
  auto program = ir::lower(ast);
  const auto& match = value<ir::case_expr>(program, definition(program, 1).body);
  const auto& fields = match.branches[0].fields;
  ASSERT_EQ(fields.size(), 2);
  EXPECT_FALSE(program.get(fields[0]).type);
  ASSERT_TRUE(program.get(fields[1]).type);
  EXPECT_EQ(value<ir::local_ref>(program, *program.get(fields[1]).type).id, fields[0]);
}

TEST(Ir, Lower_WithConstructorsProductsAndLambdas_ShouldNormalizeStructureSucc) {
  auto ast = luca::parse(R"(
inductive Maybe(A: Type) : Type { None; Some(value: A); }.
function identity(A: Type) -> (x: A) -> A = function (x: A) => x.
)");
  auto program = ir::lower(ast);
  EXPECT_EQ(luca::dump(program),
            "mod\n"
            "|-dcl[0]: ind name=Maybe#g10 univ=?\n"
            "| |-param[0]: bnd name=A#l0\n"
            "| | `-ty: Type lvl=?u0\n"
            "| |-sort: Type lvl=?u1\n"
            "| |-ctor[0]: ctor name=None#g11 fam=Maybe#g10\n"
            "| | `-res: app\n"
            "| |   |-func: glob name=Maybe#g10 inst=?\n"
            "| |   `-arg[0]: loc name=A#l0\n"
            "| `-ctor[1]: ctor name=Some#g12 fam=Maybe#g10\n"
            "|   |-fld[0]: bnd name=value#l1\n"
            "|   | `-ty: loc name=A#l0\n"
            "|   `-res: app\n"
            "|     |-func: glob name=Maybe#g10 inst=?\n"
            "|     `-arg[0]: loc name=A#l0\n"
            "`-dcl[1]: func name=identity#g13 univ=? vis=transparent\n"
            "  |-param[0]: bnd name=A#l2\n"
            "  | `-ty: Type lvl=?u2\n"
            "  |-res: pi\n"
            "  | |-param: bnd name=x#l3\n"
            "  | | `-ty: loc name=A#l2\n"
            "  | `-body: loc name=A#l2\n"
            "  `-body: lam\n"
            "    |-param: bnd name=x#l4\n"
            "    | `-ty: loc name=A#l2\n"
            "    `-body: loc name=x#l4\n");
}

TEST(Ir, Lower_WithShadowingAndLets_ShouldRespectScopesSucc) {
  auto ast = luca::parse(R"(
function shadow(x: Bool) -> Bool =
  let y: Bool = x in (function (x: Bool) => let y: Bool = x in y)(y).
)");
  auto program = ir::lower(ast);
  EXPECT_EQ(luca::dump(program),
            "mod\n"
            "`-dcl[0]: func name=shadow#g10 univ=? vis=transparent\n"
            "  |-param[0]: bnd name=x#l0\n"
            "  | `-ty: glob name=Bool#g4 inst=?\n"
            "  |-res: glob name=Bool#g4 inst=?\n"
            "  `-body: let\n"
            "    |-bind: bnd name=y#l1\n"
            "    | `-ty: glob name=Bool#g4 inst=?\n"
            "    |-val: loc name=x#l0\n"
            "    `-body: app\n"
            "      |-func: lam\n"
            "      | |-param: bnd name=x#l2\n"
            "      | | `-ty: glob name=Bool#g4 inst=?\n"
            "      | `-body: let\n"
            "      |   |-bind: bnd name=y#l3\n"
            "      |   | `-ty: glob name=Bool#g4 inst=?\n"
            "      |   |-val: loc name=x#l2\n"
            "      |   `-body: loc name=y#l3\n"
            "      `-arg[0]: loc name=y#l1\n");
}

TEST(Ir, Lower_WithOmittedMotiveArithmeticAndTest_ShouldPreserveRolesAndInferMotiveSucc) {
  auto ast = luca::parse(R"(
function calc(n: Nat) -> Nat = n + 000000000000000000000000000000000001.
theorem example() : Eq(Z, -7 / 3, -2) = refl(Z, -2).
test test_bool = match True { False => False; True => True; }.
)");
  auto program = ir::lower(ast);
  const auto& calc = definition(program, 0);
  const auto& sum = value<ir::arithmetic>(program, calc.body);
  EXPECT_EQ(sum.op, ir::arithmetic_op::add);
  EXPECT_EQ(sum.type, ir::numeric_type::nat);
  EXPECT_EQ(value<ir::literal>(program, sum.operands[1]).digits, "000000000000000000000000000000000001");
  EXPECT_EQ(value<ir::literal>(program, sum.operands[1]).type, ir::numeric_type::nat);
  EXPECT_EQ(definition(program, 1).role, ir::definition_role::theorem);
  const auto& test = definition(program, 2);
  EXPECT_EQ(test.role, ir::definition_role::test);
  EXPECT_EQ(program.get(value<ir::global_ref>(program, test.result_type).id).primitive, ir::builtin::boolean);
  const auto& match = value<ir::case_expr>(program, test.body);
  EXPECT_EQ(match.return_motive.origin, ir::motive_origin::inferred);
  ASSERT_TRUE(match.return_motive.result);
  EXPECT_EQ(program.get(value<ir::global_ref>(program, *match.return_motive.result).id).primitive,
            ir::builtin::boolean);
  EXPECT_TRUE(match.return_motive.indices.empty());
  ASSERT_TRUE(program.get(match.return_motive.subject).type);
  EXPECT_EQ(program.get(value<ir::global_ref>(program, *program.get(match.return_motive.subject).type).id).primitive,
            ir::builtin::boolean);
  EXPECT_FALSE(program.get(test.body).type);
}

TEST(Ir, Lower_WithNumericContexts_ShouldResolveTypesAndLeaveAmbiguitiesSucc) {
  auto ast = luca::parse(R"(
function inc(n: Nat) -> Nat = n + (1 * 2).
function quotient() -> Z = -7 / 3.
function call() -> Nat = inc(123).
theorem arithmetic() : Eq(Z, -7 / 3, -2) = refl(Z, -2).
test ambiguous = 1 + 2.
)");
  auto program = ir::lower(ast);
  const auto& sum = value<ir::arithmetic>(program, definition(program, 0).body);
  EXPECT_EQ(sum.type, ir::numeric_type::nat);
  const auto& multiply = value<ir::arithmetic>(program, sum.operands[1]);
  EXPECT_EQ(multiply.type, ir::numeric_type::nat);
  EXPECT_EQ(value<ir::literal>(program, multiply.operands[0]).type, ir::numeric_type::nat);
  const auto& quotient = value<ir::arithmetic>(program, definition(program, 1).body);
  EXPECT_EQ(quotient.type, ir::numeric_type::Z);
  EXPECT_EQ(value<ir::literal>(program, quotient.operands[1]).type, ir::numeric_type::Z);
  const auto& call = value<ir::application>(program, definition(program, 2).body);
  EXPECT_EQ(value<ir::literal>(program, call.arguments[0]).type, ir::numeric_type::nat);
  const auto& equality = value<ir::application>(program, definition(program, 3).result_type);
  EXPECT_EQ(value<ir::arithmetic>(program, equality.arguments[1]).type, ir::numeric_type::Z);
  const auto& ambiguous = value<ir::arithmetic>(program, definition(program, 4).body);
  EXPECT_FALSE(ambiguous.type);
  EXPECT_FALSE(value<ir::literal>(program, ambiguous.operands[0]).type);
  expect_error("function f(n: Nat) -> Z = n + 1.", "conflicting types", "n + 1");
  expect_error("function f() -> Nat = -1.", "conflicting types", "-1");
}

TEST(Ir, Lower_WithNumericOperators_ShouldResolveNatAndZSucc) {
  for (const auto& [type, global] : std::array{std::pair{"Nat", "Nat#g0"}, std::pair{"Z", "Z#g3"}}) {
    for (std::string_view op : std::array{"+", "-", "*", "/", "%"}) {
      SCOPED_TRACE(type);
      SCOPED_TRACE(op);
      const auto source = "function f(n: " + std::string(type) + ") -> " + type + " = n " + std::string(op) + " 1.";
      const auto expected = std::string("mod\n") + "`-dcl[0]: func name=f#g10 univ=? vis=transparent\n" +
                            "  |-param[0]: bnd name=n#l0\n" + "  | `-ty: glob name=" + global + " inst=?\n" +
                            "  |-res: glob name=" + global + " inst=?\n" + "  `-body: arith op=" + std::string(op) +
                            " num=" + type + "\n" + "    |-arg[0]: loc name=n#l0\n" +
                            "    `-arg[1]: int val=1 num=" + type + "\n";
      auto ast = luca::parse(source);
      EXPECT_EQ(luca::dump(ir::lower(ast)), expected);
    }
  }
}

TEST(Ir, Lower_WithAppliedDeclarations_ShouldSynthesizeMatchFamiliesSucc) {
  auto ast = luca::parse(R"(
inductive Maybe(A: Type) : Type { None; Some(value: A); }.
function identity(A: Type, x: A) -> A = x.
test from_constructor = match Some(Bool, True) { None => False; Some(x) => x; }.
test from_function = match identity(Bool, True) { False => False; True => True; }.
)");
  auto program = ir::lower(ast);
  const auto& constructor_match = value<ir::case_expr>(program, definition(program, 2).body);
  ASSERT_TRUE(constructor_match.parameters);
  ASSERT_EQ(constructor_match.parameters->size(), 1);
  EXPECT_EQ(program.get(value<ir::global_ref>(program, (*constructor_match.parameters)[0]).id).primitive,
            ir::builtin::boolean);
  auto field = constructor_match.branches[1].fields[0];
  ASSERT_TRUE(program.get(field).type);
  EXPECT_EQ(program.get(value<ir::global_ref>(program, *program.get(field).type).id).primitive, ir::builtin::boolean);
  const auto& function_match = value<ir::case_expr>(program, definition(program, 3).body);
  EXPECT_EQ(program.get(function_match.family).primitive, ir::builtin::boolean);
  ASSERT_TRUE(function_match.parameters);
  EXPECT_TRUE(function_match.parameters->empty());
}

TEST(Ir, Lower_WithPreludeAndEmptyMatches_ShouldResolveFamiliesSucc) {
  auto ast = luca::parse(R"(
inductive Empty : Prop {}.
function absurd(e: Empty) -> Bool = match e {}.
function nat_case(n: Nat) -> Bool = match n { Zero => True; Succ(p) => False; }.
)");
  auto program = ir::lower(ast);
  const auto& empty = inductive(program, 0);
  const auto& match = value<ir::case_expr>(program, definition(program, 1).body);
  EXPECT_EQ(match.family, empty.id);
  EXPECT_TRUE(match.branches.empty());
  const auto& nat_match = value<ir::case_expr>(program, definition(program, 2).body);
  EXPECT_EQ(program.get(nat_match.family).primitive, ir::builtin::nat);
  EXPECT_EQ(program.get(nat_match.branches[1].ctor).primitive, ir::builtin::succ);
}

TEST(Ir, Lower_WithRenamedPrelude_ShouldResolveTypesAndConstructorsSucc) {
  auto ast = luca::parse("function f(n: Nat, z: Z, b: Bool) -> Bool = match b { False => True; True => False; }.");
  auto program = ir::lower(ast);
  const auto& function = definition(program, 0);
  ASSERT_EQ(function.parameters.size(), 3);
  const std::array types{ir::builtin::nat, ir::builtin::Z, ir::builtin::boolean};
  for (std::size_t i = 0; i < types.size(); ++i) {
    const auto& parameter = program.get(function.parameters[i]);
    ASSERT_TRUE(parameter.type);
    EXPECT_EQ(program.get(value<ir::global_ref>(program, *parameter.type).id).primitive, types[i]);
  }
  const auto& match = value<ir::case_expr>(program, function.body);
  EXPECT_EQ(program.get(match.family).primitive, ir::builtin::boolean);
  ASSERT_EQ(match.branches.size(), 2);
  EXPECT_EQ(program.get(match.branches[0].ctor).primitive, ir::builtin::false_);
  EXPECT_EQ(program.get(value<ir::global_ref>(program, match.branches[0].body).id).primitive, ir::builtin::true_);
  EXPECT_EQ(program.get(match.branches[1].ctor).primitive, ir::builtin::true_);
  EXPECT_EQ(program.get(value<ir::global_ref>(program, match.branches[1].body).id).primitive, ir::builtin::false_);
}

TEST(Ir, Lower_WithFormerPreludeNames_ShouldReportUnboundNamesFail) {
  expect_error("test t = Int.", "unbound name", "Int");
  expect_error("test t = BFalse.", "unbound name", "BFalse");
  expect_error("test t = BTrue.", "unbound name", "BTrue");
}

TEST(Ir, Lower_WithInvalidBindingsAndDeclarations_ShouldReportLocationsFail) {
  expect_error("function f(x: Bool) -> Bool = y.", "unbound name", "y");
  expect_error("function f(x: Bool, x: Bool) -> Bool = x.", "duplicate binder", "x");
  expect_error("function f() -> Bool = f.", "requires a decreases", "f");
  expect_error("function f(x: Bool) -> Bool decreases y = x.", "decreases must name", "y");
  expect_error("function f() -> Bool = g. function g() -> Bool = True.", "unbound name", "g");
  expect_error("test Bool = True.", "duplicate global", "Bool");
  expect_error("inductive V : (n: Nat) -> Type { Bad; }.", "requires an explicit", "Bad;");
  expect_error("inductive T : True {}.", "must end in a sort", "True");
  expect_error("function f(x: Bool) -> Bool = let y: Bool = y in x.", "unbound name", "y");
}

TEST(Ir, Lower_WithInductiveSchemeNameCollisions_ShouldReportLocationsFail) {
  for (auto suffix : std::array{"_ind", "_rec", "_rect", "_sind"}) {
    auto scheme = "Tree" + std::string(suffix);
    SCOPED_TRACE(scheme);
    expect_error("inductive Tree : Type { Node; }. test " + scheme + " = True.", "reserved for an inductive scheme",
                 scheme);
    expect_error("test " + scheme + " = True. inductive Tree : Type { Node; }.", "conflicts with an existing global",
                 "Tree");
    expect_error("inductive Tree : Type { " + scheme + "; }.", "reserved for an inductive scheme", scheme);
  }
  expect_error("inductive Tree : Type { Node; }. inductive Tree_ind : Type {}.", "reserved for an inductive scheme",
               "Tree_ind");
  expect_error("inductive Tree : Type { Node; }. inductive Other : Type { Tree_sind; }.",
               "reserved for an inductive scheme", "Tree_sind");
  expect_error("inductive Other : Type { Tree_rec; }. inductive Tree : Type { Node; }.",
               "conflicts with an existing global", "Tree");
  expect_error("inductive Tree_ind : Type { A; }. inductive Tree : Type { Node; }.",
               "conflicts with an existing global", "Tree");
  expect_error("inductive P : Prop { A; B; }. test P_rect = True.", "reserved for an inductive scheme", "P_rect");
}

TEST(Ir, Lower_WithSchemeNamesOutsideTheirGlobalScope_ShouldAllowDeclarationsSucc) {
  auto ast = luca::parse(R"(
inductive Tree : Type { Node; }.
function use(Tree_ind: Bool) -> Bool = Tree_ind.
function Other_ind() -> Bool = True.
)");
  auto program = ir::lower(ast);
  EXPECT_EQ(program.declarations().size(), 3);
}

TEST(Ir, Lower_WithMalformedMatches_ShouldReportScopedErrorsFail) {
  expect_error("function f(x: Bool) -> Bool = match x { True => x; True => x; }.", "duplicate match", "True");
  expect_error("function f(x: Bool) -> Bool = match x { True => x; }.", "non-exhaustive", "match x { True => x; }");
  expect_error("function f(x: Bool) -> Bool = match x { Zero => x; Succ(p) => x; }.", "different families", "Zero");
  expect_error("function f(x: Nat) -> Bool = match x { Zero => True; Succ => False; }.", "branch fields",
               "Succ => False;");
  expect_error("function f(x: Bool) -> Bool = match x as y return Bool { False => y; True => x; }.", "unbound name",
               "y");
}

TEST(Ir, Lower_WithMatchOnIncompleteInductive_ShouldRejectCoverageFail) {
  constexpr std::string_view source = R"(
inductive I : Type {
  A;
  B(x: I, payload: match x return Type { A => Nat; });
}.
)";
  expect_error(source, "inductive while it is being declared", "match x return Type { A => Nat; }");
}

TEST(Ir, Lower_WithInvalidTheoremAndTest_ShouldReturnUncheckedCandidateSucc) {
  auto ast = luca::parse("theorem bogus() : Bool = True. test wrong = Zero.");
  auto program = ir::lower(ast);
  EXPECT_EQ(luca::dump(program),
            "mod\n"
            "|-dcl[0]: thm name=bogus#g10 univ=? vis=transparent\n"
            "| |-res: glob name=Bool#g4 inst=?\n"
            "| `-body: glob name=True#g6 inst=?\n"
            "`-dcl[1]: test name=wrong#g11 univ=? vis=transparent\n"
            "  |-res: glob name=Bool#g4 inst=?\n"
            "  `-body: glob name=Zero#g1 inst=?\n");
  EXPECT_FALSE(program.get(definition(program, 0).body).type);
  EXPECT_FALSE(program.get(definition(program, 1).body).type);
}

TEST(Ir, Lower_WithParsedProgram_ShouldBorrowSourceStorageSucc) {
  for (std::string_view source : std::array{"", "test t=True.", "function identity(value: Bool) -> Bool = value."}) {
    SCOPED_TRACE(source);
    auto program = luca::parse(std::string(source));
    const auto ast_source = luca::ast::source_text(program);
    {
      auto first = ir::lower(program);
      auto second = ir::lower(program);
      EXPECT_EQ(first.source(), source);
      EXPECT_EQ(first.source().data(), ast_source.data());
      EXPECT_EQ(second.source().data(), ast_source.data());
    }
    EXPECT_EQ(luca::ast::source_text(program), source);
  }
}

TEST(Ir, Move_WithLiveAst_ShouldPreserveBorrowedSourceAndIdsSucc) {
  constexpr std::string_view source = "function f(x: Bool) -> Bool = x.";
  auto ast = luca::parse(std::string(source));
  auto original = ir::lower(ast);
  auto id = definition(original, 0).body;
  auto local = value<ir::local_ref>(original, id).id;
  auto moved = std::move(original);
  EXPECT_EQ(moved.get(local).name, "x");
  EXPECT_EQ(moved.source(), source);
  EXPECT_EQ(moved.source().data(), luca::ast::source_text(ast).data());
  EXPECT_EQ(value<ir::local_ref>(moved, id).id, local);
  EXPECT_THROW((void)moved.get(ir::term_id{moved.term_count()}), std::out_of_range);

  auto other_ast = luca::parse("test t=True.");
  auto assigned = ir::lower(other_ast);
  assigned = std::move(moved);
  EXPECT_EQ(assigned.source(), source);
  EXPECT_EQ(assigned.source().data(), luca::ast::source_text(ast).data());
  EXPECT_EQ(value<ir::local_ref>(assigned, id).id, local);
}

TEST(Ir, Lower_WithLongFlatExpression_ShouldRejectExcessiveNestingFail) {
  std::string source = "test t = True";
  for (int i = 0; i != 2000; ++i) source += " + True";
  source += '.';
  try {
    auto ast = luca::parse(source);
    (void)ir::lower(ast);
    FAIL() << "expected an IR nesting error";
  } catch (const ir::ir_error& error) {
    EXPECT_EQ(error.diag.message, "IR expression nesting limit exceeded");
    EXPECT_EQ(error.diag.loc.begin, source.find("True"));
    EXPECT_LE(error.diag.loc.end, source.size());
  }
}

}  // namespace
