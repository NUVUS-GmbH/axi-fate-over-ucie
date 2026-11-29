#!/usr/bin/env python3
"""Fresh Phase 6 reproduction. Does not rewrite Phase 2–5 result trees."""

from __future__ import annotations

import json
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "simulation" / "results" / "v05_final"
REG = OUT / "regression"
BUILD = ROOT / "build"


def run(cmd: list[str], env: dict | None = None, cwd: Path | None = None) -> subprocess.CompletedProcess[str]:
    merged = os.environ.copy()
    if env:
        merged.update(env)
    return subprocess.run(cmd, cwd=cwd or ROOT, env=merged, text=True)


def captured(cmd: list[str]) -> subprocess.CompletedProcess[str]:
    return subprocess.run(cmd, cwd=ROOT, text=True, capture_output=True)


def main() -> int:
    OUT.mkdir(parents=True, exist_ok=True)
    REG.mkdir(parents=True, exist_ok=True)
    (OUT / "error_rerun").mkdir(parents=True, exist_ok=True)
    (OUT / "stream_rerun").mkdir(parents=True, exist_ok=True)
    (OUT / "systemc").mkdir(parents=True, exist_ok=True)

    configure = run(["cmake", "-S", ".", "-B", "build"])
    build = run(["cmake", "--build", "build", "-j"])
    if configure.returncode != 0 or build.returncode != 0:
        print("build failed", file=sys.stderr)
        return 1

    master = run([str(BUILD / "ucie_axi_bridge_manager_policy_study"), "--out", str(OUT)])
    review = run([str(BUILD / "ucie_axi_bridge_review_study"), "--out", str(OUT)])
    error = run([str(BUILD / "ucie_axi_bridge_completion_study"), "--out", str(OUT / "error_rerun")])
    stream = run([str(BUILD / "ucie_axi_bridge_record_codec_study"), "--out", str(OUT / "stream_rerun")])
    transport = run([str(BUILD / "ucie_axi_bridge_transport_study")])
    ctest = run(["ctest", "--test-dir", "build", "--output-on-failure"])
    unit = run([sys.executable, "-m", "unittest", "discover", "-s", "simulation/tests"])
    tag = {"UCIE_OUT_TAG": "v05_final"}
    fault = run([sys.executable, "-m", "simulation.experiments.fault_handling_campaign"], tag)
    axis = run([sys.executable, "-m", "simulation.experiments.axis_campaign"], tag)
    axi5 = run([sys.executable, "-m", "simulation.experiments.axi5_mm_p1_campaign"], tag)
    format56 = run(
        [sys.executable, "-m", "simulation.experiments.format56_campaign"],
        {"UCIE_FORMAT56_OUT": str(REG / "format56_extension")},
    )

    systemc = {}
    experiments = [
        "baseline_unknown",
        "precommit",
        "fate_label_collision",
        "blind_retry",
        "fh_diag_ack_loss_after_delivery",
        "fh_observer_history_compare",
    ]
    for name in experiments:
        dest = OUT / "systemc" / name
        proc = run(
            [
                str(BUILD / "ucie_sim"),
                "--config",
                "configs/automotive.yaml",
                "--experiment",
                name,
                "--seed",
                "1",
                "--output",
                str(dest),
            ]
        )
        systemc[name] = proc.returncode

    rev = captured(["git", "rev-parse", "HEAD"])
    status = captured(["git", "status", "--short"])
    summary = {
        "output": "simulation/results/v05_final",
        "git_head": (rev.stdout or "").strip(),
        "git_status_short": (status.stdout or "").splitlines(),
        "cmake_configure": configure.returncode,
        "cmake_build": build.returncode,
        "master_tests": master.returncode,
        "review_probes": review.returncode,
        "error_tests": error.returncode,
        "stream_tests": stream.returncode,
        "transport_tests": transport.returncode,
        "ctest": ctest.returncode,
        "python_unittest": unit.returncode,
        "fault_handling": fault.returncode,
        "axis_p1": axis.returncode,
        "axi5_mm_p1": axi5.returncode,
        "format56": format56.returncode,
        "systemc": systemc,
        "mst_integration_level": "discrete_only",
        "systemc_mst_integration": "not_integrated",
        "historical_phase_trees": "not rewritten",
        "compliance_claim": False,
    }
    (OUT / "campaign_summary.json").write_text(json.dumps(summary, indent=2) + "\n")
    (OUT / "commands.txt").write_text(
        "\n".join(
            [
                "cmake -S . -B build",
                "cmake --build build -j",
                "./build/ucie_axi_bridge_manager_policy_study --out simulation/results/v05_final",
                "./build/ucie_axi_bridge_review_study --out simulation/results/v05_final",
                "./build/ucie_axi_bridge_completion_study --out simulation/results/v05_final/error_rerun",
                "./build/ucie_axi_bridge_record_codec_study --out simulation/results/v05_final/stream_rerun",
                "./build/ucie_axi_bridge_transport_study",
                "ctest --test-dir build --output-on-failure",
                "python3 -m unittest discover -s simulation/tests",
                "UCIE_OUT_TAG=v05_final python3 -m simulation.experiments.fault_handling_campaign",
                "UCIE_OUT_TAG=v05_final python3 -m simulation.experiments.axis_campaign",
                "UCIE_OUT_TAG=v05_final python3 -m simulation.experiments.axi5_mm_p1_campaign",
                "UCIE_FORMAT56_OUT=simulation/results/v05_final/regression/format56_extension python3 -m simulation.experiments.format56_campaign",
                "ucie_sim selected experiments into simulation/results/v05_final/systemc/",
            ]
        )
        + "\n"
    )
    print(json.dumps(summary, indent=2))
    codes = [value for value in summary.values() if isinstance(value, int)]
    codes.extend(systemc.values())
    return 0 if all(code == 0 for code in codes) else 1


if __name__ == "__main__":
    raise SystemExit(main())
