#include "luca/lexer.hpp"

namespace luca {

token lexer::next() noexcept {
  const char* const source = source_.data();
  const char* cursor = source + offset_;
  const char* const limit = source + source_.size();

  for (;;) {
    const char* const start = cursor;
    /*!re2c
      re2c:define:YYCTYPE = "unsigned char";
      re2c:define:YYCURSOR = cursor;
      re2c:define:YYLIMIT = limit;
      re2c:yyfill:enable = 0;
      re2c:eof = 0;

      whitespace = [ \t\r\n]+;
      identifier = [a-zA-Z_] [a-zA-Z0-9_]*;

      whitespace { offset_ = static_cast<std::size_t>(cursor - source); continue; }
      identifier { offset_ = static_cast<std::size_t>(cursor - source);
                   return {token_kind::identifier, static_cast<std::size_t>(start - source), offset_}; }
      *          { offset_ = static_cast<std::size_t>(cursor - source);
                   return {token_kind::invalid, static_cast<std::size_t>(start - source), offset_}; }
      $          { return {token_kind::end, offset_, offset_}; }
    */
  }
}

}  // namespace luca
