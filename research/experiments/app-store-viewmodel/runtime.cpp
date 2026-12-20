#include <array>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string_view>

#include "generated.hpp"

using namespace app_store;

void require(bool condition, const char* message) {
  if (!condition) {
    std::cerr << message << '\n';
    std::exit(1);
  }
}

int main(int argc, char** argv) {
  constexpr auto no = Command::NoCommand;
  constexpr auto download = Command::DownloadCommand;
  constexpr auto launch = Command::LaunchCommand;
  constexpr auto ready = State::Ready;
  constexpr auto p0 = State::DownloadingP0;
  constexpr auto p25 = State::DownloadingP25;
  constexpr auto p50 = State::DownloadingP50;
  constexpr auto p75 = State::DownloadingP75;
  constexpr auto p100 = State::DownloadingP100;
  constexpr auto installed = State::Installed;
  constexpr auto failed = State::Failed;
  constexpr std::array states{ready, p0, p25, p50, p75, p100, installed, failed};
  constexpr std::array events{Event::PrimaryPressed, Event::Progressed, Event::DownloadSucceeded,
                              Event::DownloadFailed, Event::Uninstalled};
  constexpr std::array<std::array<Step, 5>, 8> expected{{
      {{{p0, download}, {ready, no}, {ready, no}, {ready, no}, {ready, no}}},
      {{{p0, no}, {p25, no}, {installed, no}, {failed, no}, {p0, no}}},
      {{{p25, no}, {p50, no}, {installed, no}, {failed, no}, {p25, no}}},
      {{{p50, no}, {p75, no}, {installed, no}, {failed, no}, {p50, no}}},
      {{{p75, no}, {p100, no}, {installed, no}, {failed, no}, {p75, no}}},
      {{{p100, no}, {p100, no}, {installed, no}, {failed, no}, {p100, no}}},
      {{{installed, launch}, {installed, no}, {installed, no}, {installed, no}, {ready, no}}},
      {{{p0, download}, {failed, no}, {failed, no}, {failed, no}, {failed, no}}},
  }};
  constexpr std::array<ViewData, 8> expected_views{{
      {Button::InstallButton, std::nullopt, false},
      {Button::WorkingButton, Progress::P0, false},
      {Button::WorkingButton, Progress::P25, false},
      {Button::WorkingButton, Progress::P50, false},
      {Button::WorkingButton, Progress::P75, false},
      {Button::WorkingButton, Progress::P100, false},
      {Button::OpenButton, std::nullopt, false},
      {Button::RetryButton, std::nullopt, true},
  }};
  constexpr std::array ids{AppId::Notes, AppId::Sketch};
  constexpr std::array prices{Price::Free, Price::Paid};
  constexpr std::array ratings{Rating::Unrated, Rating::One, Rating::Two, Rating::Three, Rating::Four,
                               Rating::Five};

  if (argc == 2 && std::string_view(argv[1]) == "--observe") {
    for (auto id : ids) {
      for (auto price : prices) {
        for (auto rating : ratings) {
          for (auto state : states) {
            for (auto event : events) {
              const auto result = update({{id, price, rating}, state}, event);
              std::cout << static_cast<int>(result.model.info.id) << ' '
                        << static_cast<int>(result.model.info.price) << ' '
                        << static_cast<int>(result.model.info.rating) << ' '
                        << static_cast<int>(result.model.state) << ' ' << static_cast<int>(result.command) << '\n';
            }
          }
        }
      }
    }
    for (auto id : ids) {
      for (auto price : prices) {
        for (auto rating : ratings) {
          for (auto state : states) {
            const auto view = present({{id, price, rating}, state});
            const int progress = view.data.progress ? static_cast<int>(*view.data.progress) + 1 : 0;
            std::cout << static_cast<int>(view.info.id) << ' ' << static_cast<int>(view.info.price) << ' '
                      << static_cast<int>(view.info.rating) << ' ' << static_cast<int>(view.data.button) << ' '
                      << progress << ' ' << static_cast<int>(view.data.show_error) << '\n';
          }
        }
      }
    }
    return 0;
  }
  if (argc != 1) {
    std::cerr << "unexpected argument\n";
    return 2;
  }

  std::size_t transitions_checked = 0;
  std::size_t views_checked = 0;
  for (auto id : ids) {
    for (auto price : prices) {
      for (auto rating : ratings) {
        const AppInfo app{id, price, rating};
        for (std::size_t i = 0; i < states.size(); ++i) {
          const Model model{app, states[i]};
          require(present(model) == View{app, expected_views[i]}, "view mismatch");
          ++views_checked;
          for (std::size_t j = 0; j < events.size(); ++j) {
            require(decide(states[i], events[j]) == expected[i][j], "transition mismatch");
            require(update(model, events[j]) == Outcome{{app, expected[i][j].next}, expected[i][j].command},
                    "update mismatch");
            ++transitions_checked;
          }
        }
      }
    }
  }

  Model model{{AppId::Notes, Price::Free, Rating::Four}, ready};
  auto step = update(model, Event::PrimaryPressed);
  require(step == Outcome{{model.info, p0}, download}, "install request failed");
  model = update(step.model, Event::Progressed).model;
  model = update(model, Event::Progressed).model;
  require(model.state == p50, "progress failed");
  model = update(model, Event::DownloadFailed).model;
  require(present(model).data == expected_views[7], "failure view failed");
  step = update(model, Event::PrimaryPressed);
  require(step == Outcome{{model.info, p0}, download}, "retry failed");
  model = update(step.model, Event::DownloadSucceeded).model;
  require(present(model).data == expected_views[6], "installed view failed");
  step = update(model, Event::PrimaryPressed);
  require(step == Outcome{{model.info, installed}, launch}, "open failed");
  model = update(step.model, Event::Uninstalled).model;
  require(model.state == ready, "uninstall failed");

  bool rejected_state = false;
  try {
    (void)present({model.info, static_cast<State>(123)});
  } catch (const std::invalid_argument&) {
    rejected_state = true;
  }
  require(rejected_state, "invalid state accepted");
  bool rejected_event = false;
  try {
    (void)decide(ready, static_cast<Event>(123));
  } catch (const std::invalid_argument&) {
    rejected_event = true;
  }
  require(rejected_event, "invalid event accepted");

  std::cout << "checked " << transitions_checked << " transitions and " << views_checked
            << " views, plus retry/open/uninstall and invalid-input cases\n";
}
