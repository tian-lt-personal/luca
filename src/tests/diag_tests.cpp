#include <limits>
#include <string>
#include <string_view>

#include <gtest/gtest.h>

#include <luca/diag.hpp>
#include <luca/parser.hpp>

namespace {

TEST(Diag, Render_WithParserError_ShouldHighlightUnexpectedTokenSucc) {
  constexpr std::string_view source = "test t = value\n  unexpected.\n";
  try {
    (void)luca::parse(std::string(source));
    FAIL() << "expected a parser error";
  } catch (const luca::parse_error& error) {
    auto begin = source.find("unexpected");
    EXPECT_EQ(error.diag.loc, (luca::source_range{begin, begin + 10}));
    EXPECT_EQ(error.diag.message, "expected '.', found 'unexpected'");
    EXPECT_EQ(luca::render(error.diag, source, "example.luca"),
              "example.luca:2:3: error: expected '.', found 'unexpected'\n"
              "    unexpected.\n"
              "    ^~~~~~~~~~\n");
  }
}

TEST(Diag, Render_WithEndOfInputAfterNewline_ShouldMarkEmptyLineSucc) {
  constexpr std::string_view source = "test t = value\n";
  try {
    (void)luca::parse(std::string(source));
    FAIL() << "expected a parser error";
  } catch (const luca::parse_error& error) {
    EXPECT_EQ(error.diag.loc, (luca::source_range{source.size(), source.size()}));
    EXPECT_EQ(luca::render(error.diag, source, {}),
              "2:1: error: expected '.', found end of input\n"
              "  \n"
              "  ^\n");
  }
}

TEST(Diag, Render_WithLexerError_ShouldAcceptCommonExceptionSucc) {
  constexpr std::string_view source = "test t = @.";
  try {
    (void)luca::parse(std::string(source));
    FAIL() << "expected a lexer error";
  } catch (const luca::diagnostic_error& error) {
    EXPECT_NE(dynamic_cast<const luca::lexer_error*>(&error), nullptr);
    EXPECT_EQ(error.diag.loc, (luca::source_range{9, 10}));
    EXPECT_EQ(error.offset(), 9);
    EXPECT_STREQ(error.what(), "unexpected character at byte 9");
    EXPECT_EQ(luca::render(error.diag, source, {}),
              "1:10: error: unexpected character\n"
              "  test t = @.\n"
              "           ^\n");
  }
}

TEST(Diag, Parse_WithNonAsciiCharacter_ShouldReportEntireCharacterFail) {
  constexpr std::string_view source = "test t = \xe4\xb8\xad.";
  try {
    (void)luca::parse(std::string(source));
    FAIL() << "expected a lexer error";
  } catch (const luca::lexer_error& error) {
    EXPECT_EQ(error.diag.loc, (luca::source_range{9, 12}));
    EXPECT_EQ(error.diag.message, "non-ASCII character outside a comment");
  }
}

TEST(Diag, Parse_WithInvalidUtf8InComment_ShouldReportOffendingByteFail) {
  std::string source = "// \xff";
  try {
    (void)luca::parse(source);
    FAIL() << "expected a lexer error";
  } catch (const luca::lexer_error& error) {
    EXPECT_EQ(error.diag.loc, (luca::source_range{3, 4}));
    EXPECT_EQ(error.diag.message, "invalid UTF-8");
  }
}

TEST(Diag, Render_WithTabsAndCrLf_ShouldPreserveCaretAlignmentSucc) {
  luca::diagnostic diag{{9, 15}, "bad token"};
  EXPECT_EQ(luca::render(diag, "\tfirst\r\n\tsecond\r\n", "input"),
            "input:2:2: error: bad token\n"
            "  \tsecond\n"
            "  \t^~~~~~\n");
}

TEST(Diag, Render_WithControlBytesAndLoneCr_ShouldKeepSourceAlignmentSucc) {
  std::string source = std::string("test t = ") + '\0' + ".";
  try {
    (void)luca::parse(source);
    FAIL() << "expected a lexer error";
  } catch (const luca::lexer_error& error) {
    EXPECT_EQ(luca::render(error.diag, source, {}),
              "1:10: error: unexpected character\n"
              "  test t = ?.\n"
              "           ^\n");
  }

  EXPECT_EQ(luca::render({{11, 11}, "end"}, "test t = x\r", {}),
            "1:12: error: end\n"
            "  test t = x \n"
            "             ^\n");
}

TEST(Diag, Render_WithMultilineAndEmptyRanges_ShouldMarkFirstLineSucc) {
  EXPECT_EQ(luca::render({{1, 5}, "range"}, "ab\ncd", {}),
            "1:2: error: range\n"
            "  ab\n"
            "   ^\n");
  EXPECT_EQ(luca::render({{0, 0}, "empty"}, "", {}),
            "1:1: error: empty\n"
            "  \n"
            "  ^\n");
  EXPECT_EQ(luca::render({{2, 2}, "end of line"}, "ab\n", {}),
            "1:3: error: end of line\n"
            "  ab\n"
            "    ^\n");
}

TEST(Diag, Render_WithInvalidRanges_ShouldThrowFail) {
  EXPECT_THROW((void)luca::render({{2, 1}, "bad"}, "abc", {}), std::out_of_range);
  EXPECT_THROW((void)luca::render({{0, 4}, "bad"}, "abc", {}), std::out_of_range);
  EXPECT_THROW((void)luca::render(
                   {{std::numeric_limits<std::size_t>::max(), std::numeric_limits<std::size_t>::max()}, "bad"}, "", {}),
               std::out_of_range);
}

}  // namespace
