#include <stdexcept>
#include <vector>
#include <iostream>

// Constructor tags: 0=Z, 1=S, 2=Off, 3=On, 4=Nil, 5=Cons
struct Value {
  int tag;
  std::vector<Value> fields;
};

// LUCA: negate
Value g9([[maybe_unused]] Value v6) {
  return ([&]() -> Value {
    const Value matched = v6;
    switch (matched.tag) {
      case 2: {
        return Value{3, {}};
      }
      case 3: {
        return Value{2, {}};
      }
    }
    throw std::runtime_error("bad tag");
  }());
}

// LUCA: flip
Value g10([[maybe_unused]] Value v8, [[maybe_unused]] Value v9) {
  return ([&]() -> Value {
    const Value matched = v9;
    switch (matched.tag) {
      case 4: {
        return Value{4, {}};
      }
      case 5: {
        [[maybe_unused]] const Value v10 = matched.fields.at(0);
        [[maybe_unused]] const Value v11 = matched.fields.at(1);
        [[maybe_unused]] const Value v12 = matched.fields.at(2);
        return Value{5, {v10, g9(v11), g10(v10, v12)}};
      }
    }
    throw std::runtime_error("bad tag");
  }());
}

// LUCA: exposed_index
Value g11([[maybe_unused]] Value v15, [[maybe_unused]] Value v16) {
  return v15;
}

// LUCA: class
Value g15([[maybe_unused]] Value v30) {
  return v30;
}

// LUCA: flip_on
Value g16() {
  return ([&]() -> Value {
    const Value matched = g10(Value{1, {Value{0, {}}}}, Value{5, {Value{0, {}}, Value{3, {}}, Value{4, {}}}});
    switch (matched.tag) {
      case 4: {
        return Value{2, {}};
      }
      case 5: {
        [[maybe_unused]] const Value v31 = matched.fields.at(0);
        [[maybe_unused]] const Value v32 = matched.fields.at(1);
        [[maybe_unused]] const Value v33 = matched.fields.at(2);
        return g9(v32);
      }
    }
    throw std::runtime_error("bad tag");
  }());
}

// LUCA: index_observed
Value g17() {
  return ([&]() -> Value {
    const Value matched = g11(Value{1, {Value{0, {}}}}, Value{5, {Value{0, {}}, Value{3, {}}, Value{4, {}}}});
    switch (matched.tag) {
      case 0: {
        return Value{2, {}};
      }
      case 1: {
        [[maybe_unused]] const Value v36 = matched.fields.at(0);
        return g15(Value{3, {}});
      }
    }
    throw std::runtime_error("bad tag");
  }());
}
