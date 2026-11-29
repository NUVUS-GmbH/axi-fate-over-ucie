#!/usr/bin/env python3.12
"""Phase 4 review scenarios. Does not write simulation/results/oca_integration_phase4/.

The pin is tenstorrent/tt-oca-harness-aou at
701208f6d66b265f5bfae185c542e22a4d449ed7.
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path

PIN = "701208f6d66b265f5bfae185c542e22a4d449ed7"
SCENARIOS = ["r_edge", "r_delay", "r_ar", "r_rheld", "r_rpart", "r_keep", "r_uni"]


def git(root: Path, *args: str) -> str:
    p = subprocess.run(["git", "-C", str(root), *args], check=True, text=True, capture_output=True)
    return p.stdout.strip()


def main() -> None:
    here = Path(__file__).resolve()
    workspace = here.parents[2]
    parser = argparse.ArgumentParser()
    parser.add_argument("--aou-root", default=os.environ.get("AOU_ROOT", "/tmp/tt-oca-harness-aou"))
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--scn", action="append", default=[])
    parser.add_argument("--binary", default="")
    args = parser.parse_args()
    aou = Path(args.aou_root)
    head = git(aou, "rev-parse", "HEAD")
    if head != PIN:
        sys.exit(f"HEAD {head} is not {PIN}")
    if git(aou, "status", "--porcelain", "--untracked-files=no"):
        sys.exit("the AoU checkout has tracked changes")
    print(f"AoU HEAD {head}")
    names = args.scn or SCENARIOS
    out = workspace / "simulation/results/oca_integration_phase4_review"
    logs = out / "logs"
    logs.mkdir(parents=True, exist_ok=True)
    if args.binary:
        binary = Path(args.binary)
    else:
        obj = out / "obj"
        obj.mkdir(parents=True, exist_ok=True)
        checker = aou / "hw/ip/aou/dv/uvm/env/checker"
        cmd = [
            "verilator", "--binary", "--timing", "-Wno-fatal", "-Wno-WIDTH",
            "-Wno-WIDTHEXPAND", "-Wno-WIDTHTRUNC", "-Wno-TIMESCALEMOD",
            "--top-module", "tb_aou_pair", "-j", str(args.jobs), "--output-groups", "16",
            "-CFLAGS", "-DVM_TIMING=1", "--Mdir", str(obj),
            "+incdir+" + str(workspace / "simulation/oca_integration/phase3/tb"),
            "-f", str(aou / "RTL/filelist.f"),
            str(checker / "aou_fdi_wire_pkg.sv"),
            str(checker / "aou_fdi_checker_pkg.sv"),
            str(checker / "AOU_FDI_CHECKER.sv"),
            str(workspace / "simulation/oca_integration/phase3/rtl/oca_fdi_wire.sv"),
            str(workspace / "simulation/oca_integration/phase3/tb/oca_pair_mem.sv"),
            str(workspace / "simulation/oca_integration/phase3/tb/tb_aou_pair.sv"),
        ]
        env = os.environ.copy()
        env["AOU_CORE_HOME"] = str(aou)
        subprocess.run(cmd, cwd=workspace, env=env, check=True)
        binary = obj / "Vtb_aou_pair"
    missing = 0
    for name in names:
        print(f"run {name}", flush=True)
        with (logs / f"{name}.log").open("w") as fh:
            subprocess.run([str(binary), f"+scn={name}"], cwd=workspace, stdout=fh, stderr=subprocess.STDOUT, check=False)
        text = (logs / f"{name}.log").read_text()
        if "REV_SUM" not in text or "PRECONDITION FAIL" in text:
            missing += 1
    print(f"logs {logs}")
    if missing:
        sys.exit(f"{missing} review logs have no REV_SUM or missed a precondition")


if __name__ == "__main__":
    main()
