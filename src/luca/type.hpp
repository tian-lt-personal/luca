#pragma once

#include <cstddef>
#include <flat_map>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace sema {

struct type_id {
  std::size_t index;
  friend bool operator==(type_id, type_id) = default;
};
struct type_int {};
struct type_bool {};
struct type_arrow {
  type_id from;
  type_id to;
};
using type = std::variant<type_int, type_bool, type_arrow>;

class type_arena {
 public:
  type_arena();
  const type& get(type_id id) const { return types_.at(id.index); }
  std::size_t size() const noexcept { return types_.size(); }
  type_id integer() const noexcept { return {0}; }
  type_id boolean() const noexcept { return {1}; }
  type_id arrow(type_id from, type_id to);

 private:
  std::vector<type> types_;
  std::flat_map<std::pair<std::size_t, std::size_t>, type_id> arrows_;
};

std::string format(const type_arena& types, type_id id);

}  // namespace sema
