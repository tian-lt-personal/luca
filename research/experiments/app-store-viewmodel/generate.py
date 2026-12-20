import sys
from pathlib import Path
from textwrap import indent

PROGRESS = ["P0", "P25", "P50", "P75", "P100"]
STATES = ["Ready", *(f"Downloading{p}" for p in PROGRESS), "Installed", "Failed"]
EVENTS = ["PrimaryPressed", "Progressed", "DownloadSucceeded", "DownloadFailed", "Uninstalled"]

TABLE = [[("DownloadingP0", "DownloadCommand")] + [("Ready", "NoCommand")] * 4]
for index, progress in enumerate(PROGRESS):
    state = f"Downloading{progress}"
    next_state = f"Downloading{PROGRESS[min(index + 1, len(PROGRESS) - 1)]}"
    TABLE.append([
        (state, "NoCommand"),
        (next_state, "NoCommand"),
        ("Installed", "NoCommand"),
        ("Failed", "NoCommand"),
        (state, "NoCommand"),
    ])
TABLE += [
    [("Installed", "LaunchCommand"), ("Installed", "NoCommand"),
     ("Installed", "NoCommand"), ("Installed", "NoCommand"), ("Ready", "NoCommand")],
    [("DownloadingP0", "DownloadCommand")] + [("Failed", "NoCommand")] * 4,
]

VIEWS = [
    ("InstallButton", None, False),
    *(("WorkingButton", p, False) for p in PROGRESS),
    ("OpenButton", None, False),
    ("RetryButton", None, True),
]


def phase(state, style):
    if state.startswith("Downloading"):
        p = state.removeprefix("Downloading")
        return f"Downloading({p})" if style == "luca" else f"(Downloading {p})"
    return state


def command(value, style):
    if value == "LaunchCommand":
        return "authorized_launch(Installed, CanOpenInstalled)" if style == "luca" else \
            "(authorized_launch Installed CanOpenInstalled)"
    return value


def luca_arm(pattern, body):
    return f"  {pattern} =>\n{indent(body, '    ')};"


def luca_match(expr, result, arms, binder=None):
    prefix = f"match {expr}" + (f" as {binder}" if binder else "")
    return f"{prefix} return {result} {{\n" + "\n".join(luca_arm(*arm) for arm in arms) + "\n}"


def luca_phase_match(result, render, motive=None):
    stage_result = motive("Downloading(q)") if motive else result
    stage_arms = [(p, render(index + 1)) for index, p in enumerate(PROGRESS)]
    stage_match = luca_match("stage", stage_result, stage_arms, "q" if motive else None)
    outer_result = motive("s") if motive else result
    arms = [("Ready", render(0)), ("Downloading(stage)", stage_match),
            ("Installed", render(6)), ("Failed", render(7))]
    return luca_match("state", outer_result, arms, "s" if motive else None)


def rocq_phase_match(render):
    branches = [f"  | {p} => {render(index + 1)}" for index, p in enumerate(PROGRESS)]
    inner = "match stage with\n" + "\n".join(branches) + "\n  end"
    return "match state with\n" + "\n".join([
        f"  | Ready => {render(0)}",
        f"  | Downloading stage => {inner}",
        f"  | Installed => {render(6)}",
        f"  | Failed => {render(7)}",
    ]) + "\n  end"


def rocq_dependent_match(expr, binder, motive, arms):
    branches = "\n".join(f"  | {pattern} => {body}" for pattern, body in arms)
    return f"match {expr} as {binder} return {motive} with\n{branches}\n  end"


def rocq_phase_proof(motive, render):
    stage_arms = [(p, render(index + 1)) for index, p in enumerate(PROGRESS)]
    stage_match = rocq_dependent_match("stage", "q", motive("(Downloading q)"), stage_arms)
    arms = [("Ready", render(0)), ("Downloading stage", stage_match),
            ("Installed", render(6)), ("Failed", render(7))]
    return rocq_dependent_match("state", "s", motive("s"), arms)


def luca_prelude():
    return """inductive Bool : Type { BFalse : Bool; BTrue : Bool; }
inductive Maybe(A: Type) : Type {
  Absent : Maybe(A);
  Present(value: A) : Maybe(A);
}
inductive AppId : Type { Notes : AppId; Sketch : AppId; }
inductive Price : Type { Free : Price; Paid : Price; }
inductive Rating : Type {
  Unrated : Rating; One : Rating; Two : Rating; Three : Rating;
  Four : Rating; Five : Rating;
}
inductive AppInfo : Type {
  MakeAppInfo(id: AppId, price: Price, rating: Rating) : AppInfo;
}
inductive Progress : Type { P0 : Progress; P25 : Progress; P50 : Progress; P75 : Progress; P100 : Progress; }
inductive Phase : Type {
  Ready : Phase; Downloading(progress: Progress) : Phase; Installed : Phase; Failed : Phase;
}
inductive Event : Type {
  PrimaryPressed : Event; Progressed : Event; DownloadSucceeded : Event;
  DownloadFailed : Event; Uninstalled : Event;
}
inductive Button : Type {
  InstallButton : Button; WorkingButton : Button; OpenButton : Button; RetryButton : Button;
}
inductive Command : Type { NoCommand : Command; DownloadCommand : Command; LaunchCommand : Command; }
inductive OpenPermission : (state: Phase) -> Prop { CanOpenInstalled : OpenPermission(Installed); }
inductive Truth : Prop { Trivial : Truth; }
inductive Void : Prop {}
inductive Model : Type { MakeModel(info: AppInfo, state: Phase) : Model; }
inductive Step : Type { MakeStep(next: Phase, command: Command) : Step; }
inductive Outcome : Type { MakeOutcome(model: Model, command: Command) : Outcome; }
inductive View : Type {
  MakeView(info: AppInfo, button: Button, progress: Maybe(Progress), show_error: Bool) : View;
}

fn authorized_launch(state: Phase, permission: OpenPermission(state)) -> Command = LaunchCommand;

fn step_phase(step: Step) -> Phase =
  match step return Phase { MakeStep(next, command) => next; };
fn step_command(step: Step) -> Command =
  match step return Command { MakeStep(next, command) => command; };
fn model_info(model: Model) -> AppInfo =
  match model return AppInfo { MakeModel(info, state) => info; };
fn outcome_model(outcome: Outcome) -> Model =
  match outcome return Model { MakeOutcome(model, command) => model; };
fn view_button(view: View) -> Button =
  match view return Button { MakeView(info, button, progress, show_error) => button; };
fn is_launch(command: Command) -> Bool =
  match command return Bool {
    NoCommand => BFalse; DownloadCommand => BFalse; LaunchCommand => BTrue;
  };
fn is_open(button: Button) -> Bool =
  match button return Bool {
    InstallButton => BFalse; WorkingButton => BFalse; OpenButton => BTrue; RetryButton => BFalse;
  };
fn is_installed(state: Phase) -> Bool =
  match state return Bool {
    Ready => BFalse; Downloading(stage) => BFalse; Installed => BTrue; Failed => BFalse;
  };
fn expected_launch(state: Phase, event: Event) -> Bool =
  match event return Bool {
    PrimaryPressed => is_installed(state); Progressed => BFalse; DownloadSucceeded => BFalse;
    DownloadFailed => BFalse; Uninstalled => BFalse;
  };
fn next_progress(stage: Progress) -> Progress =
  match stage return Progress {
    P0 => P25; P25 => P50; P50 => P75; P75 => P100; P100 => P100;
  };
fn permitted_is_installed(state: Phase) -> Prop =
  match state return Prop {
    Ready => Void; Downloading(stage) => Void; Installed => Truth; Failed => Void;
  };
"""


def luca_source():
    def step_at(i):
        arms = []
        for event, (next_state, cmd) in zip(EVENTS, TABLE[i], strict=True):
            arms.append((event, f"MakeStep({phase(next_state, 'luca')}, {command(cmd, 'luca')})"))
        return luca_match("event", "Step", arms)

    def view_at(i):
        button, progress, error = VIEWS[i]
        maybe = f"Present(Progress, {progress})" if progress else "Absent(Progress)"
        return f"MakeView(info, {button}, {maybe}, {'BTrue' if error else 'BFalse'})"

    launch_motive = lambda s, e: (
        f"Eq(Bool, is_launch(step_command(decide({s}, {e}))), expected_launch({s}, {e}))"
    )

    def launch_proof_at(i):
        s = phase(STATES[i], "luca")
        arms = [(event, f"refl(Bool, {'BTrue' if STATES[i] == 'Installed' and event == 'PrimaryPressed' else 'BFalse'})")
                for event in EVENTS]
        return luca_match("event", launch_motive(s, "e"), arms, "e")

    view_motive = lambda s: (
        f"Eq(Bool, is_open(view_button(present(MakeModel(info, {s})))), is_installed({s}))"
    )
    view_proof_at = lambda i: f"refl(Bool, {'BTrue' if STATES[i] == 'Installed' else 'BFalse'})"
    progress_motive = lambda p: (
        f"Eq(Phase, step_phase(decide(Downloading({p}), Progressed)), Downloading(next_progress({p})))"
    )
    progress_arms = [(p, f"refl(Phase, Downloading({PROGRESS[min(i + 1, len(PROGRESS) - 1)]}))")
                     for i, p in enumerate(PROGRESS)]

    return luca_prelude() + "\n" + "\n\n".join([
        "fn decide(state: Phase, event: Event) -> Step =\n" + indent(luca_phase_match("Step", step_at), "  ") + ";",
        "fn present(model: Model) -> View =\n  match model return View {\n    MakeModel(info, state) =>\n" +
        indent(luca_phase_match("View", view_at), "      ") + ";\n  };",
        """fn update(model: Model, event: Event) -> Outcome =
  match model return Outcome {
    MakeModel(info, state) =>
      let step: Step = decide(state, event) in
        MakeOutcome(MakeModel(info, step_phase(step)), step_command(step));
  };""",
        "theorem launch_policy(state: Phase, event: Event)\n  : " + launch_motive("state", "event") + " =\n" +
        indent(luca_phase_match(None, launch_proof_at, lambda s: launch_motive(s, "event")), "  ") + ";",
        "theorem view_policy(info: AppInfo, state: Phase)\n  : " + view_motive("state") + " =\n" +
        indent(luca_phase_match(None, view_proof_at, view_motive), "  ") + ";",
        "theorem progress_advances(stage: Progress)\n  : " + progress_motive("stage") + " =\n" +
        indent(luca_match("stage", progress_motive("q"), progress_arms, "q"), "  ") + ";",
        """theorem no_open_while_downloading(stage: Progress, permission: OpenPermission(Downloading(stage))) : Void =
  match permission as proof in OpenPermission(s) return permitted_is_installed(s) {
    CanOpenInstalled => Trivial;
  };""",
        """theorem app_preserved(info: AppInfo, state: Phase, event: Event)
  : Eq(AppInfo, model_info(outcome_model(update(MakeModel(info, state), event))), info) =
  refl(AppInfo, info);""",
        """test installed_opens = is_launch(step_command(decide(Installed, PrimaryPressed)));
test installing_does_not_open =
  match is_open(view_button(present(MakeModel(MakeAppInfo(Notes, Free, Four), Downloading(P25))))) return Bool {
    BFalse => BTrue;
    BTrue => BFalse;
  };""",
    ]) + "\n"


def rocq_prelude():
    return """Set Universe Polymorphism.
Inductive Bool : Type := BFalse | BTrue.
Polymorphic Inductive Maybe (A : Type) : Type := Absent : Maybe A | Present : A -> Maybe A.
Inductive AppId : Type := Notes | Sketch.
Inductive Price : Type := Free | Paid.
Inductive Rating : Type := Unrated | One | Two | Three | Four | Five.
Inductive AppInfo : Type := MakeAppInfo : AppId -> Price -> Rating -> AppInfo.
Inductive Progress : Type := P0 | P25 | P50 | P75 | P100.
Inductive Phase : Type := Ready | Downloading : Progress -> Phase | Installed | Failed.
Inductive Event : Type := PrimaryPressed | Progressed | DownloadSucceeded | DownloadFailed | Uninstalled.
Inductive Button : Type := InstallButton | WorkingButton | OpenButton | RetryButton.
Inductive Command : Type := NoCommand | DownloadCommand | LaunchCommand.
Inductive OpenPermission : Phase -> Prop := CanOpenInstalled : OpenPermission Installed.
Inductive Truth : Prop := Trivial.
Inductive Void : Prop := .
Inductive Model : Type := MakeModel : AppInfo -> Phase -> Model.
Inductive Step : Type := MakeStep : Phase -> Command -> Step.
Inductive Outcome : Type := MakeOutcome : Model -> Command -> Outcome.
Inductive View : Type := MakeView : AppInfo -> Button -> Maybe Progress -> Bool -> View.

Definition authorized_launch (state : Phase) (permission : OpenPermission state) : Command := LaunchCommand.
Definition step_phase (step : Step) : Phase := match step with MakeStep next _ => next end.
Definition step_command (step : Step) : Command := match step with MakeStep _ command => command end.
Definition model_info (model : Model) : AppInfo := match model with MakeModel info _ => info end.
Definition outcome_model (outcome : Outcome) : Model := match outcome with MakeOutcome model _ => model end.
Definition view_button (view : View) : Button := match view with MakeView _ button _ _ => button end.
Definition is_launch (command : Command) : Bool := match command with LaunchCommand => BTrue | _ => BFalse end.
Definition is_open (button : Button) : Bool := match button with OpenButton => BTrue | _ => BFalse end.
Definition is_installed (state : Phase) : Bool := match state with Installed => BTrue | _ => BFalse end.
Definition expected_launch (state : Phase) (event : Event) : Bool :=
  match event with PrimaryPressed => is_installed state | _ => BFalse end.
Definition next_progress (stage : Progress) : Progress :=
  match stage with P0 => P25 | P25 => P50 | P50 => P75 | P75 => P100 | P100 => P100 end.
Definition permitted_is_installed (state : Phase) : Prop :=
  match state with Installed => Truth | _ => Void end.
"""


def rocq_source():
    def step_at(i):
        arms = [f"    | {event} => MakeStep {phase(next_state, 'rocq')} {command(cmd, 'rocq')}"
                for event, (next_state, cmd) in zip(EVENTS, TABLE[i], strict=True)]
        return "match event with\n" + "\n".join(arms) + "\n    end"

    def view_at(i):
        button, progress, error = VIEWS[i]
        maybe = f"(Present Progress {progress})" if progress else "(Absent Progress)"
        return f"MakeView info {button} {maybe} {'BTrue' if error else 'BFalse'}"

    launch_motive = lambda s, e: (
        f"is_launch (step_command (decide {s} {e})) = expected_launch {s} {e}"
    )

    def launch_proof_at(i):
        s = phase(STATES[i], "rocq")
        arms = [(event, f"@eq_refl Bool {'BTrue' if STATES[i] == 'Installed' and event == 'PrimaryPressed' else 'BFalse'}")
                for event in EVENTS]
        return rocq_dependent_match("event", "e", launch_motive(s, "e"), arms)

    view_motive = lambda s: (
        f"is_open (view_button (present (MakeModel info {s}))) = is_installed {s}"
    )
    view_proof_at = lambda i: f"@eq_refl Bool {'BTrue' if STATES[i] == 'Installed' else 'BFalse'}"
    progress_motive = lambda p: (
        f"step_phase (decide (Downloading {p}) Progressed) = Downloading (next_progress {p})"
    )
    progress_arms = [(p, f"@eq_refl Phase (Downloading {PROGRESS[min(i + 1, len(PROGRESS) - 1)]})")
                     for i, p in enumerate(PROGRESS)]
    generated_proofs = "\n\n".join([
        "Definition launch_policy (state : Phase) (event : Event) :\n  " + launch_motive("state", "event") +
        " :=\n  " + rocq_phase_proof(lambda s: launch_motive(s, "event"), launch_proof_at) + ".",
        "Definition view_policy (info : AppInfo) (state : Phase) :\n  " + view_motive("state") +
        " :=\n  " + rocq_phase_proof(view_motive, view_proof_at) + ".",
        "Definition progress_advances (stage : Progress) :\n  " + progress_motive("stage") +
        " :=\n  " + rocq_dependent_match("stage", "q", progress_motive("q"), progress_arms) + ".",
        """Definition no_open_while_downloading (stage : Progress)
  (permission : OpenPermission (Downloading stage)) : Void :=
  match permission in OpenPermission s return permitted_is_installed s with
  | CanOpenInstalled => Trivial
  end.""",
        """Definition app_preserved (info : AppInfo) (state : Phase) (event : Event) :
  model_info (outcome_model (update (MakeModel info state) event)) = info := @eq_refl AppInfo info.""",
    ])
    proofs = (Path(__file__).parent / "proofs.v.inc").read_text(encoding="utf-8")
    return rocq_prelude() + "\n" + "\n\n".join([
        "Definition decide (state : Phase) (event : Event) : Step :=\n  " + rocq_phase_match(step_at) + ".",
        "Definition present (model : Model) : View :=\n  match model with MakeModel info state =>\n  " +
        rocq_phase_match(view_at) + "\n  end.",
        """Definition update (model : Model) (event : Event) : Outcome :=
  match model with
  | MakeModel info state =>
      let step := decide state event in
      MakeOutcome (MakeModel info (step_phase step)) (step_command step)
  end.""",
        generated_proofs,
        proofs,
    ]) + "\n"


def cpp_source():
    enum = lambda name, values: f"enum class {name} {{ " + ", ".join(values) + " };"
    enums = "\n".join([
        enum("AppId", ["Notes", "Sketch"]),
        enum("Price", ["Free", "Paid"]),
        enum("Rating", ["Unrated", "One", "Two", "Three", "Four", "Five"]),
        enum("Progress", PROGRESS),
        enum("State", STATES),
        enum("Event", EVENTS),
        enum("Button", ["InstallButton", "WorkingButton", "OpenButton", "RetryButton"]),
        enum("Command", ["NoCommand", "DownloadCommand", "LaunchCommand"]),
    ])
    table = []
    for row in TABLE:
        entries = ", ".join(f"Step{{State::{state}, Command::{cmd}}}" for state, cmd in row)
        table.append("  std::array<Step, 5>{" + entries + "}")
    views = []
    for button, progress, error in VIEWS:
        p = f"std::optional{{Progress::{progress}}}" if progress else "std::nullopt"
        views.append(f"  ViewData{{Button::{button}, {p}, {'true' if error else 'false'}}}")

    return """#pragma once
#include <array>
#include <cstddef>
#include <optional>
#include <stdexcept>

namespace app_store {
""" + enums + """

struct AppInfo {
  AppId id;
  Price price;
  Rating rating;
  bool operator==(const AppInfo&) const = default;
};
struct Model {
  AppInfo info;
  State state;
  bool operator==(const Model&) const = default;
};
struct Step {
  State next;
  Command command;
  bool operator==(const Step&) const = default;
};
struct Outcome {
  Model model;
  Command command;
  bool operator==(const Outcome&) const = default;
};
struct ViewData {
  Button button;
  std::optional<Progress> progress;
  bool show_error;
  bool operator==(const ViewData&) const = default;
};
struct View {
  AppInfo info;
  ViewData data;
  bool operator==(const View&) const = default;
};

inline constexpr std::array<std::array<Step, 5>, 8> transitions{
""" + ",\n".join(table) + "\n};\n\ninline constexpr std::array<ViewData, 8> views{\n" + ",\n".join(views) + """
};

inline Step decide(State state, Event event) {
  const auto s = static_cast<std::size_t>(state);
  const auto e = static_cast<std::size_t>(event);
  if (s >= transitions.size() || e >= transitions[0].size())
    throw std::invalid_argument("invalid state or event");
  return transitions[s][e];
}

inline Outcome update(Model model, Event event) {
  const auto step = decide(model.state, event);
  return {{model.info, step.next}, step.command};
}

inline View present(Model model) {
  const auto s = static_cast<std::size_t>(model.state);
  if (s >= views.size()) throw std::invalid_argument("invalid state");
  return {model.info, views[s]};
}
}
"""


def main():
    output = Path(sys.argv[1])
    mode = sys.argv[2] if len(sys.argv) > 2 else ""
    if mode == "--bad-core":
        TABLE[STATES.index("Installed")][EVENTS.index("PrimaryPressed")] = ("Installed", "NoCommand")
    elif mode not in {"", "--bad-cpp"}:
        raise ValueError(f"unknown experiment mode: {mode}")
    output.mkdir(parents=True, exist_ok=True)
    (output / "example.luca").write_text(luca_source(), encoding="utf-8")
    (output / "generated.v").write_text(rocq_source(), encoding="utf-8")
    cpp = cpp_source()
    if mode == "--bad-cpp":
        before = "State::Installed, Command::LaunchCommand"
        after = "State::Installed, Command::NoCommand"
        if cpp.count(before) != 1:
            raise ValueError("C++ mutation did not apply exactly once")
        cpp = cpp.replace(before, after)
    (output / "generated.hpp").write_text(cpp, encoding="utf-8")


if __name__ == "__main__":
    main()
