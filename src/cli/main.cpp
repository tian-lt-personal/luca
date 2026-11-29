// std
#include <fstream>
#include <iostream>
#include <string>
// 3rd-party
#include <CLI/CLI.hpp>
// luca
#include <astdump.hpp>
#include <codegen.hpp>
#include <diag.hpp>
#include <parser.hpp>

int main(int argc, char** argv) {
  CLI::App app{"LUCA to C++ compiler"};
  std::string file;
  bool ast_dump = false;

  app.add_flag("--ast-dump", ast_dump, "Print the parsed AST");
  app.add_option("file", file, "Source file path")->required()->check(CLI::ExistingFile);
  try {
    app.parse(argc, argv);
  } catch (const CLI::Error& e) {
    return app.exit(e);
  }

  std::ifstream ifs;
  ifs.exceptions(std::ios::failbit | std::ios::badbit);
  std::string source;
  try {
    ifs.open(file);
    source.assign(std::istreambuf_iterator<char>{ifs}, std::istreambuf_iterator<char>{});
  } catch (const std::ios_base::failure&) {
    std::cerr << "error: cannot open file '" << file << "'\n";
    return 1;
  }

  try {
    const auto& [term, ctx] = parse(source);
    std::cout << (ast_dump ? dump(term) : gen_cpp23(term, ctx));
  } catch (const parse_err& e) {
    std::cerr << render(e.diag, source, file) << '\n';
    return 1;
  } catch (const std::logic_error& e) {
    std::cerr << "error: " << e.what() << '\n';
    return 1;
  }
}
