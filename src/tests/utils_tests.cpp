#include <cstddef>
#include <stdexcept>
#include <type_traits>

#include <gtest/gtest.h>

#include "luca/utils.hpp"

namespace {

static_assert(!std::is_copy_constructible_v<luca::detail::nesting_guard<2>>);
static_assert(!std::is_copy_assignable_v<luca::detail::nesting_guard<2>>);
static_assert(!std::is_move_constructible_v<luca::detail::nesting_guard<2>>);
static_assert(!std::is_move_assignable_v<luca::detail::nesting_guard<2>>);

TEST(Utils, NestingGuard_WithNestedScopes_ShouldRestoreDepthSucc) {
  std::size_t depth = 0;
  auto error = [] { return std::runtime_error{"limit"}; };
  {
    luca::detail::nesting_guard<2> outer{depth, error};
    EXPECT_EQ(depth, 1);
    {
      luca::detail::nesting_guard<2> inner{depth, error};
      EXPECT_EQ(depth, 2);
    }
    EXPECT_EQ(depth, 1);
  }
  EXPECT_EQ(depth, 0);
}

TEST(Utils, NestingGuard_WithExceededLimit_ShouldThrowWithoutIncrementingFail) {
  std::size_t depth = 0;
  int calls = 0;
  auto error = [&] {
    ++calls;
    return std::runtime_error{"limit"};
  };
  {
    luca::detail::nesting_guard<1> outer{depth, error};
    EXPECT_EQ(calls, 0);
    auto enter = [&] { luca::detail::nesting_guard<1> inner{depth, error}; };
    EXPECT_THROW(enter(), std::runtime_error);
    EXPECT_EQ(depth, 1);
    EXPECT_EQ(calls, 1);
  }
  EXPECT_EQ(depth, 0);
  depth = 2;
  auto enter = [&] { luca::detail::nesting_guard<1> inner{depth, error}; };
  EXPECT_THROW(enter(), std::runtime_error);
  EXPECT_EQ(depth, 2);
  EXPECT_EQ(calls, 2);
}

TEST(Utils, NestingGuard_WithThrowingErrorFactory_ShouldPreserveDepthFail) {
  std::size_t depth = 0;
  auto enter = [&] {
    luca::detail::nesting_guard<0> guard{depth, []() -> std::runtime_error { throw std::logic_error{"factory"}; }};
  };
  EXPECT_THROW(enter(), std::logic_error);
  EXPECT_EQ(depth, 0);
}

TEST(Utils, NestingGuard_WithExceptionInScope_ShouldRestoreDepthSucc) {
  std::size_t depth = 7;
  auto run = [&] {
    auto error = [] { return std::runtime_error{"limit"}; };
    luca::detail::nesting_guard<9> outer{depth, error};
    luca::detail::nesting_guard<9> inner{depth, error};
    throw std::logic_error{"body"};
  };
  EXPECT_THROW(run(), std::logic_error);
  EXPECT_EQ(depth, 7);
}

}  // namespace
