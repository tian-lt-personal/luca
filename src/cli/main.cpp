#include <array>
#include <cctype>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#ifdef _WIN32
#include <io.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/ioctl.h>
#include <unistd.h>
#endif

#include <cxxopts.hpp>

#include "luca/diag.hpp"
#include "luca/dump.hpp"
#include "luca/emit.hpp"
#include "luca/ir.hpp"
#include "luca/parser.hpp"

namespace {

enum class action { parse, compile, dump_ast, dump_ir };

std::optional<std::string> run(action operation, const std::string& source, std::string_view filename) {
  try {
    auto program = luca::parse(source);
    if (operation == action::parse) return std::string{};
    if (operation == action::dump_ast) return luca::dump(program);
    auto module = luca::ir::lower(program);
    if (operation == action::dump_ir) return luca::dump(module);
    return luca::emit_v(module);
  } catch (const luca::diagnostic_error& error) {
    std::cerr << luca::render(error.diag, source, filename);
    return std::nullopt;
  }
}

std::string read_source(const std::string& path) {
  std::ifstream file;
  std::istream* input = &std::cin;
  if (path != "-") {
    file.open(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot open input '" + path + "'");
    input = &file;
  }
  std::string source;
  std::array<char, 8192> buffer;
  while (input->read(buffer.data(), buffer.size())) source.append(buffer.data(), buffer.size());
  source.append(buffer.data(), static_cast<std::size_t>(input->gcount()));
  if (!input->eof() || input->bad()) throw std::runtime_error("cannot read input '" + path + "'");
  return source;
}

void write_output(const std::string& path, const std::string& content) {
  if (path == "-") {
    std::cout << content << std::flush;
    if (!std::cout) throw std::runtime_error{"cannot write standard output"};
    return;
  }
  std::ofstream output(path, std::ios::binary);
  if (!output) throw std::runtime_error("cannot open output '" + path + "'");
  output << content;
  output.close();
  if (!output) throw std::runtime_error("cannot write output '" + path + "'");
}

bool is_terminal() {
#ifdef _WIN32
  return _isatty(_fileno(stdin)) != 0;
#else
  return isatty(fileno(stdin)) != 0;
#endif
}

std::size_t terminal_width() {
#ifdef _WIN32
  CONSOLE_SCREEN_BUFFER_INFO info{};
  if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) {
    const int width = info.srWindow.Right - info.srWindow.Left + 1;
    if (width > 0) return static_cast<std::size_t>(width);
  }
#else
  winsize size{};
  if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col > 0) return size.ws_col;
#endif
  return 80;
}

std::string_view trim(std::string_view text) {
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.remove_prefix(1);
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
  return text;
}

void repl_help() {
  std::cout << "Enter LUCA declarations ending in '.'.\n"
               ":rocq   Show the generated Rocq module\n"
               ":ast    Dump the syntax tree\n"
               ":ir     Dump the resolved IR\n"
               ":source Show accepted declarations\n"
               ":abort  Discard the incomplete declaration\n"
               ":reset  Discard all declarations\n"
               ":help   Show this help\n"
               ":quit   Exit\n";
}

int repl() {
  const bool interactive = is_terminal();
  if (interactive) {
    std::cout << "LUCA REPL: declarations are translated to Rocq, not evaluated.\n";
    repl_help();
  }
  std::string accepted;
  std::string pending;
  bool has_pending = false;
  bool failed = false;
  std::string line;
  for (;;) {
    if (interactive) std::cout << (has_pending ? "... " : ">>> ") << std::flush;
    if (!std::getline(std::cin, line)) break;
    const auto command = trim(line);
    if (command.starts_with(':') &&
        (!has_pending || command == ":quit" || command == ":help" || command == ":abort" || command == ":reset" ||
         command == ":source" || command == ":rocq" || command == ":ast" || command == ":ir")) {
      if (command == ":quit") break;
      if (command == ":help") {
        repl_help();
      } else if (command == ":abort") {
        pending.clear();
        has_pending = false;
      } else if (command == ":reset") {
        accepted.clear();
        pending.clear();
        has_pending = false;
      } else if (has_pending) {
        std::cerr << "luca: finish the declaration or use :abort first\n";
        failed = true;
      } else if (command == ":source") {
        std::cout << accepted;
      } else if (command == ":rocq" || command == ":ast" || command == ":ir") {
        std::cout << std::string(terminal_width(), '-') << '\n';
        auto operation = command == ":rocq" ? action::compile : command == ":ast" ? action::dump_ast : action::dump_ir;
        if (auto result = run(operation, accepted, "<repl>")) std::cout << *result;
      } else {
        std::cerr << "luca: unknown REPL command '" << command << "'\n";
        failed = true;
      }
      continue;
    }
    for (std::size_t i = 0; i < line.size(); ++i) {
      const char ch = line[i];
      if (ch == '/' && i + 1 < line.size() && line[i + 1] == '/') {
        if (has_pending) {
          pending.append(line, i);
        } else if (!run(action::parse, accepted + line.substr(i) + '\n', "<repl>")) {
          failed = true;
        }
        break;
      }
      pending += ch;
      if (!std::isspace(static_cast<unsigned char>(ch))) has_pending = true;
      if (ch == '.') {
        auto candidate = accepted + pending + '\n';
        if (run(action::compile, candidate, "<repl>")) {
          accepted = std::move(candidate);
          std::cout << "ok\n";
        } else {
          failed = true;
        }
        pending.clear();
        has_pending = false;
      }
    }
    if (has_pending)
      pending += '\n';
    else
      pending.clear();
  }
  if (std::cin.bad()) throw std::runtime_error{"cannot read standard input"};
  if (std::cin.eof() && has_pending) {
    (void)run(action::compile, accepted + pending, "<repl>");
    failed = true;
  }
  std::cout.flush();
  if (!std::cout) throw std::runtime_error{"cannot write standard output"};
  return failed ? 1 : 0;
}

int main_impl(int argc, char** argv) {
  cxxopts::Options options{"luca", "Compile LUCA to Rocq, inspect programs, or enter the REPL."};
  options.positional_help("[command] [arguments]");
  options.add_options()("h,help", "Show help")("o,output", "Write output to a file (default: standard output)",
                                               cxxopts::value<std::string>(), "file")(
      "command", "Command", cxxopts::value<std::string>())("arg1", "First argument", cxxopts::value<std::string>())(
      "arg2", "Second argument", cxxopts::value<std::string>());
  options.parse_positional({"command", "arg1", "arg2"});
  const auto args = options.parse(argc, argv);
  if (args.count("help")) {
    std::cout << options.help() << "\nCommands:\n"
              << "  compile <file|->       Generate Rocq source\n"
              << "  dump <ast|ir> <file|-> Dump the syntax tree or resolved IR\n"
              << "  repl                   Start the declaration REPL (also the default)\n"
              << "\nUse '-' for standard input or output.\n";
    return 0;
  }
  if (!args.unmatched().empty()) throw std::runtime_error{"too many arguments"};
  if (args.count("output") > 1) throw std::runtime_error{"output may only be specified once"};
  const auto command = args.count("command") ? args["command"].as<std::string>() : "repl";
  if (command == "repl") {
    if (args.count("arg1") || args.count("arg2") || args.count("output"))
      throw std::runtime_error{"repl takes no arguments or output option"};
    return repl();
  }

  action operation;
  std::string input_path;
  if (command == "compile") {
    if (!args.count("arg1") || args.count("arg2")) throw std::runtime_error{"usage: luca compile <file|-> [-o file]"};
    operation = action::compile;
    input_path = args["arg1"].as<std::string>();
  } else if (command == "dump") {
    if (!args.count("arg1") || !args.count("arg2"))
      throw std::runtime_error{"usage: luca dump <ast|ir> <file|-> [-o file]"};
    const auto kind = args["arg1"].as<std::string>();
    if (kind == "ast")
      operation = action::dump_ast;
    else if (kind == "ir")
      operation = action::dump_ir;
    else
      throw std::runtime_error{"dump kind must be 'ast' or 'ir'"};
    input_path = args["arg2"].as<std::string>();
  } else {
    throw std::runtime_error("unknown command '" + command + "'");
  }
  const auto output_path = args.count("output") ? args["output"].as<std::string>() : "-";
  if (input_path != "-" && output_path != "-") {
    std::error_code error;
    if (std::filesystem::equivalent(input_path, output_path, error))
      throw std::runtime_error{"input and output refer to the same file"};
  }
  const auto source = read_source(input_path);
  const auto output = run(operation, source, input_path == "-" ? "<stdin>" : input_path);
  if (!output) return 1;
  write_output(output_path, *output);
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    return main_impl(argc, argv);
  } catch (const std::exception& error) {
    std::cerr << "luca: " << error.what() << '\n';
    return 1;
  }
}
