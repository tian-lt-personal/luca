#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "luca/ast.hpp"
#include "luca/diag.hpp"

namespace luca::ir {

// IDs are local to a module and remain valid when it moves.
struct term_id {
  std::size_t index;
  friend bool operator==(term_id, term_id) = default;
};
struct local_id {
  std::size_t index;
  friend bool operator==(local_id, local_id) = default;
};
struct global_id {
  std::size_t index;
  friend bool operator==(global_id, global_id) = default;
};
struct universe_meta {
  std::size_t index;
  friend bool operator==(universe_meta, universe_meta) = default;
};
struct universe_parameter {
  std::size_t index;
  friend bool operator==(universe_parameter, universe_parameter) = default;
};
struct universe_zero {};
struct universe_atom {
  std::variant<universe_zero, universe_parameter, universe_meta> base;
  std::size_t offset = 0;
};
struct universe_level {
  std::vector<universe_atom> maximum;
};
enum class universe_relation { equal, less_equal };
struct universe_constraint {
  universe_level left;
  universe_relation relation;
  universe_level right;
};
struct universe_context {
  std::vector<universe_parameter> parameters;
  std::vector<universe_constraint> constraints;
};

enum class global_kind { builtin, inductive, ctor, definition };
enum class builtin { nat, zero, succ, integer, boolean, bfalse, btrue, equality, refl, congruence };
struct global {
  std::string name;
  global_kind kind;
  std::optional<builtin> primitive;
  std::optional<global_id> family;
  std::optional<source_range> loc;
};

// An absent type is an obligation for elaboration, not an implicit Type.
struct local {
  std::string name;
  std::optional<term_id> type;
  std::optional<source_range> loc;
};

enum class sort_kind { prop, type };
struct sort {
  sort_kind kind;
  std::optional<universe_level> level;
};
struct local_ref {
  local_id id;
};
struct global_ref {
  global_id id;
  // No instance means universe instantiation has not been solved.
  std::optional<std::vector<universe_level>> universe_instance;
};
struct product {
  local_id parameter;
  term_id body;
};
struct lambda {
  local_id parameter;
  term_id body;
};
struct application {
  term_id function;
  std::vector<term_id> arguments;
};
struct let {
  local_id binding;
  term_id value;
  term_id body;
};

enum class numeric_type { nat, integer };
struct literal {
  std::string digits;
  std::optional<numeric_type> type;
};
enum class arithmetic_op { positive, negative, add, subtract, multiply, divide, remainder };
struct arithmetic {
  arithmetic_op op;
  std::vector<term_id> operands;
  std::optional<numeric_type> type;
};
struct branch {
  global_id ctor;
  std::vector<local_id> fields;
  term_id body;
  source_range loc;
};
enum class motive_origin { explicit_motive, inferred, unresolved };
struct motive {
  motive_origin origin;
  std::vector<local_id> indices;
  local_id subject;
  std::optional<term_id> result;
};
struct case_expr {
  global_id family;
  term_id scrutinee;
  // Absent arguments require type elaboration.
  std::optional<std::vector<term_id>> parameters;
  std::optional<std::vector<term_id>> scrutinee_indices;
  motive return_motive;
  std::vector<branch> branches;
};
using term_value =
    std::variant<sort, local_ref, global_ref, product, lambda, application, let, literal, arithmetic, case_expr>;
struct term {
  source_range loc;
  std::optional<term_id> type;
  term_value value;
};

struct ctor {
  global_id id;
  std::vector<local_id> fields;
  term_id result_type;
  source_range loc;
};
struct inductive {
  global_id id;
  std::optional<universe_context> universes;
  std::vector<local_id> parameters;
  std::vector<local_id> indices;
  term_id result_sort;
  std::vector<ctor> constructors;
  source_range loc;
};
enum class definition_role { function, theorem, test };
enum class transparency { transparent, opaque };
struct definition {
  global_id id;
  std::optional<universe_context> universes;
  definition_role role;
  std::vector<local_id> parameters;
  term_id result_type;
  term_id body;
  std::optional<local_id> decreases;
  transparency visibility;
  source_range loc;
};
using declaration = std::variant<inductive, definition>;

namespace detail {
class builder;
}

// The module borrows the AST's source. The AST must outlive the module and
// must not be moved or assigned while the module uses its source.
// IDs survive moving the module; reacquire node references after a move.
class module {
 public:
  module(module&&) = default;
  module& operator=(module&&) = default;
  module(const module&) = delete;
  module& operator=(const module&) = delete;

  [[nodiscard]] const term& get(term_id id) const { return terms_.at(id.index); }
  [[nodiscard]] const local& get(local_id id) const { return locals_.at(id.index); }
  [[nodiscard]] const global& get(global_id id) const { return globals_.at(id.index); }
  [[nodiscard]] const std::vector<declaration>& declarations() const noexcept { return declarations_; }
  [[nodiscard]] std::string_view source() const noexcept { return source_; }
  [[nodiscard]] std::size_t term_count() const noexcept { return terms_.size(); }
  [[nodiscard]] std::size_t local_count() const noexcept { return locals_.size(); }
  [[nodiscard]] std::size_t global_count() const noexcept { return globals_.size(); }
  [[nodiscard]] std::size_t universe_meta_count() const noexcept { return universe_metas_; }

 private:
  friend class detail::builder;
  explicit module(std::string_view source) : source_(source) {}

  std::string_view source_;
  std::vector<term> terms_;
  std::vector<local> locals_;
  std::vector<global> globals_;
  std::vector<declaration> declarations_;
  std::size_t universe_metas_ = 0;
};

class ir_error : public diagnostic_error {
 public:
  using diagnostic_error::diagnostic_error;
};

// Produces a resolved candidate, not a checked or backend-ready core.
[[nodiscard]] module lower(const ast::program& program);

}  // namespace luca::ir
