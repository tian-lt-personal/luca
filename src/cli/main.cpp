// std
#include <fstream>
#include <iostream>
#include <string>
// 3rd-party
#include <CLI/CLI.hpp>
// luca
#include <codegen.hpp>
#include <diag.hpp>
#include <dump.hpp>
#include <parser.hpp>
#include <sema.hpp>

int main(int argc, char** argv) {
  CLI::App app{"LUCA to C++ compiler"};
  std::string file;
  bool ast_dump = false;
  bool ir_dump = false;

  auto* ast_dump_flag = app.add_flag("--ast-dump", ast_dump, "Print the parsed AST");
  auto* ir_dump_flag = app.add_flag("--ir-dump", ir_dump, "Print the typed IR");
  ast_dump_flag->excludes(ir_dump_flag);
  app.add_option("file", file, "Source file path (defaults to standard input)")->check(CLI::ExistingFile);
  try {
    app.parse(argc, argv);
  } catch (const CLI::Error& e) {
    return app.exit(e);
  }

  std::string source;
  try {
    if (file.empty()) {
      std::cin.exceptions(std::ios::badbit);
      source.assign(std::istreambuf_iterator<char>{std::cin}, std::istreambuf_iterator<char>{});
    } else {
      std::ifstream ifs;
      ifs.exceptions(std::ios::failbit | std::ios::badbit);
      ifs.open(file);
      source.assign(std::istreambuf_iterator<char>{ifs}, std::istreambuf_iterator<char>{});
    }
  } catch (const std::ios_base::failure&) {
    if (file.empty())
      std::cerr << "error: cannot read standard input\n";
    else
      std::cerr << "error: cannot open file '" << file << "'\n";
    return 1;
  }

  const std::string filename = file.empty() ? "<stdin>" : file;
  try {
    const auto& [term, ctx] = parse(source);
    if (ast_dump)
      std::cout << dump(term);
    else if (ir_dump) {
      auto result = elaborate(term);
      std::cout << dump(result.root, result.types);
    } else
      std::cout << gen_cpp23(term, ctx);
  } catch (const parse_err& e) {
    std::cerr << render(e.diag, source, filename) << '\n';
    return 1;
  } catch (const sema_err& e) {
    std::cerr << render(e.diag, source, filename) << '\n';
    return 1;
  } catch (const std::logic_error& e) {
    std::cerr << "error: " << e.what() << '\n';
    return 1;
  }
}
