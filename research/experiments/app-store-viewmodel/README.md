# App Store product-page view model

This experiment models one selected app in an App Store-style product page.
Its pure core turns app metadata, install state and UI or installer events into
a view and commands. It explores the [proposed CIC-oriented language](../../0004-cic-language-design.md);
it is not a production app or a complete LUCA compiler.

The [example LUCA source](example.luca) demonstrates inductive types with
payloads, a generic optional type, record-like single-constructor types,
pattern matching, an indexed proposition, explicit dependent proof terms and
named tests. The file is generated from a small experimental model rather than
compiled by a LUCA frontend. Its exhaustive cases and proof terms are verbose;
record syntax, pattern conveniences and proof automation would require further
language design. `Eq` and `refl` are the proposed equality prelude entries.

## Model and view

An `AppInfo` has an app identifier, a free/paid tag and a rating. A `Model`
holds this information and one install phase. `present` derives the data a UI
needs, without issuing commands:

| Phase | Button | Progress | Error visible |
| --- | --- | --- | --- |
| `Ready` | Install | Absent | No |
| `Downloading(p)` | Working | `p` | No |
| `Installed` | Open | Absent | No |
| `Failed` | Retry | Absent | Yes |

`Working` represents a disabled primary button. Progress is one of `P0`,
`P25`, `P50`, `P75`, and `P100`. The `Maybe(Progress)` in `View` distinguishes
an absent progress indicator from an actual zero-percent indicator. For this
experiment, UI strings and actual prices are represented only by tags; a
future UI adapter would resolve those tags to text and other platform data.
In the proposed LUCA syntax, the view is a single-constructor inductive:

```luca
inductive View : Type {
  MakeView(info: AppInfo, button: Button, progress: Maybe(Progress),
           show_error: Bool) : View;
}
```

`update` accepts an event and returns the next model plus a command. The
command is a *description* for an external runtime; it does not perform I/O.
The main transitions are:

| Input | Event | Next phase | Command |
| --- | --- | --- | --- |
| `Ready` or `Failed` | Primary pressed | `Downloading(P0)` | Start download |
| `Downloading(p)` | Progressed | `Downloading(next_progress(p))` | None |
| `Downloading(p)` | Download succeeded | `Installed` | None |
| `Downloading(p)` | Download failed | `Failed` | None |
| `Installed` | Primary pressed | `Installed` | Launch app |
| `Installed` | Uninstalled | `Ready` | None |

Other combinations leave the phase unchanged and issue no command. In
particular, pressing the primary button while downloading does nothing.
Progress saturates at `P100`; the model accepts a success event at any progress
point because the display steps do not represent actual downloaded bytes.

## A dependent permission and proofs

The example can express permission to open the app as an indexed proposition:

```luca
inductive OpenPermission : (state: Phase) -> Prop {
  CanOpenInstalled : OpenPermission(Installed);
}

fn authorized_launch(state: Phase, permission: OpenPermission(state)) -> Command =
  LaunchCommand;
```

The only constructor supplies permission for `Installed`. The installed
primary-button transition calls `authorized_launch(Installed,
CanOpenInstalled)`. The following proof term shows that a permission for a
downloading phase would imply `Void`, an inductive proposition with no
constructors:

```luca
theorem no_open_while_downloading(
    stage: Progress, permission: OpenPermission(Downloading(stage))) : Void =
  match permission as proof in OpenPermission(s) return permitted_is_installed(s) {
    CanOpenInstalled => Trivial;
  };
```

`permitted_is_installed` maps `Installed` to the inhabited proposition `Truth`
and every other phase to `Void`. The match's motive is therefore `Truth` in
the `CanOpenInstalled` branch, while it is `Void` for the theorem's input
index. This is elimination into `Prop`; the runtime function does not inspect
the proof. Rocq also rejects a direct attempt to use `CanOpenInstalled` as a
permission for `Downloading(P25)`.

The other checked properties concern the actual generated decision and view
definitions:

- `launch_policy`: `decide` emits a launch command exactly when the phase is
  `Installed` and the event is `PrimaryPressed`.
- `view_policy`: the derived button is `Open` exactly when the phase is
  `Installed`.
- `progress_advances`: a progress event in `Downloading(p)` advances according
  to the stated five-step, saturating progress function.
- `app_preserved`: `update` preserves all app metadata.

These are properties of this model. `OpenPermission` restricts calls to
`authorized_launch`; it does not globally prevent a caller from constructing
`LaunchCommand` directly. The `launch_policy` theorem covers the command
emitted by `decide`, not arbitrary external code.

## Reproduce

With Python 3, Rocq and a C++23 compiler on `PATH`, run in this directory:

```sh
CXX=clang++ ./run.sh
CXX=g++ ./run.sh
```

To inspect the generated files without running the checks:

```sh
python3 generate.py /tmp/luca-app-store-output
```

The generator emits `example.luca`, `generated.v`, and `generated.hpp` from a
single finite transition and view table. The checked-in LUCA example is a
snapshot of that output, and the script checks that it matches. The existing
grammar recognizer parses it, but does **not** resolve or typecheck it.

The Rocq and C++ emitters are experiment-specific templates. The generated
Rocq includes proof terms with the same case structure as the LUCA examples;
they are not translated from LUCA source. The C++ represents the eight possible
phases as an enum, including five download-progress states, and uses
`std::optional` for the view's progress. Its installed-button table entry
encodes the result of the permitted launch without a runtime proof argument;
there is no general proof-erasure pass. The mapping is unverified. The
[runtime test](runtime.cpp) has a separately written expected transition matrix
and view data. The [differential check](differential.py) separately evaluates
the generated Rocq and C++ results and compares all their fields using the
explicit encodings in [observe.v.inc](observe.v.inc).

On Rocq 9.3.1, Clang 23.1.6 and GCC 16.2.1, the script:

1. Checks five general properties and two example results without assumptions,
   rechecks the Rocq artifact, and rejects two invalid proofs.
2. Changes the shared installed-button transition to omit the launch command;
   Rocq rejects the launch-policy proof.
3. Checks 960 transitions and 192 views: all eight phases and five events
   across 24 metadata combinations. It also tests a failure/retry/open/uninstall
   sequence and rejects invalid state and event values. Separately, it compares
   all 1,152 corresponding Rocq and C++ observations.
4. Changes only the C++ launch transition. The Rocq artifact stays identical,
   while both the C++ tests and the differential comparison detect the error.

These checks do not prove the generator or emitted C++ correct. They demonstrate
agreement over every valid input in this finite model, subject to the observation
encodings and test harness, and show that failures on either path are observable
by the corresponding checks.

## Boundaries and next questions

The model has no request identifiers. After a failed download and a retry, a
late success event from the earlier attempt is indistinguishable from a success
for the new one. The model will accept it. This experiment assumes a serialized
installer that does not deliver stale events; the proofs do not establish that
assumption. A realistic next version should associate notifications and commands
with fresh request identities and prove that stale notifications are ignored.

There is also no app catalog, arbitrary text, money representation, actual
network or installer, cancellation, persistent state, concurrency, UI framework,
or handling of external command failure beyond the modeled events. Those need
semantics and contracts before the proof can support claims about a real app.
The compiler's Rocq translation, C++ representation, proof erasure, emitted
text and runtime remain part of the compiler-correctness obligation described
in the [language proposal](../../0004-cic-language-design.md#the-compilers-correctness-obligation).
