#include <string>
#include <utility>

#include <gtest/gtest.h>

#include <luca/lexer.hpp>

namespace {

TEST(Lexer, IdentifiersAndWhitespace) {
  luca::lexer lexer{"  hello\n_world23 "};
  EXPECT_EQ(lexer.next(), (luca::token{luca::token_kind::identifier, 2, 7}));
  EXPECT_EQ(lexer.next(), (luca::token{luca::token_kind::identifier, 8, 16}));
  EXPECT_EQ(lexer.next(), (luca::token{luca::token_kind::end, 17, 17}));
  EXPECT_EQ(lexer.next(), (luca::token{luca::token_kind::end, 17, 17}));
}

TEST(Lexer, InvalidBytesDoNotStopScanning) {
  luca::lexer lexer{std::string{"a!\0b", 4}};
  EXPECT_EQ(lexer.next(), (luca::token{luca::token_kind::identifier, 0, 1}));
  EXPECT_EQ(lexer.next(), (luca::token{luca::token_kind::invalid, 1, 2}));
  EXPECT_EQ(lexer.next(), (luca::token{luca::token_kind::invalid, 2, 3}));
  EXPECT_EQ(lexer.next(), (luca::token{luca::token_kind::identifier, 3, 4}));
  EXPECT_EQ(lexer.next(), (luca::token{luca::token_kind::end, 4, 4}));
}

TEST(Lexer, EmptyInput) {
  luca::lexer lexer{""};
  EXPECT_EQ(lexer.next(), (luca::token{luca::token_kind::end, 0, 0}));
}

TEST(Lexer, CopiesKeepTheirPositionAndOwnTheirSource) {
  luca::lexer original{std::string{"first second"}};
  EXPECT_EQ(original.next(), (luca::token{luca::token_kind::identifier, 0, 5}));
  auto copy = original;
  luca::lexer assigned{"discarded"};
  assigned = original;
  EXPECT_EQ(copy.next(), (luca::token{luca::token_kind::identifier, 6, 12}));
  EXPECT_EQ(assigned.next(), (luca::token{luca::token_kind::identifier, 6, 12}));
  EXPECT_EQ(original.next(), (luca::token{luca::token_kind::identifier, 6, 12}));
}

TEST(Lexer, MoveConstructionPreservesPositionAndEmptiesSource) {
  luca::lexer original{"first second"};
  EXPECT_EQ(original.next(), (luca::token{luca::token_kind::identifier, 0, 5}));
  auto moved = std::move(original);
  EXPECT_EQ(moved.next(), (luca::token{luca::token_kind::identifier, 6, 12}));
  EXPECT_EQ(original.next(), (luca::token{luca::token_kind::end, 0, 0}));
}

TEST(Lexer, MoveAssignmentPreservesPositionAndEmptiesSource) {
  luca::lexer original{std::string(64, 'a') + " second"};
  EXPECT_EQ(original.next(), (luca::token{luca::token_kind::identifier, 0, 64}));
  luca::lexer assigned{"discarded input"};
  EXPECT_EQ(assigned.next(), (luca::token{luca::token_kind::identifier, 0, 9}));
  assigned = std::move(original);
  EXPECT_EQ(assigned.next(), (luca::token{luca::token_kind::identifier, 65, 71}));
  EXPECT_EQ(original.next(), (luca::token{luca::token_kind::end, 0, 0}));
}

TEST(Lexer, SelfMoveAssignmentPreservesPosition) {
  luca::lexer original{"first second"};
  EXPECT_EQ(original.next(), (luca::token{luca::token_kind::identifier, 0, 5}));
  auto& alias = original;
  original = std::move(alias);
  EXPECT_EQ(original.next(), (luca::token{luca::token_kind::identifier, 6, 12}));
}

}  // namespace
