#include <gtest/gtest.h>

#include <array>
#include <lexer.hpp>
#include <string>

namespace tests {

TEST(LexerTokens, CoreTokensLexed) {
  std::string source = "let answer = \\x : int . if true then x + 2 else 0";
  lexer lex{source};
  const std::array expected{
      token{tk::kw_let{}},  token{tk::id{"answer"}}, token{tk::op_eq{}},   token{tk::backslash{}},
      token{tk::id{"x"}},   token{tk::op_colon{}},   token{tk::kw_int{}},  token{tk::op_dot{}},
      token{tk::kw_if{}},   token{tk::kw_true{}},    token{tk::kw_then{}}, token{tk::id{"x"}},
      token{tk::op_plus{}}, token{tk::li_int{"2"}},  token{tk::kw_else{}}, token{tk::li_int{"0"}}};
  for (const auto& expected_token : expected) {
    auto actual = lex.next();
    ASSERT_TRUE(actual.has_value());
    EXPECT_EQ(actual->t, expected_token);
  }
  EXPECT_FALSE(lex.next().has_value());
}

TEST(LexerTokens, RemovedWordsLexedAsIdentifiers) {
  std::string source = "type match import export of with record lambda";
  lexer lex{source};
  for (const auto name : {"type", "match", "import", "export", "of", "with", "record", "lambda"}) {
    auto actual = lex.next();
    ASSERT_TRUE(actual.has_value());
    EXPECT_EQ(actual->t, token{tk::id{name}});
  }
}

TEST(LexerTokens, OperatorsLexed) {
  std::string source = "+ - * / = != > < ->";
  lexer lex{source};
  const std::array expected{token{tk::op_plus{}}, token{tk::op_minus{}}, token{tk::op_mul{}},
                            token{tk::op_div{}},  token{tk::op_eq{}},    token{tk::op_ne{}},
                            token{tk::op_gt{}},   token{tk::op_lt{}},    token{tk::op_arrow{}}};
  for (const auto& expected_token : expected) {
    auto actual = lex.next();
    ASSERT_TRUE(actual.has_value());
    EXPECT_EQ(actual->t, expected_token);
  }
}

TEST(LexerTokens, MinusSeparatesIdentifiersAndNumbers) {
  std::string source = "x-y x-1 1-x 1-2 foo->bar _name2";
  lexer lex{source};
  const std::array expected{
      token{tk::id{"x"}},    token{tk::op_minus{}},  token{tk::id{"y"}},     token{tk::id{"x"}},
      token{tk::op_minus{}}, token{tk::li_int{"1"}}, token{tk::li_int{"1"}}, token{tk::op_minus{}},
      token{tk::id{"x"}},    token{tk::li_int{"1"}}, token{tk::op_minus{}},  token{tk::li_int{"2"}},
      token{tk::id{"foo"}},  token{tk::op_arrow{}},  token{tk::id{"bar"}},   token{tk::id{"_name2"}}};
  for (const auto& expected_token : expected) {
    auto actual = lex.next();
    ASSERT_TRUE(actual.has_value());
    EXPECT_EQ(actual->t, expected_token);
  }
  EXPECT_FALSE(lex.next().has_value());
}

TEST(LexerTrivia, CommentsAndWhitespaceSkipped) {
  std::string source = "// comment\n  42 // trailing comment\n true";
  lexer lex{source};
  auto number = lex.next();
  ASSERT_TRUE(number.has_value());
  EXPECT_EQ(number->t, token{tk::li_int{"42"}});
  auto boolean = lex.next();
  ASSERT_TRUE(boolean.has_value());
  EXPECT_EQ(boolean->t, token{tk::kw_true{}});
  EXPECT_FALSE(lex.next().has_value());
}

TEST(LexerSpans, TokenSpansTracked) {
  std::string source = "  name\n3+";
  lexer lex{source};
  EXPECT_EQ(lex.next()->loc, (src_range{2, 6}));
  EXPECT_EQ(lex.next()->loc, (src_range{7, 8}));
  EXPECT_EQ(lex.next()->loc, (src_range{8, 9}));
  auto eof = lex.next();
  ASSERT_FALSE(eof.has_value());
  EXPECT_EQ(std::visit([](const auto& error) { return error.loc; }, eof.error()), (src_range{9, 9}));
}

TEST(LexerErrors, StringsRejected) {
  std::string source = "\"text\"";
  lexer lex{source};
  auto actual = lex.next();
  ASSERT_FALSE(actual.has_value());
  EXPECT_TRUE(std::holds_alternative<lex_err_char>(actual.error()));
}

TEST(LexerErrors, GluedNumbersRejected) {
  std::string source = "1_000";
  lexer lex{source};
  auto actual = lex.next();
  ASSERT_FALSE(actual.has_value());
  EXPECT_TRUE(std::holds_alternative<lex_err_glued>(actual.error()));
  EXPECT_EQ(std::visit([](const auto& error) { return error.loc; }, actual.error()), (src_range{0, 5}));
}

}  // namespace tests
