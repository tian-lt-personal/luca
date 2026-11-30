// gtest
#include <gtest/gtest.h>
// luca
#include <diag.hpp>

namespace tests {

TEST(DiagnosticsLocation, FirstLineEofRendered) {
  diagnostic d{{3, 3}, "B006", "unexpected end of input", "complete the expression"};
  EXPECT_EQ(render(d, "1 +", "t.luca"),
            "t.luca:1:4: error: unexpected end of input\n"
            "  1 +\n"
            "     ^\n"
            "hint: complete the expression\n");
}

TEST(DiagnosticsLocation, SecondLineCaretRendered) {
  diagnostic d{{4, 8}, "B001", "unexpected token 'true'", "expected an expression"};
  EXPECT_EQ(render(d, "1 +\ntrue", "t.luca"),
            "t.luca:2:1: error: unexpected token 'true'\n"
            "  true\n"
            "  ^~~~\n"
            "hint: expected an expression\n");
}

TEST(DiagnosticsFormat, MissingFilenameRendered) {
  diagnostic d{{0, 1}, "A001", "unexpected character", ""};
  EXPECT_EQ(render(d, "@"),
            "1:1: error: unexpected character\n"
            "  @\n"
            "  ^\n");
}

TEST(DiagnosticsFormat, MissingHintRendered) {
  diagnostic d{{0, 2}, "B005", "expected ')', found 'if'", ""};
  EXPECT_EQ(render(d, "if"),
            "1:1: error: expected ')', found 'if'\n"
            "  if\n"
            "  ^~\n");
}

TEST(DiagnosticsLocation, TrailingNewlineRendered) {
  diagnostic d{{4, 4}, "B006", "unexpected end of input", "complete the expression"};
  EXPECT_EQ(render(d, "1 +\n", "t.luca"),
            "t.luca:2:1: error: unexpected end of input\n"
            "  \n"
            "  ^\n"
            "hint: complete the expression\n");
}

}  // namespace tests
