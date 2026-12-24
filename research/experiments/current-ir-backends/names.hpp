#pragma once

// Research-only target-aware spelling allocation for the production IR.
#include <algorithm>
#include <cctype>
#include <flat_map>
#include <flat_set>
#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "luca/ir.hpp"
#include "luca/utils.hpp"

namespace naming {
namespace ir = luca::ir;
using nameset = std::flat_set<std::string>;

struct rules {
  nameset macros, bad_rocq_global, bad_rocq_local;

  explicit rules(const std::string& filename) {
    std::ifstream f(filename);
    if (!f) throw std::runtime_error("cannot open target name rules");
    std::string kind, name;
    while (f >> kind >> name) {
      if (kind == "macro")
        macros.insert(name);
      else if (kind == "rocq_global")
        bad_rocq_global.insert(name);
      else if (kind == "rocq_local")
        bad_rocq_local.insert(name);
      else
        throw std::runtime_error("unknown target name rule");
    }
  }

  bool valid(std::string_view s, bool rocq, bool global) const {
    if (s.empty()) return false;
    auto first = [](char c) { return c == '_' || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); };
    auto rest = [&](char c) { return first(c) || (c >= '0' && c <= '9'); };
    if (!first(s.front()) || !std::all_of(s.begin() + 1, s.end(), rest)) return false;
    std::string name(s);
    if (rocq) return s != "_" && !(global ? bad_rocq_global : bad_rocq_local).contains(name);
    static const nameset keywords{
        "alignas",     "alignof",   "and",        "and_eq",    "asm",      "auto",         "bitand",
        "bitor",       "bool",      "break",      "case",      "catch",    "char",         "char8_t",
        "char16_t",    "char32_t",  "class",      "compl",     "concept",  "const",        "consteval",
        "constexpr",   "constinit", "const_cast", "continue",  "co_await", "co_return",    "co_yield",
        "decltype",    "default",   "delete",     "do",        "double",   "dynamic_cast", "else",
        "enum",        "explicit",  "export",     "extern",    "false",    "float",        "for",
        "friend",      "goto",      "if",         "inline",    "int",      "long",         "mutable",
        "namespace",   "new",       "noexcept",   "not",       "not_eq",   "nullptr",      "operator",
        "or",          "or_eq",     "private",    "protected", "public",   "register",     "reinterpret_cast",
        "requires",    "return",    "short",      "signed",    "sizeof",   "static",       "static_assert",
        "static_cast", "struct",    "switch",     "template",  "this",     "thread_local", "throw",
        "true",        "try",       "typedef",    "typeid",    "typename", "union",        "unsigned",
        "using",       "virtual",   "void",       "volatile",  "wchar_t",  "while",        "xor",
        "xor_eq"};
    if (keywords.contains(name) || macros.contains(name) || s.find("__") != s.npos) return false;
    if (s.size() > 1 && s[0] == '_' && s[1] >= 'A' && s[1] <= 'Z') return false;
    return true;
  }
};

struct refs {
  std::flat_set<std::size_t> locals;
  std::flat_set<std::size_t> globals;
};

class allocator {
 public:
  allocator(const ir::module& module, const rules& target, bool for_rocq)
      : m(module), rule(target), rocq(for_rocq), globals(m.global_count()), locals(m.local_count()) {
    nameset protected_globals;
    for (std::size_t i = 0; i < m.global_count(); ++i) {
      const auto& g = m.get(ir::global_id{i});
      if (!g.primitive && rule.valid(g.name, rocq, true)) protected_globals.insert(g.name);
    }
    nameset used_globals;
    for (std::size_t i = 0; i < m.global_count(); ++i) {
      const auto& g = m.get(ir::global_id{i});
      if (g.primitive) continue;
      std::string name = g.name;
      if (!rule.valid(name, rocq, true) || used_globals.contains(name)) {
        auto blocked = protected_globals;
        blocked.insert(used_globals.begin(), used_globals.end());
        name = fallback(g.name, blocked, true);
      }
      if (!used_globals.insert(name).second) throw std::runtime_error("duplicate target global name");
      globals[i] = name;
    }
    for (std::size_t i = 0; i < m.local_count(); ++i) {
      const auto& local = m.get(ir::local_id{i});
      if (!local.name.empty()) protected_locals.insert(local.name);
    }
    for (const auto& declaration : m.declarations()) {
      std::visit(luca::detail::cases{[&](const ir::inductive& ind) { inductive(ind); },
                                     [&](const ir::definition& def) { definition(def); }},
                 declaration);
    }
    nameset all_globals = used_globals;
    for (std::size_t i = 0; i < m.global_count(); ++i) all_globals.insert(m.get(ir::global_id{i}).name);
    module_name = fresh(rocq ? "Luca" : "Generated", all_globals, true);
    if (!rocq) {
      all_globals.insert(module_name);
      runtime_name = fresh("luca_runtime", all_globals, true);
      nameset unavailable = all_globals;
      unavailable.insert(runtime_name);
      unavailable.insert(protected_locals.begin(), protected_locals.end());
      for (const auto& name : locals)
        if (!name.empty()) unavailable.insert(name);
      match_name = fresh("luca_match", unavailable, false);
      static const nameset fixed{"std",    "string",  "vector", "runtime_error", "mpz_class", "get_mpz_t", "at",
                                 "fields", "tag",     "V",      "number",        "truth",     "calculate", "neg",
                                 "succ",   "nat_tag", "z_tag",  "bool_tag",      "n",         "a",         "b",
                                 "s",      "op"};
      for (const auto& name : fixed)
        if (rule.macros.contains(name)) throw std::runtime_error("macro conflicts with runtime identifier: " + name);
    }
  }

  const std::string& global(ir::global_id id) const { return globals.at(id.index); }
  const std::string& local(ir::local_id id) const {
    const auto& result = locals.at(id.index);
    if (result.empty()) throw std::runtime_error("unallocated local name");
    return result;
  }
  const std::string& module() const { return module_name; }
  const std::string& runtime() const { return runtime_name; }
  const std::string& match_temp() const { return match_name; }
  const std::vector<std::string>& global_names() const { return globals; }
  const std::vector<std::string>& local_names() const { return locals; }

 private:
  using env = std::flat_map<std::size_t, std::string>;
  const ir::module& m;
  const rules& rule;
  bool rocq;
  std::vector<std::string> globals, locals;
  nameset protected_locals;
  std::optional<ir::global_id> current;
  std::string module_name, runtime_name, match_name;

  std::string fresh(const std::string& preferred, const nameset& unavailable, bool global) const {
    for (std::size_t i = 0;; ++i) {
      auto candidate = preferred + (i ? "_" + std::to_string(i) : "");
      if (!unavailable.contains(candidate) && rule.valid(candidate, rocq, global)) return candidate;
    }
  }
  std::string fallback(const std::string& original, const nameset& unavailable, bool global) const {
    std::string base;
    if (original.empty())
      base = "luca_subject";
    else if (original == "_")
      base = "luca_underscore";
    else if (original.front() == '_' || original.find("__") != std::string::npos) {
      base = "luca_";
      bool underscore = true;
      for (char c : original) {
        if (c == '_') {
          if (!underscore) base += c;
          underscore = true;
        } else {
          base += c;
          underscore = false;
        }
      }
      if (base.back() == '_') base += 'x';
    } else
      base = original + "_luca";
    return fresh(base, unavailable, global);
  }

  void references(ir::term_id id, refs& result) const {
    std::visit(luca::detail::cases{[&](const ir::local_ref& x) { result.locals.insert(x.id.index); },
                                   [&](const ir::global_ref& x) { result.globals.insert(x.id.index); },
                                   [&](const ir::product& x) {
                                     if (m.get(x.parameter).type) references(*m.get(x.parameter).type, result);
                                     references(x.body, result);
                                   },
                                   [&](const ir::lambda& x) {
                                     if (m.get(x.parameter).type) references(*m.get(x.parameter).type, result);
                                     references(x.body, result);
                                   },
                                   [&](const ir::application& x) {
                                     references(x.function, result);
                                     for (auto a : x.arguments) references(a, result);
                                   },
                                   [&](const ir::let& x) {
                                     if (m.get(x.binding).type) references(*m.get(x.binding).type, result);
                                     references(x.value, result);
                                     references(x.body, result);
                                   },
                                   [&](const ir::arithmetic& x) {
                                     for (auto a : x.operands) references(a, result);
                                   },
                                   [&](const ir::case_expr& x) {
                                     result.globals.insert(x.family.index);
                                     references(x.scrutinee, result);
                                     if (x.return_motive.result) references(*x.return_motive.result, result);
                                     for (const auto& b : x.branches) {
                                       result.globals.insert(b.ctor.index);
                                       references(b.body, result);
                                     }
                                   },
                                   [&](const auto&) {}},
               m.get(id).value);
  }

  void bind(ir::local_id id, env& scope, nameset& group, const std::vector<ir::term_id>& tail) {
    refs needed;
    for (auto t : tail) references(t, needed);
    nameset unavailable = group;
    for (auto id_index : needed.locals) {
      auto it = scope.find(id_index);
      if (it != scope.end()) unavailable.insert(it->second);
    }
    if (rocq && current && needed.globals.contains(current->index)) unavailable.insert(global(*current));
    const auto& original = m.get(id).name;
    std::string name = locals.at(id.index);
    if (!name.empty()) {
      if (unavailable.contains(name)) throw std::runtime_error("shared binder name conflicts between IR contexts");
    } else if (rule.valid(original, rocq, false) && !unavailable.contains(original)) {
      name = original;
    } else {
      auto blocked = unavailable;
      blocked.insert(protected_locals.begin(), protected_locals.end());
      name = fallback(original, blocked, false);
    }
    locals[id.index] = name;
    group.insert(name);
    scope.insert_or_assign(id.index, name);
  }

  void bindings(const std::vector<ir::local_id>& params, env& scope, const std::vector<ir::term_id>& tail,
                bool include_types = true) {
    nameset group;
    for (std::size_t i = 0; i < params.size(); ++i) {
      if (include_types && m.get(params[i]).type) walk(*m.get(params[i]).type, scope);
      auto remaining = tail;
      if (include_types)
        for (std::size_t j = i + 1; j < params.size(); ++j)
          if (m.get(params[j]).type) remaining.push_back(*m.get(params[j]).type);
      bind(params[i], scope, group, remaining);
    }
  }

  void walk(ir::term_id id, const env& outer) {
    std::visit(luca::detail::cases{
                   [&](const ir::product& x) {
                     auto scope = outer;
                     bindings({x.parameter}, scope, {x.body});
                     walk(x.body, scope);
                   },
                   [&](const ir::lambda& x) {
                     auto scope = outer;
                     bindings({x.parameter}, scope, {x.body});
                     walk(x.body, scope);
                   },
                   [&](const ir::application& x) {
                     walk(x.function, outer);
                     for (auto a : x.arguments) walk(a, outer);
                   },
                   [&](const ir::let& x) {
                     if (m.get(x.binding).type) walk(*m.get(x.binding).type, outer);
                     walk(x.value, outer);
                     auto scope = outer;
                     nameset group;
                     std::vector<ir::term_id> tail{x.body};
                     if (!rocq) tail.push_back(x.value);  // C++ declarators enter scope before their initializer.
                     bind(x.binding, scope, group, tail);
                     walk(x.body, scope);
                   },
                   [&](const ir::arithmetic& x) {
                     for (auto a : x.operands) walk(a, outer);
                   },
                   [&](const ir::case_expr& x) {
                     walk(x.scrutinee, outer);
                     auto motive = outer;
                     std::vector<ir::local_id> binders{x.return_motive.subject};
                     binders.insert(binders.end(), x.return_motive.indices.begin(), x.return_motive.indices.end());
                     std::vector<ir::term_id> tail;
                     if (x.return_motive.result) tail.push_back(*x.return_motive.result);
                     bindings(binders, motive, tail, false);
                     if (x.return_motive.result) walk(*x.return_motive.result, motive);
                     for (const auto& b : x.branches) {
                       auto scope = outer;
                       bindings(b.fields, scope, {b.body}, false);
                       walk(b.body, scope);
                     }
                   },
                   [&](const auto&) {}},
               m.get(id).value);
  }

  void inductive(const ir::inductive& ind) {
    current = ind.id;
    std::vector<ir::term_id> tails{ind.result_sort};
    for (auto index : ind.indices)
      if (m.get(index).type) tails.push_back(*m.get(index).type);
    for (const auto& ctor : ind.constructors) {
      tails.push_back(ctor.result_type);
      for (auto field : ctor.fields)
        if (m.get(field).type) tails.push_back(*m.get(field).type);
    }
    env parameters;
    bindings(ind.parameters, parameters, tails);
    auto signature = parameters;
    bindings(ind.indices, signature, {ind.result_sort});
    walk(ind.result_sort, signature);
    for (const auto& ctor : ind.constructors) {
      auto fields = parameters;
      bindings(ctor.fields, fields, {ctor.result_type});
      walk(ctor.result_type, fields);
    }
  }
  void definition(const ir::definition& def) {
    current = def.id;
    env scope;
    bindings(def.parameters, scope, {def.result_type, def.body});
    walk(def.result_type, scope);
    walk(def.body, scope);
  }
};
}  // namespace naming
