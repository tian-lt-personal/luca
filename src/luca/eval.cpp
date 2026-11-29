#include "eval.hpp"

#include <limits>
#include <memory>
#include <vector>

#include "mp.hpp"

struct closure {
  const ast::abst* abstraction;
  std::vector<value> environment;
};

namespace {

int checked_add(int left, int right) {
  auto result = static_cast<long long>(left) + right;
  if (result < std::numeric_limits<int>::min() || result > std::numeric_limits<int>::max())
    throw eval_err{"integer addition overflow"};
  return static_cast<int>(result);
}

int checked_sub(int left, int right) {
  auto result = static_cast<long long>(left) - right;
  if (result < std::numeric_limits<int>::min() || result > std::numeric_limits<int>::max())
    throw eval_err{"integer subtraction overflow"};
  return static_cast<int>(result);
}

int checked_mul(int left, int right) {
  auto result = static_cast<long long>(left) * right;
  if (result < std::numeric_limits<int>::min() || result > std::numeric_limits<int>::max())
    throw eval_err{"integer multiplication overflow"};
  return static_cast<int>(result);
}

int checked_div(int left, int right) {
  if (right == 0) throw eval_err{"division by zero"};
  if (left == std::numeric_limits<int>::min() && right == -1) throw eval_err{"integer division overflow"};
  return left / right;
}

value apply_binop(const token& op, int left, int right) {
  return std::visit(overloaded{
                        [=](tk::op_plus) -> value { return checked_add(left, right); },
                        [=](tk::op_minus) -> value { return checked_sub(left, right); },
                        [=](tk::op_mul) -> value { return checked_mul(left, right); },
                        [=](tk::op_div) -> value { return checked_div(left, right); },
                        [=](tk::op_eq) -> value { return left == right; },
                        [=](tk::op_ne) -> value { return left != right; },
                        [=](tk::op_gt) -> value { return left > right; },
                        [=](tk::op_lt) -> value { return left < right; },
                        [](const auto&) -> value { throw eval_err{"unsupported binary operator"}; },
                    },
                    op);
}

class evaluator {
 public:
  value run(const ast::term& term) { return evaluate(term, {}); }

 private:
  closure* make_closure(const ast::abst& abstraction, const std::vector<value>& environment) {
    auto instance = std::make_unique<closure>(closure{&abstraction, environment});
    auto* result = instance.get();
    closures_.push_back(std::move(instance));
    return result;
  }

  value evaluate(const ast::term& term, const std::vector<value>& environment) {
    return std::visit(overloaded{
                          [&](const ast::var& var) -> value {
                            if (var.index < 0 || static_cast<size_t>(var.index) >= environment.size())
                              throw eval_err{"invalid variable index"};
                            return environment[environment.size() - 1 - static_cast<size_t>(var.index)];
                          },
                          [&](const ast::abst& abstraction) -> value { return make_closure(abstraction, environment); },
                          [&](const ast::appl& application) -> value {
                            auto function = evaluate(*application.func, environment);
                            auto* function_closure = std::get<closure*>(function);
                            auto argument = evaluate(*application.arg, environment);
                            auto call_environment = function_closure->environment;
                            call_environment.push_back(std::move(argument));
                            return evaluate(*function_closure->abstraction->body, call_environment);
                          },
                          [](const ast::li_int& literal) -> value { return literal.value; },
                          [](const ast::li_bool& literal) -> value { return literal.value; },
                          [&](const ast::binop& binop) -> value {
                            auto left = evaluate(*binop.left, environment);
                            auto right = evaluate(*binop.right, environment);
                            return apply_binop(binop.op, std::get<int>(left), std::get<int>(right));
                          },
                          [&](const ast::ifexpr& ifexpr) -> value {
                            auto condition = evaluate(*ifexpr.cond, environment);
                            return evaluate(std::get<bool>(condition) ? *ifexpr.then : *ifexpr.els, environment);
                          },
                      },
                      term);
  }

  std::vector<std::unique_ptr<closure>> closures_;
};

}  // namespace

value evaluate(const ast::term& term) { return evaluator{}.run(term); }
