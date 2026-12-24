#include <gmpxx.h>
#include <stdexcept>
#include <string>
#include <vector>

namespace Generated {
namespace luca_runtime {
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
::Generated::luca_runtime::V Nil() { return {11, 0, {}}; }
::Generated::luca_runtime::V Cons([[maybe_unused]] ::Generated::luca_runtime::V n, [[maybe_unused]] ::Generated::luca_runtime::V head, [[maybe_unused]] ::Generated::luca_runtime::V tail) { return {12, 0, {n, head, tail}}; }
::Generated::luca_runtime::V negate([[maybe_unused]] ::Generated::luca_runtime::V b) { return ([&]() -> ::Generated::luca_runtime::V { const ::Generated::luca_runtime::V luca_match = b; if (luca_match.tag != ::Generated::luca_runtime::bool_tag) throw ::std::runtime_error("expected Bool"); if (luca_match.n == 0) { return ::Generated::luca_runtime::truth(true); } if (luca_match.n == 1) { return ::Generated::luca_runtime::truth(false); } throw ::std::runtime_error("invalid match value"); }()); }
::Generated::luca_runtime::V twice([[maybe_unused]] ::Generated::luca_runtime::V n) { return ([&]() -> ::Generated::luca_runtime::V { const ::Generated::luca_runtime::V luca_match = n; if (luca_match.tag != ::Generated::luca_runtime::nat_tag || luca_match.n < 0) throw ::std::runtime_error("expected Nat"); if (luca_match.n == 0) { return ::Generated::luca_runtime::number(::Generated::luca_runtime::nat_tag, ::std::string("0")); } if (luca_match.n > 0) { [[maybe_unused]] auto p = ::Generated::luca_runtime::number(::Generated::luca_runtime::nat_tag, ::mpz_class(luca_match.n - 1)); return ::Generated::luca_runtime::succ(::Generated::luca_runtime::succ(::Generated::twice(p))); } throw ::std::runtime_error("invalid match value"); }()); }
::Generated::luca_runtime::V flip([[maybe_unused]] ::Generated::luca_runtime::V n, [[maybe_unused]] ::Generated::luca_runtime::V xs) { return ([&]() -> ::Generated::luca_runtime::V { const ::Generated::luca_runtime::V luca_match = xs; if (luca_match.tag == 11) { return ::Generated::Nil(); } if (luca_match.tag == 12) { [[maybe_unused]] auto m = luca_match.fields.at(0); [[maybe_unused]] auto b = luca_match.fields.at(1); [[maybe_unused]] auto tail = luca_match.fields.at(2); return ::Generated::Cons(m, ::Generated::negate(b), ::Generated::flip(m, tail)); } throw ::std::runtime_error("invalid match value"); }()); }
::Generated::luca_runtime::V exposed_index([[maybe_unused]] ::Generated::luca_runtime::V n, [[maybe_unused]] ::Generated::luca_runtime::V xs) { return n; }
::Generated::luca_runtime::V identity([[maybe_unused]] ::Generated::luca_runtime::V x) { return x; }
::Generated::luca_runtime::V nat_calc([[maybe_unused]] ::Generated::luca_runtime::V a, [[maybe_unused]] ::Generated::luca_runtime::V b) { return ([&]() -> ::Generated::luca_runtime::V { auto x = ::Generated::luca_runtime::calculate(::Generated::luca_runtime::nat_tag, "-", a, b); return ::Generated::luca_runtime::calculate(::Generated::luca_runtime::nat_tag, "+", x, ::Generated::luca_runtime::calculate(::Generated::luca_runtime::nat_tag, "*", a, b)); }()); }
::Generated::luca_runtime::V nat_div([[maybe_unused]] ::Generated::luca_runtime::V a, [[maybe_unused]] ::Generated::luca_runtime::V b) { return ::Generated::luca_runtime::calculate(::Generated::luca_runtime::nat_tag, "/", a, b); }
::Generated::luca_runtime::V nat_rem([[maybe_unused]] ::Generated::luca_runtime::V a, [[maybe_unused]] ::Generated::luca_runtime::V b) { return ::Generated::luca_runtime::calculate(::Generated::luca_runtime::nat_tag, "%", a, b); }
::Generated::luca_runtime::V z_div([[maybe_unused]] ::Generated::luca_runtime::V a, [[maybe_unused]] ::Generated::luca_runtime::V b) { return ::Generated::luca_runtime::calculate(::Generated::luca_runtime::z_tag, "/", a, b); }
::Generated::luca_runtime::V z_rem([[maybe_unused]] ::Generated::luca_runtime::V a, [[maybe_unused]] ::Generated::luca_runtime::V b) { return ::Generated::luca_runtime::calculate(::Generated::luca_runtime::z_tag, "%", a, b); }
::Generated::luca_runtime::V z_calc([[maybe_unused]] ::Generated::luca_runtime::V a, [[maybe_unused]] ::Generated::luca_runtime::V b) { return ::Generated::luca_runtime::calculate(::Generated::luca_runtime::z_tag, "-", ::Generated::luca_runtime::calculate(::Generated::luca_runtime::z_tag, "+", ::Generated::luca_runtime::neg(::Generated::luca_runtime::calculate(::Generated::luca_runtime::z_tag, "*", a, b)), a), b); }
::Generated::luca_runtime::V check_negate() { return ::Generated::negate(::Generated::luca_runtime::truth(false)); }
::Generated::luca_runtime::V check_identity() { return ::Generated::identity(::Generated::luca_runtime::truth(true)); }
::Generated::luca_runtime::V check_vector() { return ([&]() -> ::Generated::luca_runtime::V { const ::Generated::luca_runtime::V luca_match = ::Generated::flip(::Generated::luca_runtime::succ(::Generated::luca_runtime::number(::Generated::luca_runtime::nat_tag, ::std::string("0"))), ::Generated::Cons(::Generated::luca_runtime::number(::Generated::luca_runtime::nat_tag, ::std::string("0")), ::Generated::luca_runtime::truth(true), ::Generated::Nil())); if (luca_match.tag == 11) { return ::Generated::luca_runtime::truth(false); } if (luca_match.tag == 12) { [[maybe_unused]] auto m = luca_match.fields.at(0); [[maybe_unused]] auto b = luca_match.fields.at(1); [[maybe_unused]] auto tail = luca_match.fields.at(2); return ::Generated::negate(b); } throw ::std::runtime_error("invalid match value"); }()); }
} // namespace Generated
