#include <gmpxx.h>
#include <stdexcept>
#include <string>
#include <vector>

namespace Generated_1 {
namespace luca_runtime_1 {
constexpr int nat_tag = -1, z_tag = -2, bool_tag = -3;
struct V { int tag; mpz_class n; ::std::vector<V> fields; };
V number(int tag, const ::std::string& s) { return {tag, mpz_class(s, 10), {}}; }
V number(int tag, const mpz_class& n) { return {tag, n, {}}; }
V truth(bool b) { return {bool_tag, b ? 1 : 0, {}}; }
V calculate(int tag, const ::std::string& op, const V& a, const V& b) {
  if (a.tag != tag || b.tag != tag) throw ::std::runtime_error("numeric type mismatch");
  mpz_class n;
  if (op == "+") n = a.n + b.n;
  else if (op == "-") { n = a.n - b.n; if (tag == nat_tag && n < 0) n = 0; }
  else if (op == "*") n = a.n * b.n;
  else if (op == "/") { if (b.n == 0) n = 0; else mpz_tdiv_q(n.get_mpz_t(), a.n.get_mpz_t(), b.n.get_mpz_t()); }
  else if (op == "%") { if (b.n == 0) n = a.n; else mpz_tdiv_r(n.get_mpz_t(), a.n.get_mpz_t(), b.n.get_mpz_t()); }
  else throw ::std::runtime_error("unknown numeric operation");
  return number(tag, n);
}
V neg(const V& a) {
  if (a.tag != z_tag) throw ::std::runtime_error("negative expects Z");
  return number(z_tag, mpz_class(-a.n));
}
V succ(const V& a) {
  if (a.tag != nat_tag || a.n < 0) throw ::std::runtime_error("Succ expects Nat");
  return number(nat_tag, mpz_class(a.n + 1));
}
} // runtime
::Generated_1::luca_runtime_1::V Marker() { return {11, 0, {}}; }
::Generated_1::luca_runtime_1::V Wrap([[maybe_unused]] ::Generated_1::luca_runtime_1::V value) { return {13, 0, {value}}; }
::Generated_1::luca_runtime_1::V class_luca_1([[maybe_unused]] ::Generated_1::luca_runtime_1::V _) { return _; }
::Generated_1::luca_runtime_1::V class_luca([[maybe_unused]] ::Generated_1::luca_runtime_1::V value) { return value; }
::Generated_1::luca_runtime_1::V call_class([[maybe_unused]] ::Generated_1::luca_runtime_1::V class_luca_1) { return ::Generated_1::class_luca_1(class_luca_1); }
::Generated_1::luca_runtime_1::V fix_luca([[maybe_unused]] ::Generated_1::luca_runtime_1::V value) { return value; }
::Generated_1::luca_runtime_1::V fix([[maybe_unused]] ::Generated_1::luca_runtime_1::V fix_luca_1, [[maybe_unused]] ::Generated_1::luca_runtime_1::V n) { return ([&]() -> ::Generated_1::luca_runtime_1::V { const ::Generated_1::luca_runtime_1::V luca_match_1 = n; if (luca_match_1.tag != ::Generated_1::luca_runtime_1::nat_tag || luca_match_1.n < 0) throw ::std::runtime_error("expected Nat"); if (luca_match_1.n == 0) { return fix_luca_1; } if (luca_match_1.n > 0) { [[maybe_unused]] auto p = ::Generated_1::luca_runtime_1::number(::Generated_1::luca_runtime_1::nat_tag, ::mpz_class(luca_match_1.n - 1)); return ::Generated_1::fix(fix_luca_1, p); } throw ::std::runtime_error("invalid match value"); }()); }
::Generated_1::luca_runtime_1::V EOF_luca([[maybe_unused]] ::Generated_1::luca_runtime_1::V EOF_luca) { return EOF_luca; }
::Generated_1::luca_runtime_1::V V([[maybe_unused]] ::Generated_1::luca_runtime_1::V V) { return V; }
::Generated_1::luca_runtime_1::V number([[maybe_unused]] ::Generated_1::luca_runtime_1::V number) { return number; }
::Generated_1::luca_runtime_1::V truth([[maybe_unused]] ::Generated_1::luca_runtime_1::V truth) { return truth; }
::Generated_1::luca_runtime_1::V Luca([[maybe_unused]] ::Generated_1::luca_runtime_1::V Luca) { return Luca; }
::Generated_1::luca_runtime_1::V Generated([[maybe_unused]] ::Generated_1::luca_runtime_1::V Generated) { return Generated; }
::Generated_1::luca_runtime_1::V module_capture([[maybe_unused]] ::Generated_1::luca_runtime_1::V Luca_1) { return ::Generated_1::class_luca_1(Luca_1); }
::Generated_1::luca_runtime_1::V luca_runtime([[maybe_unused]] ::Generated_1::luca_runtime_1::V luca_runtime) { return luca_runtime; }
::Generated_1::luca_runtime_1::V luca_match([[maybe_unused]] ::Generated_1::luca_runtime_1::V luca_match) { return ([&]() -> ::Generated_1::luca_runtime_1::V { const ::Generated_1::luca_runtime_1::V luca_match_1 = luca_match; if (luca_match_1.tag != ::Generated_1::luca_runtime_1::bool_tag) throw ::std::runtime_error("expected Bool"); if (luca_match_1.n == 0) { return ::Generated_1::luca_runtime_1::truth(true); } if (luca_match_1.n == 1) { return luca_match; } throw ::std::runtime_error("invalid match value"); }()); }
::Generated_1::luca_runtime_1::V std([[maybe_unused]] ::Generated_1::luca_runtime_1::V std) { return std; }
::Generated_1::luca_runtime_1::V Corelib([[maybe_unused]] ::Generated_1::luca_runtime_1::V Corelib) { return Corelib; }
::Generated_1::luca_runtime_1::V bool_luca([[maybe_unused]] ::Generated_1::luca_runtime_1::V bool_luca) { return bool_luca; }
::Generated_1::luca_runtime_1::V eq([[maybe_unused]] ::Generated_1::luca_runtime_1::V eq) { return eq; }
::Generated_1::luca_runtime_1::V false_luca([[maybe_unused]] ::Generated_1::luca_runtime_1::V false_luca) { return false_luca; }
::Generated_1::luca_runtime_1::V nat_collision([[maybe_unused]] ::Generated_1::luca_runtime_1::V n) { return ::Generated_1::luca_runtime_1::calculate(::Generated_1::luca_runtime_1::nat_tag, "+", n, ::Generated_1::luca_runtime_1::number(::Generated_1::luca_runtime_1::nat_tag, ::std::string("1"))); }
::Generated_1::luca_runtime_1::V z_collision([[maybe_unused]] ::Generated_1::luca_runtime_1::V z) { return ::Generated_1::luca_runtime_1::calculate(::Generated_1::luca_runtime_1::z_tag, "+", ::Generated_1::luca_runtime_1::calculate(::Generated_1::luca_runtime_1::z_tag, "*", ::Generated_1::luca_runtime_1::neg(z), ::Generated_1::luca_runtime_1::number(::Generated_1::luca_runtime_1::z_tag, ::std::string("2"))), ::Generated_1::luca_runtime_1::number(::Generated_1::luca_runtime_1::z_tag, ::std::string("1"))); }
::Generated_1::luca_runtime_1::V import([[maybe_unused]] ::Generated_1::luca_runtime_1::V module) { return module; }
::Generated_1::luca_runtime_1::V luca_two_under([[maybe_unused]] ::Generated_1::luca_runtime_1::V luca_Var) { return luca_Var; }
::Generated_1::luca_runtime_1::V _entry([[maybe_unused]] ::Generated_1::luca_runtime_1::V _arg) { return _arg; }
::Generated_1::luca_runtime_1::V shadow_let([[maybe_unused]] ::Generated_1::luca_runtime_1::V x) { return ([&]() -> ::Generated_1::luca_runtime_1::V { auto x_luca = x; return x_luca; }()); }
::Generated_1::luca_runtime_1::V shadow_branch([[maybe_unused]] ::Generated_1::luca_runtime_1::V b, [[maybe_unused]] ::Generated_1::luca_runtime_1::V n) { return ([&]() -> ::Generated_1::luca_runtime_1::V { const ::Generated_1::luca_runtime_1::V luca_match_1 = n; if (luca_match_1.tag != ::Generated_1::luca_runtime_1::nat_tag || luca_match_1.n < 0) throw ::std::runtime_error("expected Nat"); if (luca_match_1.n == 0) { return b; } if (luca_match_1.n > 0) { [[maybe_unused]] auto b = ::Generated_1::luca_runtime_1::number(::Generated_1::luca_runtime_1::nat_tag, ::mpz_class(luca_match_1.n - 1)); return ([&]() -> ::Generated_1::luca_runtime_1::V { const ::Generated_1::luca_runtime_1::V luca_match_1 = b; if (luca_match_1.tag != ::Generated_1::luca_runtime_1::nat_tag || luca_match_1.n < 0) throw ::std::runtime_error("expected Nat"); if (luca_match_1.n == 0) { return ::Generated_1::luca_runtime_1::truth(true); } if (luca_match_1.n > 0) { [[maybe_unused]] auto p = ::Generated_1::luca_runtime_1::number(::Generated_1::luca_runtime_1::nat_tag, ::mpz_class(luca_match_1.n - 1)); return ::Generated_1::luca_runtime_1::truth(false); } throw ::std::runtime_error("invalid match value"); }()); } throw ::std::runtime_error("invalid match value"); }()); }
::Generated_1::luca_runtime_1::V class_check() { return ::Generated_1::call_class(::Generated_1::luca_runtime_1::truth(true)); }
::Generated_1::luca_runtime_1::V inductive_check() { return ([&]() -> ::Generated_1::luca_runtime_1::V { const ::Generated_1::luca_runtime_1::V luca_match_1 = ::Generated_1::Wrap(::Generated_1::luca_runtime_1::truth(true)); if (luca_match_1.tag == 13) { [[maybe_unused]] auto value = luca_match_1.fields.at(0); return value; } throw ::std::runtime_error("invalid match value"); }()); }
::Generated_1::luca_runtime_1::V module_capture_check() { return ::Generated_1::module_capture(::Generated_1::luca_runtime_1::truth(true)); }
::Generated_1::luca_runtime_1::V recursion_check() { return ::Generated_1::fix(::Generated_1::luca_runtime_1::truth(true), ::Generated_1::luca_runtime_1::succ(::Generated_1::luca_runtime_1::number(::Generated_1::luca_runtime_1::nat_tag, ::std::string("0")))); }
::Generated_1::luca_runtime_1::V macro_check() { return ::Generated_1::EOF_luca(::Generated_1::luca_runtime_1::truth(true)); }
::Generated_1::luca_runtime_1::V helpers_check() { return ::Generated_1::V(::Generated_1::number(::Generated_1::truth(::Generated_1::luca_runtime(::Generated_1::luca_match(::Generated_1::luca_runtime_1::truth(true)))))); }
::Generated_1::luca_runtime_1::V modules_check() { return ::Generated_1::Luca(::Generated_1::Generated(::Generated_1::Corelib(::Generated_1::std(::Generated_1::luca_runtime_1::truth(true))))); }
::Generated_1::luca_runtime_1::V keywords_check() { return ::Generated_1::bool_luca(::Generated_1::import(::Generated_1::eq(::Generated_1::luca_runtime_1::truth(true)))); }
::Generated_1::luca_runtime_1::V false_check() { return ::Generated_1::false_luca(::Generated_1::luca_runtime_1::truth(true)); }
::Generated_1::luca_runtime_1::V underscore_check() { return ::Generated_1::_entry(::Generated_1::luca_two_under(::Generated_1::luca_runtime_1::truth(true))); }
::Generated_1::luca_runtime_1::V let_check() { return ::Generated_1::shadow_let(::Generated_1::luca_runtime_1::truth(true)); }
::Generated_1::luca_runtime_1::V branch_zero_check() { return ::Generated_1::shadow_branch(::Generated_1::luca_runtime_1::truth(true), ::Generated_1::luca_runtime_1::number(::Generated_1::luca_runtime_1::nat_tag, ::std::string("0"))); }
::Generated_1::luca_runtime_1::V branch_succ_check() { return ::Generated_1::shadow_branch(::Generated_1::luca_runtime_1::truth(false), ::Generated_1::luca_runtime_1::succ(::Generated_1::luca_runtime_1::number(::Generated_1::luca_runtime_1::nat_tag, ::std::string("0")))); }
} // namespace Generated_1
