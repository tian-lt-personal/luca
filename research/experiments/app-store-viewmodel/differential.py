import re
import subprocess
import sys
from pathlib import Path

IDS = ["Notes", "Sketch"]
PRICES = ["Free", "Paid"]
RATINGS = ["Unrated", "One", "Two", "Three", "Four", "Five"]
STATES = ["Ready", "(Downloading P0)", "(Downloading P25)", "(Downloading P50)",
          "(Downloading P75)", "(Downloading P100)", "Installed", "Failed"]
EVENTS = ["PrimaryPressed", "Progressed", "DownloadSucceeded", "DownloadFailed", "Uninstalled"]


def run(command, cwd):
    result = subprocess.run(command, cwd=cwd, capture_output=True, text=True)
    if result.returncode:
        sys.stderr.write(result.stderr)
        raise SystemExit(f"command failed: {command[0]}")
    return result.stdout


def main():
    scratch = Path(sys.argv[1]).resolve()
    native = Path(sys.argv[2]).resolve()
    source = ["Require Import generated.", "Set Printing Width 1000.",
              (Path(__file__).parent / "observe.v.inc").read_text(encoding="utf-8")]
    cases = []
    for app_id in IDS:
        for price in PRICES:
            for rating in RATINGS:
                for state in STATES:
                    for event in EVENTS:
                        model = f"(MakeModel (MakeAppInfo {app_id} {price} {rating}) {state})"
                        source.append(f"Eval cbv in (observe_outcome (update {model} {event})).")
                        cases.append(f"update({app_id}, {price}, {rating}, {state}, {event})")
    for app_id in IDS:
        for price in PRICES:
            for rating in RATINGS:
                for state in STATES:
                    model = f"(MakeModel (MakeAppInfo {app_id} {price} {rating}) {state})"
                    source.append(f"Eval cbv in (observe_view (present {model})).")
                    cases.append(f"present({app_id}, {price}, {rating}, {state})")
    (scratch / "observations.v").write_text("\n".join(source) + "\n", encoding="utf-8")
    rocq_output = run(["rocq", "compile", "-q", "observations.v"], scratch)
    rocq_values = [tuple(map(int, re.findall(r"\d+", value)))
                   for value in re.findall(r"^\s*=\s*(.+)$", rocq_output, re.MULTILINE)]
    native_values = [tuple(map(int, line.split())) for line in run([str(native), "--observe"], scratch).splitlines()]
    if len(rocq_values) != len(cases) or len(native_values) != len(cases):
        raise SystemExit(f"observation count mismatch: Rocq={len(rocq_values)} C++={len(native_values)}")
    for case, rocq_value, native_value in zip(cases, rocq_values, native_values, strict=True):
        if rocq_value != native_value:
            raise SystemExit(f"Rocq/C++ mismatch for {case}: {rocq_value} != {native_value}")
    print(f"Rocq and C++ agree on {len(cases)} finite observations")


if __name__ == "__main__":
    main()
