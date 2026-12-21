#include <array>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>

#include <gtest/gtest.h>

#include <luca/lexer.hpp>

namespace {

using luca::token;
using luca::token_kind;

void expect_tokens(std::string source, std::initializer_list<std::pair<token_kind, std::string_view>> expected) {
  luca::lexer lexer{std::move(source)};
  std::size_t previous_end = 0;
  for (const auto& [kind, spelling] : expected) {
    const auto actual = lexer.next();
    EXPECT_EQ(actual.kind, kind);
    ASSERT_GE(actual.begin, previous_end);
    ASSERT_LE(actual.begin, actual.end);
    ASSERT_LE(actual.end, lexer.source().size());
    EXPECT_EQ(lexer.source().substr(actual.begin, actual.end - actual.begin), spelling);
    previous_end = actual.end;
  }
  const auto end = lexer.source().size();
  EXPECT_EQ(lexer.next(), (token{token_kind::end, end, end}));
  EXPECT_EQ(lexer.next(), (token{token_kind::end, end, end}));
}

void expect_error(luca::lexer& lexer, std::size_t offset, std::string_view message) {
  try {
    (void)lexer.next();
    FAIL() << "Expected lexer_error at byte " << offset;
  } catch (const luca::lexer_error& error) {
    EXPECT_EQ(error.offset(), offset);
    EXPECT_EQ(error.what(), std::string(message) + " at byte " + std::to_string(offset));
  }
}

TEST(Lexer, Next_WithKeywordsAndIdentifiers_ShouldUseLongestMatchSucc) {
  constexpr std::array keywords{
      std::pair{"inductive", token_kind::kw_inductive},
      std::pair{"function", token_kind::kw_function},
      std::pair{"theorem", token_kind::kw_theorem},
      std::pair{"test", token_kind::kw_test},
      std::pair{"decreases", token_kind::kw_decreases},
      std::pair{"let", token_kind::kw_let},
      std::pair{"in", token_kind::kw_in},
      std::pair{"match", token_kind::kw_match},
      std::pair{"as", token_kind::kw_as},
      std::pair{"return", token_kind::kw_return},
      std::pair{"Type", token_kind::kw_type},
      std::pair{"Prop", token_kind::kw_prop},
  };
  for (const auto& [word, kind] : keywords) {
    SCOPED_TRACE(word);
    expect_tokens(word, {{kind, word}});
    const auto longer = std::string(word) + "_1";
    expect_tokens(longer, {{token_kind::identifier, longer}});
  }
  expect_tokens("_ _0 type TYPE prop function2 fn _function", {{token_kind::identifier, "_"},
                                                               {token_kind::identifier, "_0"},
                                                               {token_kind::identifier, "type"},
                                                               {token_kind::identifier, "TYPE"},
                                                               {token_kind::identifier, "prop"},
                                                               {token_kind::identifier, "function2"},
                                                               {token_kind::identifier, "fn"},
                                                               {token_kind::identifier, "_function"}});
}

TEST(Lexer, Next_WithPunctuationAndOperators_ShouldUseLongestMatchSucc) {
  expect_tokens("(){}:,;.=->=>+-*/%", {{token_kind::left_paren, "("},
                                       {token_kind::right_paren, ")"},
                                       {token_kind::left_brace, "{"},
                                       {token_kind::right_brace, "}"},
                                       {token_kind::colon, ":"},
                                       {token_kind::comma, ","},
                                       {token_kind::semicolon, ";"},
                                       {token_kind::dot, "."},
                                       {token_kind::equals, "="},
                                       {token_kind::arrow, "->"},
                                       {token_kind::fat_arrow, "=>"},
                                       {token_kind::plus, "+"},
                                       {token_kind::minus, "-"},
                                       {token_kind::star, "*"},
                                       {token_kind::slash, "/"},
                                       {token_kind::percent, "%"}});
  expect_tokens("--->==>", {{token_kind::minus, "-"},
                            {token_kind::minus, "-"},
                            {token_kind::arrow, "->"},
                            {token_kind::equals, "="},
                            {token_kind::fat_arrow, "=>"}});

  for (const auto& [spelling, kind] : std::array{std::pair{"-", token_kind::minus}, std::pair{"=", token_kind::equals},
                                                 std::pair{"/", token_kind::slash}, std::pair{"->", token_kind::arrow},
                                                 std::pair{"=>", token_kind::fat_arrow}}) {
    expect_tokens(spelling, {{kind, spelling}});
  }
}

TEST(Lexer, Next_WithDotsAdjacentToNamesAndIntegers_ShouldTokenizeSucc) {
  expect_tokens("123.name..2", {{token_kind::integer_literal, "123"},
                                {token_kind::dot, "."},
                                {token_kind::identifier, "name"},
                                {token_kind::dot, "."},
                                {token_kind::dot, "."},
                                {token_kind::integer_literal, "2"}});
}

TEST(Lexer, Next_WithDecimalLiterals_ShouldPreserveSpellingSucc) {
  const std::string large(1000, '9');
  expect_tokens("0 007 123abc " + large, {{token_kind::integer_literal, "0"},
                                          {token_kind::integer_literal, "007"},
                                          {token_kind::integer_literal, "123"},
                                          {token_kind::identifier, "abc"},
                                          {token_kind::integer_literal, large}});
}

TEST(Lexer, Next_WithWhitespaceAndComments_ShouldSkipTriviaSucc) {
  luca::lexer lexer{" \t\r\nalpha// ignored\rstill ignored\ngamma / delta"};
  EXPECT_EQ(lexer.next(), (token{token_kind::identifier, 4, 9}));
  EXPECT_EQ(lexer.next(), (token{token_kind::identifier, 34, 39}));
  EXPECT_EQ(lexer.next(), (token{token_kind::slash, 40, 41}));
  EXPECT_EQ(lexer.next(), (token{token_kind::identifier, 42, 47}));
  EXPECT_EQ(lexer.next(), (token{token_kind::end, 47, 47}));

  expect_tokens("// line comment at EOF", {});
  expect_tokens("a/// ignored\nb", {{token_kind::identifier, "a"}, {token_kind::identifier, "b"}});
}

TEST(Lexer, Next_WithAdjacentSlashAndStar_ShouldReturnOperatorsSucc) {
  expect_tokens("/*", {{token_kind::slash, "/"}, {token_kind::star, "*"}});
  expect_tokens("a/*b*/c", {{token_kind::identifier, "a"},
                            {token_kind::slash, "/"},
                            {token_kind::star, "*"},
                            {token_kind::identifier, "b"},
                            {token_kind::star, "*"},
                            {token_kind::slash, "/"},
                            {token_kind::identifier, "c"}});
  expect_tokens(
      "/*/tail",
      {{token_kind::slash, "/"}, {token_kind::star, "*"}, {token_kind::slash, "/"}, {token_kind::identifier, "tail"}});
}

TEST(Lexer, Next_WithUtf8InComments_ShouldAcceptScalarsSucc) {
  const std::string unicode =
      "\xc2\x80"
      "\xdf\xbf"
      "\xe0\xa0\x80"
      "\xed\x9f\xbf"
      "\xee\x80\x80"
      "\xef\xbb\xbf"
      "\xef\xbf\xbf"
      "\xf0\x90\x80\x80"
      "\xf4\x8f\xbf\xbf";
  const auto source = "//" + unicode + '\0' + "\n//" + unicode + '\0' + "\nname";
  luca::lexer lexer{source};
  const auto begin = source.size() - 4;
  EXPECT_EQ(lexer.next(), (token{token_kind::identifier, begin, source.size()}));
  EXPECT_EQ(lexer.next(), (token{token_kind::end, source.size(), source.size()}));
}

TEST(Lexer, Next_WithInvalidUtf8_ShouldRejectInputFail) {
  const std::array invalid{
      std::string("\x80", 1),
      std::string("\xc0\x80", 2),
      std::string("\xc1\xbf", 2),
      std::string("\xc2", 1),
      std::string("\xe0\x9f\xbf", 3),
      std::string("\xed\xa0\x80", 3),
      std::string("\xe2\x28\xa1", 3),
      std::string("\xe2\x82", 2),
      std::string("\xf0\x8f\xbf\xbf", 4),
      std::string("\xf4\x90\x80\x80", 4),
      std::string("\xf5\x80\x80\x80", 4),
      std::string("\xf0\x90\x80", 3),
      std::string("\xff", 1),
  };
  for (const auto& bytes : invalid) {
    SCOPED_TRACE(testing::PrintToString(bytes));
    for (const auto& [prefix, suffix] : std::array{std::pair{" ", ""}, std::pair{"// ", "\n"}, std::pair{"// ", ""}}) {
      luca::lexer lexer{std::string(prefix) + bytes + suffix};
      expect_error(lexer, std::string_view(prefix).size(), "invalid UTF-8");
      expect_error(lexer, std::string_view(prefix).size(), "invalid UTF-8");
    }
  }
}

TEST(Lexer, Next_WithUnexpectedCharacters_ShouldRejectInputFail) {
  luca::lexer unicode{"a \xe4\xb8\xad"};
  EXPECT_EQ(unicode.next(), (token{token_kind::identifier, 0, 1}));
  expect_error(unicode, 2, "non-ASCII character outside a comment");

  luca::lexer bom{"\xef\xbb\xbf test"};
  expect_error(bom, 0, "non-ASCII character outside a comment");

  luca::lexer slash_star{"/*\xe4\xb8\xad"};
  EXPECT_EQ(slash_star.next(), (token{token_kind::slash, 0, 1}));
  EXPECT_EQ(slash_star.next(), (token{token_kind::star, 1, 2}));
  expect_error(slash_star, 2, "non-ASCII character outside a comment");

  for (const auto character : std::array{'!', '\0', '\v', '\f', '\x7f'}) {
    SCOPED_TRACE(static_cast<int>(character));
    luca::lexer lexer{std::string("a ") + character + "b"};
    EXPECT_EQ(lexer.next(), (token{token_kind::identifier, 0, 1}));
    expect_error(lexer, 2, "unexpected character");
    expect_error(lexer, 2, "unexpected character");
  }
}

TEST(Lexer, Next_WithFunctionDefinition_ShouldTokenizeSucc) {
  expect_tokens("function add(x: Int, y: Int) -> Int = x + y.", {{token_kind::kw_function, "function"},
                                                                 {token_kind::identifier, "add"},
                                                                 {token_kind::left_paren, "("},
                                                                 {token_kind::identifier, "x"},
                                                                 {token_kind::colon, ":"},
                                                                 {token_kind::identifier, "Int"},
                                                                 {token_kind::comma, ","},
                                                                 {token_kind::identifier, "y"},
                                                                 {token_kind::colon, ":"},
                                                                 {token_kind::identifier, "Int"},
                                                                 {token_kind::right_paren, ")"},
                                                                 {token_kind::arrow, "->"},
                                                                 {token_kind::identifier, "Int"},
                                                                 {token_kind::equals, "="},
                                                                 {token_kind::identifier, "x"},
                                                                 {token_kind::plus, "+"},
                                                                 {token_kind::identifier, "y"},
                                                                 {token_kind::dot, "."}});
}

TEST(Lexer, Next_WithEmptyInput_ShouldReturnEndSucc) { expect_tokens("", {}); }

TEST(Lexer, Copy_WithPartiallyReadSource_ShouldPreservePositionSucc) {
  luca::lexer original{std::string{"first second"}};
  EXPECT_EQ(original.next(), (token{token_kind::identifier, 0, 5}));
  auto copy = original;
  luca::lexer assigned{"discarded"};
  assigned = original;
  EXPECT_EQ(copy.source(), "first second");
  EXPECT_EQ(copy.next(), (token{token_kind::identifier, 6, 12}));
  EXPECT_EQ(assigned.next(), (token{token_kind::identifier, 6, 12}));
  EXPECT_EQ(original.next(), (token{token_kind::identifier, 6, 12}));
}

TEST(Lexer, MoveConstruction_WithPartiallyReadSource_ShouldPreservePositionSucc) {
  luca::lexer original{"first second"};
  EXPECT_EQ(original.next(), (token{token_kind::identifier, 0, 5}));
  auto moved = std::move(original);
  EXPECT_EQ(moved.next(), (token{token_kind::identifier, 6, 12}));
  EXPECT_TRUE(original.source().empty());
  EXPECT_EQ(original.next(), (token{token_kind::end, 0, 0}));
}

TEST(Lexer, MoveAssignment_WithPartiallyReadSource_ShouldPreservePositionSucc) {
  luca::lexer original{std::string(64, 'a') + " second"};
  EXPECT_EQ(original.next(), (token{token_kind::identifier, 0, 64}));
  luca::lexer assigned{"discarded input"};
  EXPECT_EQ(assigned.next(), (token{token_kind::identifier, 0, 9}));
  assigned = std::move(original);
  EXPECT_EQ(assigned.next(), (token{token_kind::identifier, 65, 71}));
  EXPECT_TRUE(original.source().empty());
  EXPECT_EQ(original.next(), (token{token_kind::end, 0, 0}));
}

TEST(Lexer, MoveAssignment_WithSelfMove_ShouldPreservePositionSucc) {
  luca::lexer original{"first second"};
  EXPECT_EQ(original.next(), (token{token_kind::identifier, 0, 5}));
  auto& alias = original;
  original = std::move(alias);
  EXPECT_EQ(original.next(), (token{token_kind::identifier, 6, 12}));
}

TEST(Lexer, TakeSource_WithPartiallyReadSource_ShouldReturnSourceAndResetPositionSucc) {
  for (const auto& source : std::array{std::string("first second"), std::string(64, 'a') + " second"}) {
    luca::lexer input{source};
    EXPECT_EQ(input.next().kind, token_kind::identifier);
    EXPECT_EQ(luca::take_source(std::move(input)), source);
    EXPECT_TRUE(input.source().empty());
    EXPECT_EQ(input.next(), (token{.kind = token_kind::end, .begin = 0, .end = 0}));
  }
}

}  // namespace
