#include <algorithm>
#include <format>
#include <stdexcept>
#include <string>

#include "luca/diag.hpp"

namespace luca {

diagnostic_error::diagnostic_error(source_range loc, std::string_view message)
    : std::runtime_error(std::format("{} at byte {}", message, loc.begin)), diag{loc, std::string(message)} {}

diagnostic_error::diagnostic_error(std::size_t offset, std::string_view message)
    : diagnostic_error(source_range{offset, offset}, message) {}

std::string render(const diagnostic& diag, std::string_view source, std::string_view filename) {
  if (diag.loc.begin > diag.loc.end || diag.loc.end > source.size())
    throw std::out_of_range("diagnostic range is outside the source");

  std::size_t line = 1;
  std::size_t line_start = 0;
  for (std::size_t i = 0; i < diag.loc.begin; ++i) {
    if (source[i] == '\n') {
      ++line;
      line_start = i + 1;
    }
  }
  const auto column = diag.loc.begin - line_start + 1;
  auto line_end = source.find('\n', line_start);
  if (line_end == std::string_view::npos) line_end = source.size();
  // Do not put the CR from a CRLF line ending in the displayed source line.
  if (line_end < source.size() && line_end > line_start && source[line_end - 1] == '\r') --line_end;

  const auto caret = std::min(diag.loc.begin, line_end);
  const auto marked_end = std::min(diag.loc.end, line_end);
  const auto marked_length = marked_end > caret ? marked_end - caret : 1;

  auto out = std::format("{}{}{}:{}: error: {}\n  ", filename, filename.empty() ? "" : ":", line, column, diag.message);
  for (std::size_t i = line_start; i < line_end; ++i) {
    const auto byte = static_cast<unsigned char>(source[i]);
    if (byte == '\r')
      out += ' ';
    else if ((byte < 0x20 && byte != '\t') || byte == 0x7f)
      out += '?';
    else
      out += source[i];
  }
  out += "\n  ";
  for (std::size_t i = line_start; i < caret; ++i) out += source[i] == '\t' ? '\t' : ' ';
  out += '^';
  out.append(marked_length - 1, '~');
  out += '\n';
  return out;
}

}  // namespace luca
