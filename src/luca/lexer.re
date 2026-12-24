#include "luca/lexer.hpp"

namespace luca {

std::string take_source(lexer&& input) noexcept {
  auto source = std::move(input.source_);
  input.source_.clear();
  input.offset_ = 0;
  return source;
}

token lexer::next() {
  const char* const source = source_.data();
  const char* cursor = source + offset_;
  const char* marker;
  const char* const limit = source + source_.size();

  for (;;) {
    const char* const start = cursor;
    const auto emit = [&](token_kind kind) {
      offset_ = static_cast<std::size_t>(cursor - source);
      return token{kind, static_cast<std::size_t>(start - source), offset_};
    };
    const auto span = [&](const char* first, const char* last) {
      return source_range{static_cast<std::size_t>(first - source), static_cast<std::size_t>(last - source)};
    };
    /*!re2c
      re2c:define:YYCTYPE = "unsigned char";
      re2c:define:YYCURSOR = cursor;
      re2c:define:YYMARKER = marker;
      re2c:define:YYLIMIT = limit;
      re2c:yyfill:enable = 0;
      re2c:eof = 0;

      whitespace = [ \t\r\n]+;
      identifier = [a-zA-Z_] [a-zA-Z0-9_]*;
      integer = [0-9]+;
      continuation = [\x80-\xbf];
      utf8 = [\xc2-\xdf] continuation
           | "\xe0" [\xa0-\xbf] continuation
           | [\xe1-\xec\xee-\xef] continuation{2}
           | "\xed" [\x80-\x9f] continuation
           | "\xf0" [\x90-\xbf] continuation{2}
           | [\xf1-\xf3] continuation{3}
           | "\xf4" [\x80-\x8f] continuation{2};
      ascii = [\x00-\x7f];
      line_comment = "//" ((ascii \ "\n") | utf8)*;

      whitespace { continue; }
      line_comment { continue; }
      line_comment [\x80-\xff] {
        throw lexer_error{span(cursor - 1, cursor), "invalid UTF-8"};
      }
      "inductive" { return emit(token_kind::kw_inductive); }
      "function"  { return emit(token_kind::kw_function); }
      "theorem"   { return emit(token_kind::kw_theorem); }
      "test"      { return emit(token_kind::kw_test); }
      "decreases" { return emit(token_kind::kw_decreases); }
      "let"       { return emit(token_kind::kw_let); }
      "in"        { return emit(token_kind::kw_in); }
      "match"     { return emit(token_kind::kw_match); }
      "as"        { return emit(token_kind::kw_as); }
      "return"    { return emit(token_kind::kw_return); }
      "Type"      { return emit(token_kind::kw_type); }
      "Prop"      { return emit(token_kind::kw_prop); }
      identifier  { return emit(token_kind::identifier); }
      integer     { return emit(token_kind::integer_literal); }
      "("  { return emit(token_kind::left_paren); }
      ")"  { return emit(token_kind::right_paren); }
      "{"  { return emit(token_kind::left_brace); }
      "}"  { return emit(token_kind::right_brace); }
      ":"  { return emit(token_kind::colon); }
      ","  { return emit(token_kind::comma); }
      ";"  { return emit(token_kind::semicolon); }
      "."  { return emit(token_kind::dot); }
      "="  { return emit(token_kind::equals); }
      "->" { return emit(token_kind::arrow); }
      "=>" { return emit(token_kind::fat_arrow); }
      "+"  { return emit(token_kind::plus); }
      "-"  { return emit(token_kind::minus); }
      "*"  { return emit(token_kind::star); }
      "/"  { return emit(token_kind::slash); }
      "%"  { return emit(token_kind::percent); }
      utf8 { throw lexer_error{span(start, cursor), "non-ASCII character outside a comment"}; }
      [\x80-\xff] { throw lexer_error{span(start, cursor), "invalid UTF-8"}; }
      * { throw lexer_error{span(start, cursor), "unexpected character"}; }
      $ {
        offset_ = static_cast<std::size_t>(cursor - source);
        return {token_kind::end, offset_, offset_};
      }
    */
  }
}

}  // namespace luca
