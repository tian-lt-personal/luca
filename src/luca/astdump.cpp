#include "astdump.hpp"

#include <nlohmann/json.hpp>

#include "mp.hpp"

namespace {

void to_json(nlohmann::json& json, const ast::type& type) {
  std::visit(overloaded{
                 [&](const ast::type_int&) { json["int"] = nlohmann::json::object(); },
                 [&](const ast::type_bool&) { json["bool"] = nlohmann::json::object(); },
                 [&](const ast::type_arrow& arrow) {
                   json["arrow"] = nlohmann::json::object();
                   to_json(json["arrow"]["from"], *arrow.from);
                   to_json(json["arrow"]["to"], *arrow.to);
                 },
             },
             type);
}

void to_json(nlohmann::json& json, const ast::term& term) {
  std::visit(overloaded{
                 [&](const ast::var& var) { json["var"]["index"] = var.index; },
                 [&](const ast::abst& abstraction) {
                   json["abst"] = nlohmann::json::object();
                   to_json(json["abst"]["param_type"], abstraction.param_type);
                   to_json(json["abst"]["body"], *abstraction.body);
                 },
                 [&](const ast::appl& application) {
                   json["appl"] = nlohmann::json::object();
                   to_json(json["appl"]["func"], *application.func);
                   to_json(json["appl"]["arg"], *application.arg);
                 },
                 [&](const ast::li_int& literal) { json["li_int"]["value"] = literal.value; },
                 [&](const ast::li_bool& literal) { json["li_bool"]["value"] = literal.value; },
                 [&](const ast::binop& binop) {
                   json["binop"] = nlohmann::json::object();
                   json["binop"]["op"] = std::visit(overloaded{
                                                        [](tk::op_plus) -> nlohmann::json { return "+"; },
                                                        [](tk::op_minus) -> nlohmann::json { return "-"; },
                                                        [](tk::op_mul) -> nlohmann::json { return "*"; },
                                                        [](tk::op_div) -> nlohmann::json { return "/"; },
                                                        [](tk::op_eq) -> nlohmann::json { return "="; },
                                                        [](tk::op_ne) -> nlohmann::json { return "!="; },
                                                        [](tk::op_gt) -> nlohmann::json { return ">"; },
                                                        [](tk::op_lt) -> nlohmann::json { return "<"; },
                                                        [](const auto&) -> nlohmann::json { return nullptr; },
                                                    },
                                                    binop.op);
                   to_json(json["binop"]["left"], *binop.left);
                   to_json(json["binop"]["right"], *binop.right);
                 },
                 [&](const ast::ifexpr& ifexpr) {
                   json["ifexpr"] = nlohmann::json::object();
                   to_json(json["ifexpr"]["cond"], *ifexpr.cond);
                   to_json(json["ifexpr"]["then"], *ifexpr.then);
                   to_json(json["ifexpr"]["else"], *ifexpr.els);
                 },
             },
             term);
}

}  // namespace

nlohmann::json dump(const ast::term& term) {
  nlohmann::json json;
  to_json(json, term);
  return json;
}
