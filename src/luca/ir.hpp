#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

#include "diag.hpp"
#include "type.hpp"

namespace ir {

// IDs are arena-local; block IDs are region-local.
struct term_id {
  std::size_t index;
  friend bool operator==(term_id, term_id) = default;
};
struct binding_id {
  std::size_t index;
  friend bool operator==(binding_id, binding_id) = default;
};
struct block_id {
  std::size_t index;
  friend bool operator==(block_id, block_id) = default;
};

struct binding {
  std::string name;
  sema::type_id type;
  std::optional<src_range> loc;
};
struct li_int {
  std::int32_t value;
};
struct li_bool {
  bool value;
};
struct var {
  binding_id binding;
};
struct abst {
  binding_id param;
  term_id body;
};
struct appl {
  term_id func;
  term_id arg;
};
// Chains group two or more curried operations, preserving partial application
// and sequential application of arguments.
struct abst_chain {
  std::vector<binding_id> params;
  term_id body;
};
struct appl_chain {
  term_id func;
  std::vector<term_id> args;
};
struct let_expr {
  binding_id binding;
  term_id bound;
  term_id body;
};
enum class unary_op { negate };
enum class binary_op { add, subtract, multiply, divide, equal, not_equal, greater, less };
struct unary {
  unary_op op;
  term_id operand;
};
struct binop {
  binary_op op;
  term_id left;
  term_id right;
};
struct ifexpr {
  term_id cond;
  term_id then;
  term_id els;
};

struct def {
  binding_id binding;
  term_id value;
};
struct jump {
  block_id target;
  std::vector<term_id> args;
};
struct branch {
  term_id cond;
  jump then_jump;
  jump else_jump;
};
struct yield {
  term_id value;
};
using terminator = std::variant<jump, branch, yield>;
struct block {
  std::vector<binding_id> params;
  // Bindings become visible to subsequent definitions and the terminator.
  std::vector<def> definitions;
  terminator end;
};
// Entry and jump arguments initialize block parameters in order. Branch
// conditions are boolean; yields have the region's type.
// The control-flow graph must be acyclic (forward-only in a topological order).
struct region {
  block_id entry;
  std::vector<block> blocks;
  std::vector<term_id> entry_args;
};

// Checks all blocks, including unreachable ones; invalid targets return false.
bool is_acyclic(const region& r);

using term_value =
    std::variant<li_int, li_bool, var, abst, appl, abst_chain, appl_chain, let_expr, unary, binop, ifexpr, region>;
struct term {
  sema::type_id type;
  std::optional<src_range> loc;
  term_value value;
};

// Nodes are immutable; add() may invalidate references. IDs survive additions and moves.
class arena {
 public:
  term_id add(term expr);
  binding_id add(binding b);
  const term& get(term_id id) const { return terms_.at(id.index); }
  const binding& get(binding_id id) const { return bindings_.at(id.index); }
  std::size_t term_count() const noexcept { return terms_.size(); }
  std::size_t binding_count() const noexcept { return bindings_.size(); }

 private:
  std::vector<term> terms_;
  std::vector<binding> bindings_;
};

struct root {
  arena nodes;
  term_id term;
};

struct verify_err : std::runtime_error {
  using std::runtime_error::runtime_error;
};

void verify(const arena& nodes, term_id root, const sema::type_arena& types);
void verify(const root& program_root, const sema::type_arena& types);

// Preorder over syntactic occurrences; does not follow edges. Do not mutate nodes.
void traverse(const arena& nodes, term_id root, const std::function<void(term_id, const term&)>& visitor);

// Bottom-up over occurrences; preserves unchanged nodes and the input. Replacements
// must retain type and scope. Shared IDs do not imply shared evaluation.
term_id rewrite(arena& nodes, term_id root, const std::function<term_id(arena&, term_id)>& transform);

// Group consecutive lambdas and applications without changing their behavior.
term_id group_currying(arena& nodes, term_id root);

// Free bindings in first-use order. Region bindings are local to their block;
// entry arguments use the enclosing scope.
std::vector<binding_id> free_bindings(const arena& nodes, term_id root);

}  // namespace ir
