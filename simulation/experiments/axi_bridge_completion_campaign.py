#!/usr/bin/env python3
"""Phase 4 error-completion runs and fresh regression trees.

Does not delete simulation/results/v05_phase2 or simulation/results/v05_phase3.
The stream binary is invoked with a Phase 4 output directory so the Phase 3
summary stays the Phase 3 record.
"""

from __future__ import annotations

import json
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "simulation" / "results" / "v05_phase4"
REG = ROOT / "simulation" / "results" / "v05_phase4_regression"
ERROR = ROOT / "build" / "ucie_axi_bridge_completion_study"
STREAM = ROOT / "build" / "ucie_axi_bridge_record_codec_study"
TRANSPORT = ROOT / "build" / "ucie_axi_bridge_transport_study"


def run(cmd: list[str], env: dict | None = None) -> subprocess.CompletedProcess[str]:
    merged = os.environ.copy()
    if env:
        merged.update(env)
    return subprocess.run(cmd, cwd=ROOT, env=merged, text=True)


def main() -> int:
    if not ERROR.exists() or not STREAM.exists() or not TRANSPORT.exists():
        print("build ucie_axi_bridge_completion_study, ucie_axi_bridge_record_codec_study, and ucie_axi_bridge_transport_study first", file=sys.stderr)
        return 1
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "stream_rerun").mkdir(parents=True, exist_ok=True)
    REG.mkdir(parents=True, exist_ok=True)
    error = run([str(ERROR), "--out", str(OUT)])
    stream = run([str(STREAM), "--out", str(OUT / "stream_rerun")])
    transport = run([str(TRANSPORT)])
    ctest = run(["ctest", "--test-dir", "build", "--output-on-failure"])
    unit = run([sys.executable, "-m", "unittest", "discover", "-s", "simulation/tests"])
    tag = {"UCIE_OUT_TAG": "v05_phase4_regression"}
    fault = run([sys.executable, "-m", "simulation.experiments.fault_handling_campaign"], tag)
    axis = run([sys.executable, "-m", "simulation.experiments.axis_campaign"], tag)
    axi5 = run([sys.executable, "-m", "simulation.experiments.axi5_mm_p1_campaign"], tag)
    format56 = run(
        [sys.executable, "-m", "simulation.experiments.format56_campaign"],
        {"UCIE_FORMAT56_OUT": str(REG / "format56_extension")},
    )
    summary = {
        "error_tests": error.returncode,
        "stream_tests": stream.returncode,
        "phase2_transport_tests": transport.returncode,
        "ctest": ctest.returncode,
        "python_unittest": unit.returncode,
        "fault_handling": fault.returncode,
        "axis_p1": axis.returncode,
        "axi5_mm_p1": axi5.returncode,
        "format56": format56.returncode,
        "phase2_result_tree": "preserved",
        "phase3_result_tree": "preserved",
        "regression_tree": "simulation/results/v05_phase4_regression",
        "note": "Passing regressions are executable inventory. They do not close unverified V0.5 requirements.",
    }
    (OUT / "regression_summary.json").write_text(json.dumps(summary, indent=2) + "\n")
    print(json.dumps(summary, indent=2))
    return 0 if all(code == 0 for code in summary.values() if isinstance(code, int)) else 1


if __name__ == "__main__":
    raise SystemExit(main())
