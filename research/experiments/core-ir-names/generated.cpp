#include <stdexcept>
#include <vector>
#include <iostream>

namespace luca_program {

// Constructor tags: 0=Z, 1=S, 2=Off, 3=On, 4=Nil, 5=Cons
struct luca_value {
  int tag;
  ::std::vector<luca_value> fields;
};

// LUCA: N
using N = luca_value;

luca_value Z() {
  return luca_value{0, {}};
}

luca_value S(luca_value pred) {
  return luca_value{1, {pred}};
}

// LUCA: Bit
using Bit = luca_value;

luca_value Off() {
  return luca_value{2, {}};
}

luca_value On() {
  return luca_value{3, {}};
}

// LUCA: Vec
using Vec = luca_value;

luca_value Nil() {
  return luca_value{4, {}};
}

luca_value Cons(luca_value n, luca_value head, luca_value tail) {
  return luca_value{5, {n, head, tail}};
}

// LUCA: negate
luca_value negate([[maybe_unused]] luca_value b) {
  return ([&]() -> luca_value {
    const luca_value luca_match_1 = b;
    switch (luca_match_1.tag) {
      case 2: {
        return ::luca_program::On();
      }
      case 3: {
        return ::luca_program::Off();
      }
    }
    throw ::std::runtime_error("bad tag");
  }());
}

// LUCA: flip
luca_value flip([[maybe_unused]] luca_value n, [[maybe_unused]] luca_value xs) {
  return ([&]() -> luca_value {
    const luca_value luca_match_1 = xs;
    switch (luca_match_1.tag) {
      case 4: {
        return ::luca_program::Nil();
      }
      case 5: {
        [[maybe_unused]] const luca_value m = luca_match_1.fields.at(0);
        [[maybe_unused]] const luca_value b = luca_match_1.fields.at(1);
        [[maybe_unused]] const luca_value tail = luca_match_1.fields.at(2);
        return ::luca_program::Cons(m, ::luca_program::negate(b), ::luca_program::flip(m, tail));
      }
    }
    throw ::std::runtime_error("bad tag");
  }());
}

// LUCA: exposed_index
luca_value exposed_index([[maybe_unused]] luca_value n, [[maybe_unused]] luca_value xs) {
  return n;
}

// LUCA: class
luca_value class_luca_1([[maybe_unused]] luca_value _) {
  return _;
}

// LUCA: flip_on
luca_value flip_on() {
  return ([&]() -> luca_value {
    const luca_value luca_match_1 = ::luca_program::flip(::luca_program::S(::luca_program::Z()), ::luca_program::Cons(::luca_program::Z(), ::luca_program::On(), ::luca_program::Nil()));
    switch (luca_match_1.tag) {
      case 4: {
        return ::luca_program::Off();
      }
      case 5: {
        [[maybe_unused]] const luca_value m = luca_match_1.fields.at(0);
        [[maybe_unused]] const luca_value b = luca_match_1.fields.at(1);
        [[maybe_unused]] const luca_value tail = luca_match_1.fields.at(2);
        return ::luca_program::negate(b);
      }
    }
    throw ::std::runtime_error("bad tag");
  }());
}

// LUCA: index_observed
luca_value index_observed() {
  return ([&]() -> luca_value {
    const luca_value luca_match_1 = ::luca_program::exposed_index(::luca_program::S(::luca_program::Z()), ::luca_program::Cons(::luca_program::Z(), ::luca_program::On(), ::luca_program::Nil()));
    switch (luca_match_1.tag) {
      case 0: {
        return ::luca_program::Off();
      }
      case 1: {
        [[maybe_unused]] const luca_value pred = luca_match_1.fields.at(0);
        return ::luca_program::class_luca_1(::luca_program::On());
      }
    }
    throw ::std::runtime_error("bad tag");
  }());
}

// LUCA: class_luca
luca_value class_luca([[maybe_unused]] luca_value _) {
  return _;
}

// LUCA: call_class
luca_value call_class([[maybe_unused]] luca_value class_luca_1) {
  return ::luca_program::class_luca_1(class_luca_1);
}

// LUCA: fix_luca
luca_value fix_luca([[maybe_unused]] luca_value b) {
  return b;
}

// LUCA: fix
luca_value fix([[maybe_unused]] luca_value _) {
  return _;
}

// LUCA: cofix_luca
luca_value cofix_luca([[maybe_unused]] luca_value b) {
  return b;
}

// LUCA: cofix
luca_value cofix([[maybe_unused]] luca_value cofix_luca_1, [[maybe_unused]] luca_value n) {
  return ([&]() -> luca_value {
    const luca_value luca_match_1 = n;
    switch (luca_match_1.tag) {
      case 0: {
        return cofix_luca_1;
      }
      case 1: {
        [[maybe_unused]] const luca_value pred = luca_match_1.fields.at(0);
        return ::luca_program::cofix(cofix_luca_1, pred);
      }
    }
    throw ::std::runtime_error("bad tag");
  }());
}

// LUCA: EOF
luca_value EOF_luca([[maybe_unused]] luca_value matched) {
  return matched;
}

// LUCA: Value
luca_value Value([[maybe_unused]] luca_value Value) {
  return Value;
}

// LUCA: main
luca_value main([[maybe_unused]] luca_value b) {
  return b;
}

// LUCA: two__under
luca_value luca_two_under([[maybe_unused]] luca_value luca_Var) {
  return luca_Var;
}

// LUCA: _entry
luca_value _entry([[maybe_unused]] luca_value _arg) {
  return _arg;
}

// LUCA: matched
luca_value matched([[maybe_unused]] luca_value b) {
  return b;
}

// LUCA: luca_match
luca_value luca_match([[maybe_unused]] luca_value b) {
  return b;
}

// LUCA: bool
luca_value bool_luca([[maybe_unused]] luca_value b) {
  return b;
}

// LUCA: eq
luca_value eq([[maybe_unused]] luca_value b) {
  return b;
}

// LUCA: eq_refl
luca_value eq_refl([[maybe_unused]] luca_value b) {
  return b;
}

// LUCA: f_equal
luca_value f_equal([[maybe_unused]] luca_value b) {
  return b;
}

// LUCA: Corelib
luca_value Corelib([[maybe_unused]] luca_value b) {
  return b;
}

// LUCA: std
luca_value std([[maybe_unused]] luca_value std) {
  return std;
}

// LUCA: import
luca_value import([[maybe_unused]] luca_value module) {
  return module;
}

// LUCA: final
luca_value final([[maybe_unused]] luca_value override) {
  return override;
}

// LUCA: shadowed
luca_value shadowed([[maybe_unused]] luca_value outer, [[maybe_unused]] luca_value n, [[maybe_unused]] luca_value xs) {
  return ([&]() -> luca_value {
    const luca_value luca_match_1 = xs;
    switch (luca_match_1.tag) {
      case 4: {
        return outer;
      }
      case 5: {
        [[maybe_unused]] const luca_value n = luca_match_1.fields.at(0);
        [[maybe_unused]] const luca_value outer = luca_match_1.fields.at(1);
        [[maybe_unused]] const luca_value tail = luca_match_1.fields.at(2);
        return outer;
      }
    }
    throw ::std::runtime_error("bad tag");
  }());
}

// LUCA: collision_check
luca_value collision_check() {
  return ::luca_program::call_class(::luca_program::On());
}

// LUCA: rocq_keyword_check
luca_value rocq_keyword_check() {
  return ::luca_program::fix(::luca_program::On());
}

// LUCA: recursive_keyword_check
luca_value recursive_keyword_check() {
  return ::luca_program::cofix(::luca_program::On(), ::luca_program::S(::luca_program::Z()));
}

// LUCA: macro_check
luca_value macro_check() {
  return ::luca_program::EOF_luca(::luca_program::On());
}

// LUCA: runtime_type_check
luca_value runtime_type_check() {
  return ::luca_program::Value(::luca_program::On());
}

// LUCA: reserved_name_check
luca_value reserved_name_check() {
  return ::luca_program::_entry(::luca_program::luca_two_under(::luca_program::On()));
}

// LUCA: shadow_nil
luca_value shadow_nil() {
  return ::luca_program::shadowed(::luca_program::On(), ::luca_program::Z(), ::luca_program::Nil());
}

// LUCA: shadow_cons
luca_value shadow_cons() {
  return ::luca_program::shadowed(::luca_program::Off(), ::luca_program::S(::luca_program::Z()), ::luca_program::Cons(::luca_program::Z(), ::luca_program::On(), ::luca_program::Nil()));
}

// LUCA: helpers_check
luca_value helpers_check() {
  return ::luca_program::luca_match(::luca_program::matched(::luca_program::main(::luca_program::bool_luca(::luca_program::eq(::luca_program::Corelib(::luca_program::On()))))));
}

// LUCA: library_shadow_check
luca_value library_shadow_check() {
  return ::luca_program::f_equal(::luca_program::eq_refl(::luca_program::On()));
}

// LUCA: standard_namespace_check
luca_value standard_namespace_check() {
  return ::luca_program::std(::luca_program::On());
}

// LUCA: contextual_identifier_check
luca_value contextual_identifier_check() {
  return ::luca_program::final(::luca_program::import(::luca_program::On()));
}

}  // namespace luca_program
