#include <array>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <cxxopts.hpp>

#include "luca/diag.hpp"
#include "luca/dump.hpp"
#include "luca/emit.hpp"
#include "luca/ir.hpp"
#include "luca/parser.hpp"
#include "os.hpp"

namespace {

enum class action { parse, compile, dump_ast, dump_ir };

std::string module_name_for_file(const std::string& path) {
  return luca::rocq_module_name(path_utf8(path_from_utf8(path).stem()));
}

std::optional<std::string> run(action operation, const std::string& source, std::string_view filename,
                               std::string_view module_name) {
  try {
    auto program = luca::parse(source);
    if (operation == action::parse) return std::string{};
    if (operation == action::dump_ast) return luca::dump(program);
    auto module = luca::ir::lower(program);
    if (operation == action::dump_ir) return luca::dump(module);
    return luca::emit_v(module, module_name);
  } catch (const luca::diagnostic_error& error) {
    std::cerr << luca::render(error.diag, source, filename);
    return std::nullopt;
  }
}

std::string read_source(const std::string& path) {
  std::ifstream file;
  std::istream* input = &std::cin;
  if (path != "-") {
    file.open(path_from_utf8(path), std::ios::binary);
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
  std::ofstream output(path_from_utf8(path), std::ios::binary);
  if (!output) throw std::runtime_error("cannot open output '" + path + "'");
  output << content;
  output.close();
  if (!output) throw std::runtime_error("cannot write output '" + path + "'");
}

std::string process_status(const process_result& result) {
  if (result.signal) return "terminated by signal " + std::to_string(*result.signal);
  return "exit status " + std::to_string(result.exit_code);
}

void detect_rocq() {
  auto result = run_rocq({"--print-version"}, stdout_mode::discard);
  if (!result.succeeded()) throw std::runtime_error("cannot initialize Rocq: " + process_status(result));
}

std::filesystem::path module_directory(const std::filesystem::path& root, std::string_view module_name) {
  auto directory = std::filesystem::absolute(root);
  std::filesystem::create_directories(directory);
  auto module = directory / ("module-" + std::string(module_name));
  ensure_private_directory(module);
  return module;
}

void remove_generated_file(const std::filesystem::path& path) {
  std::error_code error;
  auto status = std::filesystem::symlink_status(path, error);
  if (error && error != std::errc::no_such_file_or_directory)
    throw std::filesystem::filesystem_error{"cannot inspect generated file", path, error};
  if (std::filesystem::is_directory(status))
    throw std::runtime_error("generated file is a directory: " + path_utf8(path));
  std::filesystem::remove(path);
}

class compilation_workspace {
 public:
  compilation_workspace(const std::filesystem::path& root, std::string_view module_name)
      : directory_{module_directory(root, module_name)}, module_name_(module_name), lock_{directory_ / ".lock"} {
    for (std::string_view suffix : std::array<std::string_view, 5>{".vo", ".vos", ".vok", ".glob", ".v"})
      remove_generated_file(directory_ / (module_name_ + std::string(suffix)));
    remove_generated_file(directory_ / ("." + module_name_ + ".aux"));
  }

  std::filesystem::path generated() const { return directory_ / (module_name_ + ".v"); }

 private:
  std::filesystem::path directory_;
  std::string module_name_;
  file_lock lock_;
};

class temporary_directory {
 public:
  explicit temporary_directory(std::filesystem::path path) : path_{std::move(path)} {}
  ~temporary_directory() {
    std::error_code error;
    std::filesystem::remove_all(path_, error);
  }
  temporary_directory(const temporary_directory&) = delete;
  temporary_directory& operator=(const temporary_directory&) = delete;

 private:
  std::filesystem::path path_;
};

bool check_rocq(const std::string& source, const compilation_workspace& workspace) {
  auto generated = workspace.generated();
  {
    std::ofstream file{generated, std::ios::binary};
    if (!file) throw std::runtime_error("cannot open generated Rocq source '" + path_utf8(generated) + "'");
    file << source;
    file.close();
    if (!file) throw std::runtime_error("cannot write generated Rocq source '" + path_utf8(generated) + "'");
  }
  detect_rocq();
  std::cout.flush();
  // The file and its enclosed module intentionally share a name.
  auto result = run_rocq({"compile", "-q", "-color", "no", "-noglob", "-w", "-masking-absolute-name", generated},
                         stdout_mode::forward_to_stderr);
  if (!result.succeeded()) {
    std::cerr << "luca: Rocq could not check '" << path_utf8(generated) << "' (" << process_status(result) << ")\n";
    return false;
  }
  return true;
}

std::string_view trim(std::string_view text) {
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.remove_prefix(1);
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
  return text;
}

void repl_help() {
  std::cout << "Enter LUCA declarations ending in '.'.\n"
               ":prove  Check the current program with Rocq\n"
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
  auto session = unique_directory(std::filesystem::temp_directory_path(), "luca-repl-");
  temporary_directory cleanup{session};
  auto directory = session / ".luca-compile";
  std::filesystem::create_directory(directory);
  bool interactive = is_terminal();
  if (interactive) {
    std::cout << "LUCA REPL: use :prove to check declarations with Rocq.\n";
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
    auto command = trim(line);
    if (command.starts_with(':') &&
        (!has_pending || command == ":quit" || command == ":help" || command == ":abort" || command == ":reset" ||
         command == ":source" || command == ":prove" || command == ":rocq" || command == ":ast" || command == ":ir")) {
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
      } else if (command == ":prove") {
        try {
          compilation_workspace workspace{directory, "Repl"};
          if (auto emitted = run(action::compile, accepted, "<repl>", "Repl")) {
            if (check_rocq(*emitted, workspace))
              std::cout << "Rocq check passed\n";
            else
              failed = true;
          } else {
            failed = true;
          }
        } catch (const std::exception& error) {
          std::cerr << "luca: " << error.what() << '\n';
          failed = true;
        }
      } else if (command == ":rocq" || command == ":ast" || command == ":ir") {
        std::cout << std::string(terminal_width(), '-') << '\n';
        auto operation = command == ":rocq" ? action::compile : command == ":ast" ? action::dump_ast : action::dump_ir;
        if (auto result = run(operation, accepted, "<repl>", "Repl")) std::cout << *result;
      } else {
        std::cerr << "luca: unknown REPL command '" << command << "'\n";
        failed = true;
      }
      continue;
    }
    for (std::size_t i = 0; i < line.size(); ++i) {
      char ch = line[i];
      if (ch == '/' && i + 1 < line.size() && line[i + 1] == '/') {
        if (has_pending) {
          pending.append(line, i);
        } else if (!run(action::parse, accepted + line.substr(i) + '\n', "<repl>", "Repl")) {
          failed = true;
        }
        break;
      }
      pending += ch;
      if (!std::isspace(static_cast<unsigned char>(ch))) has_pending = true;
      if (ch == '.') {
        auto candidate = accepted + pending + '\n';
        auto emitted = run(action::compile, candidate, "<repl>", "Repl");
        if (emitted) {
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
    (void)run(action::compile, accepted + pending, "<repl>", "Repl");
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
  auto args = options.parse(argc, argv);
  if (args.count("help")) {
    std::cout << options.help() << "\nCommands:\n"
              << "  compile <file|->       Generate and check Rocq source\n"
              << "  dump <ast|ir> <file|-> Dump the syntax tree or resolved IR\n"
              << "  repl                   Start the declaration REPL\n"
              << "\nWith no command, start the REPL for terminal input or compile standard input.\n"
              << "Use '-' for standard input or output.\n";
    return 0;
  }
  if (!args.unmatched().empty()) throw std::runtime_error{"too many arguments"};
  if (args.count("output") > 1) throw std::runtime_error{"output may only be specified once"};
  bool implicit_compile = !args.count("command") && !is_terminal();
  auto command = args.count("command") ? args["command"].as<std::string>() : implicit_compile ? "compile" : "repl";
  if (command == "repl") {
    if (args.count("arg1") || args.count("arg2") || args.count("output"))
      throw std::runtime_error{"repl takes no arguments or output option"};
    return repl();
  }

  action operation;
  std::string input_path;
  if (command == "compile") {
    if (!implicit_compile && (!args.count("arg1") || args.count("arg2")))
      throw std::runtime_error{"usage: luca compile <file|-> [-o file]"};
    operation = action::compile;
    input_path = implicit_compile ? "-" : args["arg1"].as<std::string>();
  } else if (command == "dump") {
    if (!args.count("arg1") || !args.count("arg2"))
      throw std::runtime_error{"usage: luca dump <ast|ir> <file|-> [-o file]"};
    auto kind = args["arg1"].as<std::string>();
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
  auto output_path = args.count("output") ? args["output"].as<std::string>() : "-";
  if (input_path != "-" && output_path != "-") {
    std::error_code error;
    if (std::filesystem::equivalent(path_from_utf8(input_path), path_from_utf8(output_path), error))
      throw std::runtime_error{"input and output refer to the same file"};
  }
  std::string module_name;
  if (operation == action::compile) module_name = input_path == "-" ? "Stdin" : module_name_for_file(input_path);
  std::optional<compilation_workspace> workspace;
  if (operation == action::compile) {
    auto parent = input_path == "-" ? std::filesystem::current_path()
                                    : std::filesystem::absolute(path_from_utf8(input_path)).parent_path();
    workspace.emplace(parent / ".luca-compile", module_name);
  }
  auto source = read_source(input_path);
  auto output = run(operation, source, input_path == "-" ? "<stdin>" : input_path, module_name);
  if (!output) return 1;
  if (workspace && !check_rocq(*output, *workspace)) return 1;
  write_output(output_path, *output);
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    auto arguments = command_line(argc, argv);
    std::vector<char*> utf8_argv;
    for (auto& argument : arguments) utf8_argv.push_back(argument.data());
    utf8_argv.push_back(nullptr);
    return main_impl(static_cast<int>(arguments.size()), utf8_argv.data());
  } catch (const std::exception& error) {
    std::cerr << "luca: " << error.what() << '\n';
    return 1;
  }
}
