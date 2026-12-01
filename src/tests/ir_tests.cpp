#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <limits>
#include <sema.hpp>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace tests {
namespace {
program analyze_ir(std::string source) {
  auto parsed = parse(source);
  return elaborate(parsed.first);
}

template <class T>
const T& value(const ir::arena& a, ir::term_id id) {
  return std::get<T>(a.get(id).value);
}
}  // namespace

TEST(TypedIR, LoweringFormsAndOperators) {
  const std::array cases{
      std::pair{"1 + 2", ir::binary_op::add},      std::pair{"1 - 2", ir::binary_op::subtract},
      std::pair{"1 * 2", ir::binary_op::multiply}, std::pair{"1 / 2", ir::binary_op::divide},
      std::pair{"1 = 2", ir::binary_op::equal},    std::pair{"true != false", ir::binary_op::not_equal},
      std::pair{"1 > 2", ir::binary_op::greater},  std::pair{"1 < 2", ir::binary_op::less},
  };
  for (const auto& [source, op] : cases) {
    SCOPED_TRACE(source);
    auto r = analyze_ir(source);
    auto& a = r.root.nodes;
    auto b = value<ir::binop>(a, r.root.term);
    EXPECT_EQ(b.op, op);
    EXPECT_EQ(a.get(r.root.term).type, r.type);
    EXPECT_EQ(a.get(b.left).type, a.get(b.right).type);
    EXPECT_EQ(r.type, op == ir::binary_op::equal || op == ir::binary_op::not_equal || op == ir::binary_op::greater ||
                              op == ir::binary_op::less
                          ? r.types.boolean()
                          : r.types.integer());
  }
  auto r = analyze_ir("if true then (-(1)) else (\\x : int . x) 2");
  auto& a = r.root.nodes;
  auto c = value<ir::ifexpr>(a, r.root.term);
  EXPECT_TRUE(value<ir::li_bool>(a, c.cond).value);
  auto u = value<ir::unary>(a, c.then);
  EXPECT_EQ(u.op, ir::unary_op::negate);
  EXPECT_EQ(value<ir::li_int>(a, u.operand).value, 1);
  auto app = value<ir::appl>(a, c.els);
  auto fn = value<ir::abst>(a, app.func);
  EXPECT_EQ(value<ir::var>(a, fn.body).binding, fn.param);
  EXPECT_EQ(value<ir::li_int>(a, app.arg).value, 2);
  EXPECT_EQ(a.get(c.cond).type, r.types.boolean());
  EXPECT_EQ(a.get(c.then).type, r.types.integer());
  EXPECT_EQ(a.get(c.els).type, r.types.integer());
  auto signature = std::get<sema::type_arrow>(r.types.get(a.get(app.func).type));
  EXPECT_EQ(signature.from, r.types.integer());
  EXPECT_EQ(signature.to, r.types.integer());
}

TEST(TypedIR, MinimumIntegerLiteralLowersDirectly) {
  auto r = analyze_ir("-2147483648");
  EXPECT_EQ(value<ir::li_int>(r.root.nodes, r.root.term).value, std::numeric_limits<std::int32_t>::min());
  EXPECT_EQ(r.root.nodes.get(r.root.term).type, r.types.integer());
}

TEST(TypedIR, RewriteCopiesOnlyChangedAncestors) {
  auto r = analyze_ir("(1 + 2) * 3");
  auto& nodes = r.root.nodes;
  auto product = value<ir::binop>(nodes, r.root.term);
  auto sum = value<ir::binop>(nodes, product.left);
  auto count = nodes.term_count();
  auto changed = ir::rewrite(nodes, r.root.term, [&](ir::arena& arena, ir::term_id id) {
    if (id != sum.left) return id;
    return arena.add(ir::term{r.types.integer(), std::nullopt, ir::li_int{4}});
  });
  EXPECT_EQ(nodes.term_count(), count + 3);
  auto new_product = value<ir::binop>(nodes, changed);
  auto new_sum = value<ir::binop>(nodes, new_product.left);
  EXPECT_EQ(new_product.right, product.right);
  EXPECT_EQ(new_sum.right, sum.right);
  EXPECT_EQ(value<ir::li_int>(nodes, new_sum.left).value, 4);
}

TEST(TypedIR, ShadowingCaptureAndLifetime) {
  auto original = analyze_ir("let x = 4 in \\y : int . let x = x + y in \\z : int . x + y + z");
  auto saved = original.root.term;
  auto r = std::move(original);
  auto& a = r.root.nodes;
  EXPECT_EQ(saved, r.root.term);
  auto outer = value<ir::let_expr>(a, saved);
  auto lambda = value<ir::abst>(a, outer.body);
  auto inner = value<ir::let_expr>(a, lambda.body);
  auto init = value<ir::binop>(a, inner.bound);
  auto nested = value<ir::abst>(a, inner.body);
  auto sum = value<ir::binop>(a, nested.body);
  auto first = value<ir::binop>(a, sum.left);
  EXPECT_NE(outer.binding, inner.binding);
  EXPECT_EQ(a.get(outer.binding).name, "x");
  EXPECT_EQ(a.get(inner.binding).name, "x");
  EXPECT_EQ(a.get(lambda.param).name, "y");
  EXPECT_EQ(value<ir::var>(a, init.left).binding, outer.binding);
  EXPECT_EQ(value<ir::var>(a, init.right).binding, lambda.param);
  EXPECT_EQ(value<ir::var>(a, first.left).binding, inner.binding);
  EXPECT_EQ(value<ir::var>(a, first.right).binding, lambda.param);
  EXPECT_EQ(value<ir::var>(a, sum.right).binding, nested.param);
  EXPECT_TRUE(a.get(saved).loc.has_value());
  EXPECT_EQ(a.get(saved).type, r.type);
  EXPECT_EQ(r.types.arrow(r.types.integer(), r.types.boolean()), r.types.arrow(r.types.integer(), r.types.boolean()));
}

TEST(TypedIR, RegionTraversalAndOccurrenceRewrite) {
  sema::type_arena types;
  ir::arena a;
  auto integer = types.integer();
  auto boolean = types.boolean();
  auto input = a.add(ir::binding{"input", integer, std::nullopt});
  auto local = a.add(ir::binding{"local", integer, std::nullopt});
  auto joined = a.add(ir::binding{"joined", integer, std::nullopt});
  auto then_param = a.add(ir::binding{"then_param", integer, std::nullopt});
  auto param = a.add(ir::binding{"parameter", integer, std::nullopt});
  auto one = a.add(ir::term{integer, std::nullopt, ir::li_int{1}});
  auto cond = a.add(ir::term{boolean, std::nullopt, ir::li_bool{true}});
  auto ref = a.add(ir::term{integer, std::nullopt, ir::var{input}});
  auto capture = a.add(ir::term{types.arrow(integer, integer), std::nullopt, ir::abst{param, ref}});
  auto fn_binding = a.add(ir::binding{"f", types.arrow(integer, integer), std::nullopt});
  ir::region region{{0},
                    {
                        {{input}, {{local, one}, {fn_binding, capture}}, ir::branch{cond, {{1}, {one}}, {{2}, {ref}}}},
                        {{then_param}, {}, ir::jump{{2}, {one}}},
                        {{joined}, {}, ir::yield{one}},
                    },
                    {one}};
  auto root = a.add(ir::term{integer, std::nullopt, region});
  std::vector<ir::term_id> visited;
  ir::traverse(a, root, [&](auto id, const auto&) { visited.push_back(id); });
  EXPECT_EQ(visited, (std::vector<ir::term_id>{root, one, one, capture, ref, cond, one, ref, one, one}));
  auto count = a.term_count();
  std::vector<ir::term_id> transformed;
  auto unchanged = ir::rewrite(a, root, [&](ir::arena&, ir::term_id id) {
    transformed.push_back(id);
    return id;
  });
  EXPECT_EQ(unchanged, root);
  EXPECT_EQ(a.term_count(), count);
  EXPECT_EQ(transformed.back(), root);
  EXPECT_EQ(transformed.size(), visited.size());
  int replacements = 0;
  auto rewritten = ir::rewrite(a, root, [&](ir::arena& nodes, ir::term_id id) {
    auto expr = nodes.get(id);
    if (auto literal = std::get_if<ir::li_int>(&expr.value)) {
      ++replacements;
      literal->value += replacements;
      return nodes.add(std::move(expr));
    }
    return id;
  });
  EXPECT_EQ(replacements, 5);
  auto changed = value<ir::region>(a, rewritten);
  EXPECT_EQ(changed.entry, (ir::block_id{0}));
  EXPECT_EQ(changed.blocks[0].params[0], input);
  EXPECT_EQ(value<ir::li_int>(a, changed.entry_args[0]).value, 2);
  EXPECT_EQ(value<ir::li_int>(a, changed.blocks[0].definitions[0].value).value, 3);
  auto branch = std::get<ir::branch>(changed.blocks[0].end);
  EXPECT_EQ(branch.then_jump.target, (ir::block_id{1}));
  EXPECT_EQ(value<ir::li_int>(a, branch.then_jump.args[0]).value, 4);
  EXPECT_EQ(value<ir::li_int>(a, std::get<ir::jump>(changed.blocks[1].end).args[0]).value, 5);
  EXPECT_EQ(value<ir::li_int>(a, std::get<ir::yield>(changed.blocks[2].end).value).value, 6);
  auto new_lambda = value<ir::abst>(a, changed.blocks[0].definitions[1].value);
  EXPECT_EQ(value<ir::var>(a, new_lambda.body).binding, input);
  EXPECT_EQ(value<ir::li_int>(a, one).value, 1);
  EXPECT_THROW(ir::rewrite(a, one, [&](ir::arena&, ir::term_id) { return cond; }), std::invalid_argument);
}

TEST(TypedIR, RegionCycleDetection) {
  ir::region r{{0}, {{{}, {}, ir::branch{{0}, {{1}, {}}, {{2}, {}}}},
                     {{}, {}, ir::jump{{2}, {}}},
                     {{}, {}, ir::yield{{0}}}}, {}};
  EXPECT_TRUE(ir::is_acyclic(r));
  r.blocks[2].end = ir::jump{{0}, {}};
  EXPECT_FALSE(ir::is_acyclic(r));
  r.blocks[2].end = ir::yield{{0}};
  r.blocks.push_back({{}, {}, ir::jump{{3}, {}}});
  EXPECT_FALSE(ir::is_acyclic(r));
  r.blocks[3].end = ir::jump{{1}, {}};
  EXPECT_TRUE(ir::is_acyclic(r));
  r.blocks[3].end = ir::jump{{4}, {}};
  EXPECT_FALSE(ir::is_acyclic(r));
  r.entry = {4};
  EXPECT_FALSE(ir::is_acyclic(r));
}

TEST(TypedIR, GroupCurryingPreservesPartialApplicationAndOrder) {
  auto r = analyze_ir("let f = \\x : int . \\y : int . \\z : int . x + y + z in let p = f 1 in p 2 3");
  auto& a = r.root.nodes;
  auto original = r.root.term;
  auto grouped = ir::group_currying(a, original);
  auto outer = value<ir::let_expr>(a, grouped);
  auto fn = value<ir::abst_chain>(a, outer.bound);
  ASSERT_EQ(fn.params.size(), 3);
  auto sum = value<ir::binop>(a, fn.body);
  auto first = value<ir::binop>(a, sum.left);
  EXPECT_EQ(value<ir::var>(a, first.left).binding, fn.params[0]);
  EXPECT_EQ(value<ir::var>(a, first.right).binding, fn.params[1]);
  EXPECT_EQ(value<ir::var>(a, sum.right).binding, fn.params[2]);
  EXPECT_EQ(a.get(outer.bound).type, a.get(value<ir::let_expr>(a, original).bound).type);
  auto inner = value<ir::let_expr>(a, outer.body);
  auto partial = value<ir::appl>(a, inner.bound);
  EXPECT_EQ(value<ir::var>(a, partial.func).binding, outer.binding);
  auto call = value<ir::appl_chain>(a, inner.body);
  EXPECT_EQ(value<ir::var>(a, call.func).binding, inner.binding);
  ASSERT_EQ(call.args.size(), 2);
  EXPECT_EQ(value<ir::li_int>(a, call.args[0]).value, 2);
  EXPECT_EQ(value<ir::li_int>(a, call.args[1]).value, 3);
  EXPECT_EQ(a.get(grouped).type, r.type);
  EXPECT_TRUE(std::holds_alternative<ir::abst>(a.get(value<ir::let_expr>(a, original).bound).value));

  auto again = ir::group_currying(a, grouped);
  auto again_outer = value<ir::let_expr>(a, again);
  EXPECT_EQ(value<ir::abst_chain>(a, again_outer.bound).params, fn.params);
  EXPECT_EQ(value<ir::appl_chain>(a, value<ir::let_expr>(a, again_outer.body).body).args.size(), 2);
  int visited = 0;
  ir::traverse(a, again, [&](auto, const auto&) { ++visited; });
  EXPECT_GT(visited, 10);
}

TEST(TypedIR, GroupCurryingDoesNotCrossAnInterveningComputation) {
  auto r = analyze_ir("\\x : int . let y = x + 1 in \\z : int . y + z");
  auto grouped = ir::group_currying(r.root.nodes, r.root.term);
  auto outer = value<ir::abst>(r.root.nodes, grouped);
  auto let = value<ir::let_expr>(r.root.nodes, outer.body);
  EXPECT_TRUE(std::holds_alternative<ir::abst>(r.root.nodes.get(let.body).value));
}

TEST(TypedIR, FreeBindingsRespectScopesAndShadowing) {
  auto r = analyze_ir("let x = 4 in \\y : int . let x = x + y in \\z : int . x + y + z + x");
  auto& a = r.root.nodes;
  auto outer = value<ir::let_expr>(a, r.root.term);
  auto fn = value<ir::abst>(a, outer.body);
  auto inner = value<ir::let_expr>(a, fn.body);
  EXPECT_TRUE(ir::free_bindings(a, r.root.term).empty());
  EXPECT_EQ(ir::free_bindings(a, outer.body), (std::vector<ir::binding_id>{outer.binding}));
  EXPECT_EQ(ir::free_bindings(a, inner.body), (std::vector<ir::binding_id>{inner.binding, fn.param}));
  auto grouped = ir::group_currying(a, r.root.term);
  EXPECT_TRUE(ir::free_bindings(a, grouped).empty());

  auto chained = analyze_ir("let x = 1 in \\y : int . \\z : int . x + y + z");
  auto grouped_chain = ir::group_currying(chained.root.nodes, chained.root.term);
  auto chain_let = value<ir::let_expr>(chained.root.nodes, grouped_chain);
  EXPECT_EQ(ir::free_bindings(chained.root.nodes, chain_let.body), (std::vector<ir::binding_id>{chain_let.binding}));
}

TEST(TypedIR, FreeBindingsRespectRegionBlockScopes) {
  sema::type_arena types;
  ir::arena a;
  auto integer = types.integer();
  auto external = a.add(ir::binding{"external", integer, std::nullopt});
  auto param = a.add(ir::binding{"param", integer, std::nullopt});
  auto local = a.add(ir::binding{"local", integer, std::nullopt});
  auto ext_ref = a.add(ir::term{integer, std::nullopt, ir::var{external}});
  auto param_ref = a.add(ir::term{integer, std::nullopt, ir::var{param}});
  auto local_ref = a.add(ir::term{integer, std::nullopt, ir::var{local}});
  auto region = a.add(ir::term{integer, std::nullopt,
                               ir::region{{0}, {{{param}, {{local, param_ref}}, ir::yield{local_ref}}}, {ext_ref}}});
  EXPECT_EQ(ir::free_bindings(a, region), (std::vector<ir::binding_id>{external}));
  auto outside_scope = a.add(ir::term{
      integer, std::nullopt, ir::region{{0}, {{{param}, {{local, local_ref}}, ir::yield{param_ref}}}, {ext_ref}}});
  EXPECT_EQ(ir::free_bindings(a, outside_scope), (std::vector<ir::binding_id>{external, local}));
}

TEST(IRVerify, ElaboratedAndGroupedPrograms) {
  for (const auto* source : {"\\x : int . x", "let x = 1 in if x < 2 then x + 1 else -x",
                             "let f = \\x : int . \\y : int . x + y in f 1 2"}) {
    SCOPED_TRACE(source);
    auto p = analyze_ir(source);
    EXPECT_NO_THROW(ir::verify(p.root, p.types));
    auto grouped = ir::group_currying(p.root.nodes, p.root.term);
    EXPECT_NO_THROW(ir::verify(p.root.nodes, grouped, p.types));
  }
}

TEST(IRVerify, BoundsCyclesAndScopes) {
  sema::type_arena types;
  ir::arena a;
  auto integer = types.integer();
  auto one = a.add(ir::term{integer, {}, ir::li_int{1}});
  auto b = a.add(ir::binding{"x", integer, {}});
  auto ref = a.add(ir::term{integer, {}, ir::var{b}});
  auto valid = a.add(ir::term{integer, {}, ir::let_expr{b, one, ref}});
  EXPECT_NO_THROW(ir::verify(a, valid, types));
  EXPECT_THROW(ir::verify(a, ir::term_id{999}, types), ir::verify_err);
  try {
    ir::verify(a, ir::term_id{999}, types);
    FAIL() << "expected an error";
  } catch (const ir::verify_err& e) {
    EXPECT_NE(std::string{e.what()}.find("term_id 999"), std::string::npos);
  }
  auto bad_child = a.add(ir::term{integer, {}, ir::unary{ir::unary_op::negate, {999}}});
  auto bad_binding = a.add(ir::term{integer, {}, ir::var{{999}}});
  auto bad_type = a.add(ir::term{{999}, {}, ir::li_int{1}});
  auto bad_bind_type = a.add(ir::binding{"bad", {999}, {}});
  auto bad_param = a.add(ir::term{integer, {}, ir::let_expr{bad_bind_type, one, one}});
  auto cyclic = a.add(ir::term{integer, {}, ir::unary{ir::unary_op::negate, {a.term_count()}}});
  auto self_let = a.add(ir::term{integer, {}, ir::let_expr{b, ref, one}});
  auto rebind = a.add(ir::term{integer, {}, ir::let_expr{b, one, valid}});
  for (auto id : {bad_child, bad_binding, bad_type, bad_param, cyclic, ref, self_let, rebind})
    EXPECT_THROW(ir::verify(a, id, types), ir::verify_err) << id.index;

  // The same occurrence is valid in one scope but unbound in another.
  auto shared = a.add(ir::term{integer, {}, ir::binop{ir::binary_op::add, valid, ref}});
  EXPECT_THROW(ir::verify(a, shared, types), ir::verify_err);
  auto shared_literal = a.add(ir::term{integer, {}, ir::binop{ir::binary_op::add, one, one}});
  EXPECT_NO_THROW(ir::verify(a, shared_literal, types));
}

TEST(IRVerify, ExpressionTypesAndChains) {
  sema::type_arena types;
  ir::arena a;
  auto integer = types.integer();
  auto boolean = types.boolean();
  auto arrow = types.arrow(integer, integer);
  auto two_arrows = types.arrow(integer, arrow);
  auto one = a.add(ir::term{integer, {}, ir::li_int{1}});
  auto yes = a.add(ir::term{boolean, {}, ir::li_bool{true}});
  auto x = a.add(ir::binding{"x", integer, {}});
  auto y = a.add(ir::binding{"y", integer, {}});
  auto xb = a.add(ir::binding{"bool", boolean, {}});
  auto fn = a.add(ir::term{arrow, {}, ir::abst{x, one}});
  auto fn2 = a.add(ir::term{two_arrows, {}, ir::abst_chain{{x, y}, one}});
  EXPECT_NO_THROW(ir::verify(a, fn2, types));
  auto call = a.add(ir::term{integer, {}, ir::appl_chain{fn2, {one, one}}});
  EXPECT_NO_THROW(ir::verify(a, call, types));
  std::vector<ir::term_id> bad;
  bad.push_back(a.add(ir::term{integer, {}, ir::appl{fn, yes}}));
  bad.push_back(a.add(ir::term{integer, {}, ir::ifexpr{one, one, one}}));
  bad.push_back(a.add(ir::term{integer, {}, ir::ifexpr{yes, one, yes}}));
  bad.push_back(a.add(ir::term{integer, {}, ir::binop{ir::binary_op::add, one, yes}}));
  bad.push_back(a.add(ir::term{boolean, {}, ir::binop{ir::binary_op::equal, fn, fn}}));
  bad.push_back(a.add(ir::term{arrow, {}, ir::abst_chain{{x}, one}}));
  bad.push_back(a.add(ir::term{integer, {}, ir::appl_chain{fn, {one}}}));
  bad.push_back(a.add(ir::term{two_arrows, {}, ir::abst_chain{{x, xb}, one}}));
  bad.push_back(a.add(ir::term{two_arrows, {}, ir::abst_chain{{x, x}, one}}));
  bad.push_back(a.add(ir::term{integer, {}, ir::appl_chain{fn2, {one, yes}}}));
  bad.push_back(a.add(ir::term{integer, {}, ir::appl_chain{fn, {one, one}}}));
  for (auto id : bad) EXPECT_THROW(ir::verify(a, id, types), ir::verify_err) << id.index;
}

TEST(IRVerify, Regions) {
  sema::type_arena types;
  ir::arena a;
  auto integer = types.integer();
  auto boolean = types.boolean();
  auto p = a.add(ir::binding{"p", integer, {}});
  auto q = a.add(ir::binding{"q", integer, {}});
  auto local = a.add(ir::binding{"local", integer, {}});
  auto one = a.add(ir::term{integer, {}, ir::li_int{1}});
  auto yes = a.add(ir::term{boolean, {}, ir::li_bool{true}});
  auto p_ref = a.add(ir::term{integer, {}, ir::var{p}});
  auto q_ref = a.add(ir::term{integer, {}, ir::var{q}});
  auto local_ref = a.add(ir::term{integer, {}, ir::var{local}});
  ir::region r{{0},
               {{{p}, {{local, p_ref}}, ir::branch{yes, {{1}, {local_ref}}, {{2}, {}}}},
                {{q}, {}, ir::jump{{2}, {}}},
                {{}, {}, ir::yield{one}}},
               {one}};
  auto check = [&](const ir::region& region) { return a.add(ir::term{integer, {}, region}); };
  EXPECT_NO_THROW(ir::verify(a, check(r), types));
  auto outer = a.add(ir::binding{"outer", integer, {}});
  auto outer_ref = a.add(ir::term{integer, {}, ir::var{outer}});
  auto captured = r;
  captured.entry_args[0] = outer_ref;
  auto captured_region = check(captured);
  auto lambda = a.add(ir::term{types.arrow(integer, integer), {}, ir::abst{outer, captured_region}});
  EXPECT_NO_THROW(ir::verify(a, lambda, types));
  auto bad = r;
  bad.blocks[0].definitions[0].value = local_ref;
  EXPECT_THROW(ir::verify(a, check(bad), types), ir::verify_err);
  bad = r;
  bad.blocks[0].definitions[0].value = yes;
  EXPECT_THROW(ir::verify(a, check(bad), types), ir::verify_err);
  bad = r;
  std::get<ir::branch>(bad.blocks[0].end).cond = one;
  EXPECT_THROW(ir::verify(a, check(bad), types), ir::verify_err);
  bad = r;
  bad.entry_args[0] = yes;
  EXPECT_THROW(ir::verify(a, check(bad), types), ir::verify_err);
  bad = r;
  bad.entry_args.clear();
  EXPECT_THROW(ir::verify(a, check(bad), types), ir::verify_err);
  bad = r;
  std::get<ir::branch>(bad.blocks[0].end).then_jump.args[0] = yes;
  EXPECT_THROW(ir::verify(a, check(bad), types), ir::verify_err);
  bad = r;
  std::get<ir::branch>(bad.blocks[0].end).then_jump.args.clear();
  EXPECT_THROW(ir::verify(a, check(bad), types), ir::verify_err);
  bad = r;
  bad.blocks[2].end = ir::yield{yes};
  EXPECT_THROW(ir::verify(a, check(bad), types), ir::verify_err);
  bad = r;
  bad.blocks[2].end = ir::jump{{0}, {one}};
  EXPECT_THROW(ir::verify(a, check(bad), types), ir::verify_err);
  bad = r;
  bad.blocks.push_back({{}, {}, ir::jump{{3}, {}}});
  EXPECT_THROW(ir::verify(a, check(bad), types), ir::verify_err);
  bad = r;
  bad.blocks[2].end = ir::jump{{999}, {}};
  EXPECT_THROW(ir::verify(a, check(bad), types), ir::verify_err);
  bad = r;
  bad.entry = {999};
  EXPECT_THROW(ir::verify(a, check(bad), types), ir::verify_err);
  bad = r;
  bad.blocks.clear();
  EXPECT_THROW(ir::verify(a, check(bad), types), ir::verify_err);
  bad = r;
  bad.blocks[0].params.push_back(p);
  bad.entry_args.push_back(one);
  EXPECT_THROW(ir::verify(a, check(bad), types), ir::verify_err);
  bad = r;
  bad.blocks[1].params[0] = {999};
  EXPECT_THROW(ir::verify(a, check(bad), types), ir::verify_err);
  bad = r;
  bad.blocks[2].end = ir::yield{q_ref};
  EXPECT_THROW(ir::verify(a, check(bad), types), ir::verify_err);
}
}  // namespace tests
