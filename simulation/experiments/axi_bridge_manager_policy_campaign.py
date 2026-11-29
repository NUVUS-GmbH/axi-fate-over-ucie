#!/usr/bin/env python3
"""Phase 5 discrete-master runs and fresh regression trees.

The MST evidence is ucie_axi_bridge_manager_policy_study. The other commands rerun existing
executables in a fresh directory. They are not MST policy evidence.
Phase 2, Phase 3, and Phase 4 result trees are not rewritten.
"""

from __future__ import annotations

import json
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "simulation" / "results" / "v05_phase5"
REG = ROOT / "simulation" / "results" / "v05_phase5_regression"
MASTER = ROOT / "build" / "ucie_axi_bridge_manager_policy_study"
ERROR = ROOT / "build" / "ucie_axi_bridge_completion_study"
STREAM = ROOT / "build" / "ucie_axi_bridge_record_codec_study"
TRANSPORT = ROOT / "build" / "ucie_axi_bridge_transport_study"


def run(cmd: list[str], env: dict | None = None) -> subprocess.CompletedProcess[str]:
    merged = os.environ.copy()
    if env:
        merged.update(env)
    return subprocess.run(cmd, cwd=ROOT, env=merged, text=True)


def main() -> int:
    needed = [MASTER, ERROR, STREAM, TRANSPORT]
    if any(not path.exists() for path in needed):
        print("build the AXI bridge study binaries first", file=sys.stderr)
        return 1
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "stream_rerun").mkdir(parents=True, exist_ok=True)
    (OUT / "error_rerun").mkdir(parents=True, exist_ok=True)
    REG.mkdir(parents=True, exist_ok=True)
    master = run([str(MASTER), "--out", str(OUT)])
    error = run([str(ERROR), "--out", str(OUT / "error_rerun")])
    stream = run([str(STREAM), "--out", str(OUT / "stream_rerun")])
    transport = run([str(TRANSPORT)])
    ctest = run(["ctest", "--test-dir", "build", "--output-on-failure"])
    unit = run([sys.executable, "-m", "unittest", "discover", "-s", "simulation/tests"])
    tag = {"UCIE_OUT_TAG": "v05_phase5_regression"}
    fault = run([sys.executable, "-m", "simulation.experiments.fault_handling_campaign"], tag)
    axis = run([sys.executable, "-m", "simulation.experiments.axis_campaign"], tag)
    axi5 = run([sys.executable, "-m", "simulation.experiments.axi5_mm_p1_campaign"], tag)
    format56 = run(
        [sys.executable, "-m", "simulation.experiments.format56_campaign"],
        {"UCIE_FORMAT56_OUT": str(REG / "format56_extension")},
    )
    summary = {
        "mst_evidence": "simulation/results/v05_phase5/summary.json",
        "mst_model_path": "discrete_bridge_v05",
        "mst_integration_level": "discrete_only",
        "systemc_mst_integration": "not_integrated",
        "blind_retry_profile": "separate_not_mst_evidence",
        "axi5_mm_p1_profile": "separate_not_mst_evidence",
        "master_tests": master.returncode,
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
        "phase4_result_tree": "preserved",
        "regression_tree": "simulation/results/v05_phase5_regression",
        "regression_role": "exit status of existing executables; not Phase 5 MST evidence",
        "compliance_claim": False,
        "note": "Passing regressions show that those executables still meet their own assertions.",
    }
    (OUT / "regression_summary.json").write_text(json.dumps(summary, indent=2) + "\n")
    print(json.dumps(summary, indent=2))
    return 0 if all(code == 0 for code in summary.values() if isinstance(code, int)) else 1


if __name__ == "__main__":
    raise SystemExit(main())
