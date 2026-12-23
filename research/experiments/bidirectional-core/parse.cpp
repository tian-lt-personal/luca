// Research-only adapter from the production parser's AST to a small JSON format.
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>

#include "luca/parser.hpp"

namespace ast = luca::ast;

class writer {
 public:
  explicit writer(const ast::program& program) : program_(program) {}

  void name(const ast::identifier& id) const {
    // The lexer permits only ASCII letters, digits, and underscores in names.
    std::cout << '"' << ast::source_text(program_, id.loc) << '"';
  }

  void expr(const ast::expr& value) const {
    std::cout << "{\"span\":[" << value.loc.begin << ',' << value.loc.end << "],\"node\":";
    expr_value(value);
    std::cout << '}';
  }

  static const char* op(luca::token_kind kind) {
    switch (kind) {
      case luca::token_kind::plus: return "+";
      case luca::token_kind::minus: return "-";
      case luca::token_kind::star: return "*";
      case luca::token_kind::slash: return "/";
      case luca::token_kind::percent: return "%";
      default: throw std::runtime_error("unsupported operator");
    }
  }

  void expr_value(const ast::expr& value) const {
    if (const auto* n = std::get_if<ast::name_expr>(&value.value)) {
      std::cout << "{\"kind\":\"name\",\"name\":";
      name(n->name);
      std::cout << '}';
    } else if (const auto* s = std::get_if<ast::sort_expr>(&value.value)) {
      std::cout << "{\"kind\":\"sort\",\"name\":\"" << (s->value == ast::sort::type ? "Type" : "Prop") << "\"}";
    } else if (std::holds_alternative<ast::integer_expr>(value.value)) {
      std::cout << "{\"kind\":\"integer\",\"value\":\"" << ast::source_text(program_, value.loc) << "\"}";
    } else if (const auto* u = std::get_if<ast::unary_expr>(&value.value)) {
      std::cout << "{\"kind\":\"unary\",\"op\":\"" << op(u->op) << "\",\"operand\":";
      expr(u->operand);
      std::cout << '}';
    } else if (const auto* b = std::get_if<ast::binary_expr>(&value.value)) {
      std::cout << "{\"kind\":\"binary\",\"op\":\"" << op(b->op) << "\",\"left\":";
      expr(b->left);
      std::cout << ",\"right\":";
      expr(b->right);
      std::cout << '}';
    } else if (const auto* p = std::get_if<ast::parenthesized_expr>(&value.value)) {
      expr(p->inner);
    } else if (const auto* a = std::get_if<ast::application_expr>(&value.value)) {
      std::cout << "{\"kind\":\"call\",\"callee\":";
      expr(a->callee);
      std::cout << ",\"args\":[";
      bool first = true;
      for (const auto& arg : a->arguments) {
        if (!first) std::cout << ',';
        first = false;
        expr(arg);
      }
      std::cout << "]}";
    } else if (const auto* a = std::get_if<ast::dependent_arrow_expr>(&value.value)) {
      std::cout << "{\"kind\":\"pi\",\"binder\":{";
      std::cout << "\"name\":";
      name(a->parameter.name);
      std::cout << ",\"type\":";
      expr(a->parameter.type);
      std::cout << "},\"body\":";
      expr(a->codomain);
      std::cout << '}';
    } else if (const auto* a = std::get_if<ast::arrow_expr>(&value.value)) {
      std::cout << "{\"kind\":\"arrow\",\"domain\":";
      expr(a->domain);
      std::cout << ",\"codomain\":";
      expr(a->codomain);
      std::cout << '}';
    } else if (const auto* f = std::get_if<ast::function_expr>(&value.value)) {
      std::cout << "{\"kind\":\"lambda\",\"parameters\":";
      binders(f->parameters);
      std::cout << ",\"body\":";
      expr(f->body);
      std::cout << '}';
    } else if (const auto* l = std::get_if<ast::let_expr>(&value.value)) {
      std::cout << "{\"kind\":\"let\",\"binder\":{\"name\":";
      name(l->binding.name);
      std::cout << ",\"type\":";
      expr(l->binding.type);
      std::cout << "},\"value\":";
      expr(l->value);
      std::cout << ",\"body\":";
      expr(l->body);
      std::cout << '}';
    } else if (const auto* m = std::get_if<ast::match_expr>(&value.value)) {
      std::cout << "{\"kind\":\"match\",\"scrutinee\":";
      expr(m->scrutinee);
      std::cout << ",\"as\":";
      if (m->as_name) name(*m->as_name); else std::cout << "null";
      std::cout << ",\"in\":";
      if (m->in) {
        std::cout << "{\"family\":";
        name(m->in->family);
        std::cout << ",\"indices\":[";
        bool first_index = true;
        for (const auto& index : m->in->indices) {
          if (!first_index) std::cout << ',';
          first_index = false;
          name(index);
        }
        std::cout << "]}";
      } else {
        std::cout << "null";
      }
      std::cout << ",\"return\":";
      if (m->return_type) expr(m->return_type->get()); else std::cout << "null";
      std::cout << ",\"branches\":[";
      bool first = true;
      for (const auto& b : m->branches) {
        if (!first) std::cout << ',';
        first = false;
        std::cout << "{\"ctor\":";
        name(b.ctor);
        std::cout << ",\"parameters\":[";
        bool first_param = true;
        for (const auto& p : b.parameters) {
          if (!first_param) std::cout << ',';
          first_param = false;
          name(p);
        }
        std::cout << "],\"body\":";
        expr(b.body);
        std::cout << '}';
      }
      std::cout << "]}";
    } else {
      throw std::runtime_error("expression is outside this experiment at byte " + std::to_string(value.loc.begin));
    }
  }

  void binders(const std::vector<ast::binder>& bs) const {
    std::cout << '[';
    bool first = true;
    for (const auto& b : bs) {
      if (!first) std::cout << ',';
      first = false;
      std::cout << "{\"name\":";
      name(b.name);
      std::cout << ",\"type\":";
      expr(b.type);
      std::cout << '}';
    }
    std::cout << ']';
  }

  void declaration(const ast::dcl& declaration) const {
    std::visit([this](const auto& d) {
      using T = std::decay_t<decltype(d)>;
      if constexpr (std::is_same_v<T, ast::inductive_dcl>) {
        std::cout << "{\"kind\":\"inductive\",\"name\":";
        name(d.name);
        std::cout << ",\"parameters\":";
        binders(d.parameters);
        std::cout << ",\"type\":";
        expr(d.type);
        std::cout << ",\"constructors\":[";
        bool first = true;
        for (const auto& c : d.ctors) {
          if (!first) std::cout << ',';
          first = false;
          std::cout << "{\"name\":";
          name(c.name);
          std::cout << ",\"parameters\":";
          binders(c.parameters);
          std::cout << ",\"type\":";
          if (c.type) expr(c.type->get()); else std::cout << "null";
          std::cout << '}';
        }
        std::cout << "]}";
      } else if constexpr (std::is_same_v<T, ast::function_dcl> || std::is_same_v<T, ast::theorem_dcl>) {
        std::cout << "{\"kind\":\"" << (std::is_same_v<T, ast::function_dcl> ? "function" : "theorem") << "\",\"name\":";
        name(d.name);
        std::cout << ",\"parameters\":";
        binders(d.parameters);
        std::cout << ",\"type\":";
        if constexpr (std::is_same_v<T, ast::function_dcl>) expr(d.result_type); else expr(d.proposition);
        std::cout << ",\"decreases\":";
        if (d.decreases) name(*d.decreases); else std::cout << "null";
        std::cout << ",\"body\":";
        expr(d.body);
        std::cout << '}';
      } else {
        std::cout << "{\"kind\":\"test\",\"name\":";
        name(d.name);
        std::cout << ",\"body\":";
        expr(d.body);
        std::cout << '}';
      }
    }, declaration);
  }

 private:
  const ast::program& program_;
};

int main(int argc, char** argv) {
  try {
    if (argc != 2) throw std::runtime_error("usage: parse <source.luca>");
    std::ifstream file(argv[1], std::ios::binary);
    if (!file) throw std::runtime_error("cannot open source");
    std::string source(std::istreambuf_iterator<char>{file}, {});
    const auto program = luca::parse(std::move(source));
    writer out(program);
    std::cout << '[';
    bool first = true;
    for (const auto& d : program.dcls) {
      if (!first) std::cout << ',';
      first = false;
      out.declaration(d);
    }
    std::cout << "]\n";
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
