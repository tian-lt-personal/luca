// Research-only emitters over the production candidate IR; not a type checker.
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "luca/ir.hpp"
#include "luca/parser.hpp"
#include "luca/utils.hpp"
#include "names.hpp"

namespace ir = luca::ir;

class emitter {
 public:
  explicit emitter(const ir::module& module, const naming::rules& rules)
      : m(module), rn(module, rules, true), cn(module, rules, false) {
    for (const auto& decl : m.declarations()) {
      if (auto* ind = std::get_if<ir::inductive>(&decl)) {
        inductives.emplace(ind->id.index, ind);
        for (const auto& ctor : ind->constructors) {
          std::vector<ir::local_id> params = ind->parameters;
          params.insert(params.end(), ctor.fields.begin(), ctor.fields.end());
          signatures.emplace(ctor.id.index, std::move(params));
        }
      } else {
        const auto& def = std::get<ir::definition>(decl);
        definitions.emplace(def.id.index, &def);
        signatures.emplace(def.id.index, def.parameters);
      }
    }
  }

  std::string rocq() const {
    std::ostringstream out;
    out << "From Stdlib Require Import Arith Bool ZArith.\nModule " << rn.module() << ".\n";
    for (const auto& decl : m.declarations()) {
      if (const auto* ind = std::get_if<ir::inductive>(&decl)) {
        current = ind->id;
        out << "Inductive " << rn.global(ind->id);
        for (auto p : ind->parameters) out << " " << binder(p);
        out << " : ";
        for (auto p : ind->indices) out << "forall " << binder(p) << ", ";
        out << term(ind->result_sort) << " :=\n";
        for (const auto& ctor : ind->constructors) {
          out << "| " << rn.global(ctor.id) << " : ";
          for (auto f : ctor.fields) out << "forall " << binder(f) << ", ";
          out << term(ctor.result_type) << "\n";
        }
        out << ".\n\n";
      } else {
        const auto& d = std::get<ir::definition>(decl);
        current = d.id;
        if (d.role == ir::definition_role::theorem && !is_equality(d.result_type))
          throw std::runtime_error("prototype supports only Eq theorem results");
        out << (d.decreases ? "Fixpoint " : "Definition ") << rn.global(d.id);
        for (auto p : d.parameters) out << " " << binder(p);
        if (d.decreases) out << " {struct " << rn.local(*d.decreases) << "}";
        out << " : " << term(d.result_type) << " :=\n  " << term(d.body) << ".\n\n";
      }
    }
    out << "End " << rn.module() << ".\n";
    for (const auto& decl : m.declarations()) {
      if (auto* d = std::get_if<ir::definition>(&decl))
        out << "Print Assumptions " << rn.module() << "." << rn.global(d->id) << ".\n";
    }
    return out.str();
  }

  std::string cpp() const {
    std::ostringstream out;
    out << R"LUCA_RUNTIME(#include <gmpxx.h>
#include <stdexcept>
#include <string>
#include <vector>

)LUCA_RUNTIME";
    out << "namespace " << cn.module() << " {\nnamespace " << cn.runtime() << " {\n";
    out << R"LUCA_RUNTIME(constexpr int nat_tag = -1, z_tag = -2, bool_tag = -3;
struct V { int tag; mpz_class n; ::std::vector<V> fields; };
V number(int tag, const ::std::string& s) { return {tag, mpz_class(s, 10), {}}; }
V number(int tag, const mpz_class& n) { return {tag, n, {}}; }
V truth(bool b) { return {bool_tag, b ? 1 : 0, {}}; }
V calculate(int tag, const ::std::string& op, const V& a, const V& b) {
  if (a.tag != tag || b.tag != tag) throw ::std::runtime_error("numeric type mismatch");
  mpz_class n;
  if (op == "+") n = a.n + b.n;
  else if (op == "-") { n = a.n - b.n; if (tag == nat_tag && n < 0) n = 0; }
  else if (op == "*") n = a.n * b.n;
  else if (op == "/") { if (b.n == 0) n = 0; else mpz_tdiv_q(n.get_mpz_t(), a.n.get_mpz_t(), b.n.get_mpz_t()); }
  else if (op == "%") { if (b.n == 0) n = a.n; else mpz_tdiv_r(n.get_mpz_t(), a.n.get_mpz_t(), b.n.get_mpz_t()); }
  else throw ::std::runtime_error("unknown numeric operation");
  return number(tag, n);
}
V neg(const V& a) {
  if (a.tag != z_tag) throw ::std::runtime_error("negative expects Z");
  return number(z_tag, mpz_class(-a.n));
}
V succ(const V& a) {
  if (a.tag != nat_tag || a.n < 0) throw ::std::runtime_error("Succ expects Nat");
  return number(nat_tag, mpz_class(a.n + 1));
}
)LUCA_RUNTIME";
    out << "} // runtime\n";
    for (const auto& decl : m.declarations()) {
      if (const auto* ind = std::get_if<ir::inductive>(&decl)) {
        for (auto p : ind->parameters)
          if (!is_sort_parameter(p)) throw std::runtime_error("only type-valued inductive parameters supported");
        for (const auto& ctor : ind->constructors) {
          for (auto field : ctor.fields)
            if (is_sort_parameter(field)) throw std::runtime_error("type-valued constructor fields unsupported");
          out << rt("V") << " " << cn.global(ctor.id) << "(";
          print_cpp_params(out, ctor.fields);
          out << ") { return {" << ctor.id.index << ", 0, {";
          bool first = true;
          for (auto f : ctor.fields) {
            if (!first) out << ", ";
            first = false;
            out << cn.local(f);
          }
          out << "}}; }\n";
        }
      } else {
        const auto& d = std::get<ir::definition>(decl);
        if (d.role == ir::definition_role::theorem) continue;
        if (is_equality(d.result_type) || std::holds_alternative<ir::sort>(m.get(d.result_type).value))
          throw std::runtime_error("proof-valued and type-valued runtime functions unsupported");
        out << rt("V") << " " << cn.global(d.id) << "(";
        print_cpp_params(out, d.parameters);
        out << ") { return " << cpp_term(d.body) << "; }\n";
      }
    }
    out << "} // namespace " << cn.module() << "\n";
    return out.str();
  }

  std::string names() const {
    std::ostringstream out;
    out << "meta rocq_module " << rn.module() << "\n"
        << "meta cpp_namespace " << cn.module() << "\n"
        << "meta cpp_runtime " << cn.runtime() << "\n"
        << "meta cpp_match " << cn.match_temp() << "\n";
    auto show = [](const std::string& value) { return value.empty() ? "-" : value; };
    for (std::size_t i = 0; i < m.global_count(); ++i)
      out << "global g" << i << " " << show(m.get(ir::global_id{i}).name) << " " << show(rn.global_names()[i]) << " "
          << show(cn.global_names()[i]) << "\n";
    for (std::size_t i = 0; i < m.local_count(); ++i)
      out << "local l" << i << " " << show(m.get(ir::local_id{i}).name) << " " << show(rn.local_names()[i]) << " "
          << show(cn.local_names()[i]) << "\n";
    return out.str();
  }

 private:
  const ir::module& m;
  naming::allocator rn, cn;
  mutable std::optional<ir::global_id> current;
  std::string rt(std::string_view name) const {
    return "::" + cn.module() + "::" + cn.runtime() + "::" + std::string(name);
  }
  std::map<std::size_t, const ir::inductive*> inductives;
  std::map<std::size_t, const ir::definition*> definitions;
  std::map<std::size_t, std::vector<ir::local_id>> signatures;

  bool is_sort_parameter(ir::local_id id) const {
    const auto& p = m.get(id);
    if (!p.type) throw std::runtime_error("untyped parameter");
    const auto* sort = std::get_if<ir::sort>(&m.get(*p.type).value);
    return sort && sort->kind == ir::sort_kind::type;
  }
  bool is_equality(ir::term_id id) const {
    const auto* app = std::get_if<ir::application>(&m.get(id).value);
    if (!app) return false;
    const auto* head = std::get_if<ir::global_ref>(&m.get(app->function).value);
    return head && m.get(head->id).primitive == ir::builtin::equality;
  }
  std::string binder(ir::local_id id) const {
    const auto& p = m.get(id);
    if (!p.type) throw std::runtime_error("untyped Rocq binder");
    return "(" + rn.local(id) + " : " + term(*p.type) + ")";
  }
  std::string rglobal(ir::global_id id) const {
    const auto& g = m.get(id);
    if (!g.primitive) return current && *current == id ? rn.global(id) : rn.module() + "." + rn.global(id);
    switch (*g.primitive) {
      case ir::builtin::nat:
        return "Corelib.Init.Datatypes.nat";
      case ir::builtin::zero:
        return "Corelib.Init.Datatypes.O";
      case ir::builtin::succ:
        return "Corelib.Init.Datatypes.S";
      case ir::builtin::Z:
        return "Corelib.Numbers.BinNums.Z";
      case ir::builtin::boolean:
        return "Corelib.Init.Datatypes.bool";
      case ir::builtin::false_:
        return "Corelib.Init.Datatypes.false";
      case ir::builtin::true_:
        return "Corelib.Init.Datatypes.true";
      case ir::builtin::equality:
        return "Corelib.Init.Logic.eq";
      case ir::builtin::refl:
        return "Corelib.Init.Logic.eq_refl";
      case ir::builtin::congruence:
        return "Corelib.Init.Logic.f_equal";
    }
    throw std::runtime_error("unknown primitive");
  }
  std::string arithmetic(const ir::arithmetic& a) const {
    if (!a.type) throw std::runtime_error("unresolved numeric type");
    bool nat = *a.type == ir::numeric_type::nat;
    std::string fn;
    switch (a.op) {
      case ir::arithmetic_op::positive:
        return term(a.operands.at(0));
      case ir::arithmetic_op::negative:
        fn = "Corelib.BinNums.IntDef.Z.opp";
        break;
      case ir::arithmetic_op::add:
        fn = nat ? "Corelib.Init.Nat.add" : "Corelib.BinNums.IntDef.Z.add";
        break;
      case ir::arithmetic_op::subtract:
        fn = nat ? "Corelib.Init.Nat.sub" : "Corelib.BinNums.IntDef.Z.sub";
        break;
      case ir::arithmetic_op::multiply:
        fn = nat ? "Corelib.Init.Nat.mul" : "Corelib.BinNums.IntDef.Z.mul";
        break;
      case ir::arithmetic_op::divide:
        fn = nat ? "Corelib.Init.Nat.div" : "Corelib.BinNums.IntDef.Z.quot";
        break;
      case ir::arithmetic_op::remainder:
        fn = nat ? "Corelib.Init.Nat.modulo" : "Corelib.BinNums.IntDef.Z.rem";
        break;
    }
    std::string result = "(" + fn;
    for (auto op : a.operands) result += " " + term(op);
    return result + ")";
  }
  std::string term(ir::term_id id) const {
    return std::visit(
        luca::detail::cases{
            [&](const ir::sort& x) { return std::string(x.kind == ir::sort_kind::prop ? "Prop" : "Type"); },
            [&](const ir::local_ref& x) { return rn.local(x.id); },
            [&](const ir::global_ref& x) { return "(@" + rglobal(x.id) + ")"; },
            [&](const ir::product& x) { return "(forall " + binder(x.parameter) + ", " + term(x.body) + ")"; },
            [&](const ir::lambda& x) { return "(fun " + binder(x.parameter) + " => " + term(x.body) + ")"; },
            [&](const ir::application& x) {
              std::string s = "(" + term(x.function);
              for (auto a : x.arguments) s += " " + term(a);
              return s + ")";
            },
            [&](const ir::let& x) {
              return "(let " + rn.local(x.binding) + " : " + term(*m.get(x.binding).type) + " := " + term(x.value) +
                     " in " + term(x.body) + ")";
            },
            [&](const ir::literal& x) {
              if (!x.type) throw std::runtime_error("unresolved literal type");
              auto pos = x.digits.find_first_not_of('0');
              auto digits = pos == std::string::npos ? "0" : x.digits.substr(pos);
              return "(" + digits + (*x.type == ir::numeric_type::nat ? "%nat)" : "%Z)");
            },
            [&](const ir::arithmetic& x) { return arithmetic(x); },
            [&](const ir::case_expr& x) {
              std::string s = "(match " + term(x.scrutinee) + " as " + rn.local(x.return_motive.subject);
              if (!x.return_motive.indices.empty()) {
                auto found = inductives.find(x.family.index);
                if (found == inductives.end()) throw std::runtime_error("indexed primitive unsupported");
                s += " in (" + rglobal(x.family);
                for (auto p : found->second->parameters) {
                  (void)p;
                  s += " _";
                }
                for (auto p : x.return_motive.indices) s += " " + rn.local(p);
                s += ")";
              }
              if (x.return_motive.result) s += " return " + term(*x.return_motive.result);
              s += " with";
              for (const auto& b : x.branches) {
                s += " | @" + rglobal(b.ctor);
                auto family = inductives.find(x.family.index);
                if (family != inductives.end())
                  for (auto p : family->second->parameters) {
                    (void)p;
                    s += " _";
                  }
                for (auto f : b.fields) s += " " + rn.local(f);
                s += " => " + term(b.body);
              }
              return s + " end)";
            }},
        m.get(id).value);
  }
  void print_cpp_params(std::ostringstream& out, const std::vector<ir::local_id>& params) const {
    bool first = true;
    for (auto p : params) {
      if (is_sort_parameter(p)) continue;
      if (is_equality(*m.get(p).type) || std::holds_alternative<ir::sort>(m.get(*m.get(p).type).value))
        throw std::runtime_error("proof-valued parameters unsupported");
      if (!first) out << ", ";
      first = false;
      out << "[[maybe_unused]] " << rt("V") << " " << cn.local(p);
    }
  }
  std::string cpp_call(ir::global_id id, const std::vector<ir::term_id>& args) const {
    auto primitive = m.get(id).primitive;
    if (primitive) {
      switch (*primitive) {
        case ir::builtin::zero:
          if (args.empty()) return rt("number") + "(" + rt("nat_tag") + ", ::std::string(\"0\"))";
          break;
        case ir::builtin::true_:
          if (args.empty()) return rt("truth") + "(true)";
          break;
        case ir::builtin::false_:
          if (args.empty()) return rt("truth") + "(false)";
          break;
        case ir::builtin::succ:
          if (args.size() == 1) return rt("succ") + "(" + cpp_term(args[0]) + ")";
          break;
        default:
          break;
      }
      throw std::runtime_error("unsupported primitive or primitive arity in runtime expression");
    }
    auto d = definitions.find(id.index);
    if (d != definitions.end() && d->second->role == ir::definition_role::theorem)
      throw std::runtime_error("proof used as runtime value");
    const auto& params = signatures.at(id.index);
    if (args.size() != params.size()) throw std::runtime_error("partial or over-application unsupported");
    std::string s = "::" + cn.module() + "::" + cn.global(id) + "(";
    bool first = true;
    for (std::size_t i = 0; i < args.size(); ++i) {
      if (is_sort_parameter(params[i])) continue;
      if (!first) s += ", ";
      first = false;
      s += cpp_term(args[i]);
    }
    return s + ")";
  }
  std::string cpp_term(ir::term_id id) const {
    return std::visit(
        luca::detail::cases{
            [&](const ir::local_ref& x) {
              if (is_sort_parameter(x.id)) throw std::runtime_error("erased type used as runtime value");
              return cn.local(x.id);
            },
            [&](const ir::global_ref& x) { return cpp_call(x.id, {}); },
            [&](const ir::application& x) {
              const auto* ref = std::get_if<ir::global_ref>(&m.get(x.function).value);
              if (!ref) throw std::runtime_error("higher-order application unsupported in runtime code");
              return cpp_call(ref->id, x.arguments);
            },
            [&](const ir::let& x) {
              return "([&]() -> " + rt("V") + " { auto " + cn.local(x.binding) + " = " + cpp_term(x.value) +
                     "; return " + cpp_term(x.body) + "; }())";
            },
            [&](const ir::literal& x) {
              if (!x.type) throw std::runtime_error("unresolved literal type");
              return rt("number") + "(" + rt(*x.type == ir::numeric_type::nat ? "nat_tag" : "z_tag") +
                     ", ::std::string(\"" + x.digits + "\"))";
            },
            [&](const ir::arithmetic& x) {
              if (!x.type) throw std::runtime_error("unresolved arithmetic type");
              std::string a = cpp_term(x.operands.at(0));
              if (x.op == ir::arithmetic_op::positive) return a;
              if (x.op == ir::arithmetic_op::negative) return rt("neg") + "(" + a + ")";
              std::string op;
              switch (x.op) {
                case ir::arithmetic_op::add:
                  op = "+";
                  break;
                case ir::arithmetic_op::subtract:
                  op = "-";
                  break;
                case ir::arithmetic_op::multiply:
                  op = "*";
                  break;
                case ir::arithmetic_op::divide:
                  op = "/";
                  break;
                case ir::arithmetic_op::remainder:
                  op = "%";
                  break;
                default:
                  throw std::runtime_error("unsupported arithmetic");
              }
              return rt("calculate") + "(" + rt(*x.type == ir::numeric_type::nat ? "nat_tag" : "z_tag") + ", \"" + op +
                     "\", " + a + ", " + cpp_term(x.operands.at(1)) + ")";
            },
            [&](const ir::case_expr& x) {
              const auto& v = cn.match_temp();
              std::string s =
                  "([&]() -> " + rt("V") + " { const " + rt("V") + " " + v + " = " + cpp_term(x.scrutinee) + "; ";
              auto prim = m.get(x.family).primitive;
              if (prim == ir::builtin::nat)
                s += "if (" + v + ".tag != " + rt("nat_tag") + " || " + v +
                     ".n < 0) throw ::std::runtime_error(\"expected Nat\"); ";
              if (prim == ir::builtin::boolean)
                s += "if (" + v + ".tag != " + rt("bool_tag") + ") throw ::std::runtime_error(\"expected Bool\"); ";
              for (const auto& b : x.branches) {
                auto ctor = m.get(b.ctor).primitive;
                if (ctor == ir::builtin::zero || ctor == ir::builtin::false_)
                  s += "if (" + v + ".n == 0) { ";
                else if (ctor == ir::builtin::succ)
                  s += "if (" + v + ".n > 0) { ";
                else if (ctor == ir::builtin::true_)
                  s += "if (" + v + ".n == 1) { ";
                else
                  s += "if (" + v + ".tag == " + std::to_string(b.ctor.index) + ") { ";
                for (std::size_t i = 0; i < b.fields.size(); ++i) {
                  if (ctor == ir::builtin::succ)
                    s += "[[maybe_unused]] auto " + cn.local(b.fields[i]) + " = " + rt("number") + "(" + rt("nat_tag") +
                         ", ::mpz_class(" + v + ".n - 1)); ";
                  else
                    s += "[[maybe_unused]] auto " + cn.local(b.fields[i]) + " = " + v + ".fields.at(" +
                         std::to_string(i) + "); ";
                }
                s += "return " + cpp_term(b.body) + "; } ";
              }
              return s + "throw ::std::runtime_error(\"invalid match value\"); }())";
            },
            [&](const auto&) -> std::string { throw std::runtime_error("unsupported term in runtime expression"); }},
        m.get(id).value);
  }
};

int main(int argc, char** argv) {
  try {
    if (argc < 3 || argc > 4)
      throw std::runtime_error("usage: emit input.luca --candidates | emit input.luca output-directory rules");
    std::ifstream file(argv[1], std::ios::binary);
    if (!file) throw std::runtime_error("cannot open source");
    std::string source(std::istreambuf_iterator<char>{file}, {});
    const auto ast = luca::parse(std::move(source));
    const auto module = ir::lower(ast);
    if (std::string_view(argv[2]) == "--candidates" && argc == 3) {
      for (std::size_t i = 0; i < module.global_count(); ++i) {
        const auto& g = module.get(ir::global_id{i});
        if (!g.primitive && !g.name.empty()) std::cout << "global " << g.name << "\n";
      }
      for (std::size_t i = 0; i < module.local_count(); ++i) {
        const auto& l = module.get(ir::local_id{i});
        if (!l.name.empty()) std::cout << "local " << l.name << "\n";
      }
      return 0;
    }
    if (argc != 4) throw std::runtime_error("missing target name rules");
    const naming::rules rules(argv[3]);
    const emitter e(module, rules);
    const auto rocq = e.rocq();
    const auto cpp = e.cpp();
    std::string dir = argv[2];
    std::ofstream(dir + "/Generated.v") << rocq;
    std::ofstream(dir + "/generated.cpp") << cpp;
    std::ofstream(dir + "/names.txt") << e.names();
  } catch (const std::exception& e) {
    std::cerr << "emit: " << e.what() << '\n';
    return 1;
  }
}
