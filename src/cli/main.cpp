// std
#include <fstream>
#include <iostream>
#include <string>
// 3rd-party
#include <CLI/CLI.hpp>
#include <nlohmann/json.hpp>
// luca
#include <astdump.hpp>
#include <diag.hpp>
#include <eval.hpp>
#include <mp.hpp>
#include <parser.hpp>

namespace {

void print_value(const value& v) {
  std::visit(overloaded{
                 [](int val) { std::cout << val; },
                 [](bool val) { std::cout << (val ? "true" : "false"); },
                 [](const closure*) {},
             },
             v);
}

}  // namespace

int main(int argc, char** argv) {
  CLI::App app{"LUCA — a minifunctional language"};
  std::string file;
  bool dump_mode = false;

  app.add_option("file", file, "Source file path")->required()->check(CLI::ExistingFile);
  app.add_flag("-d", dump_mode, "Output AST as JSON");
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
    auto result = parse(source);
    if (dump_mode) {
      std::cout << dump(result.first).dump(2) << '\n';
    } else {
      print_value(evaluate(result.first));
      std::cout << '\n';
    }
  } catch (const parse_err& e) {
    std::cerr << render(e.diag, source, file) << '\n';
    return 1;
  } catch (const eval_err& e) {
    std::cerr << "error: " << e.what() << '\n';
    return 1;
  } catch (const std::logic_error& e) {
    std::cerr << "error: " << e.what() << '\n';
    return 1;
  }
}
