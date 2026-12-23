#pragma once

#include <cstddef>
#include <utility>

namespace luca::detail {

template <std::size_t limit>
class nesting_guard {
 public:
  template <class F>
  nesting_guard(std::size_t& depth, F&& make_error) : depth_(depth) {
    if (depth_ >= limit) throw std::forward<F>(make_error)();
    ++depth_;
  }
  nesting_guard(const nesting_guard&) = delete;
  nesting_guard& operator=(const nesting_guard&) = delete;
  nesting_guard(nesting_guard&&) = delete;
  nesting_guard& operator=(nesting_guard&&) = delete;
  ~nesting_guard() { --depth_; }

 private:
  std::size_t& depth_;
};

template <class... T>
struct cases : T... {
  using T::operator()...;
};
template <class... T>
cases(T...) -> cases<T...>;

}  // namespace luca::detail
