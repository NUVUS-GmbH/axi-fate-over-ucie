#!/usr/bin/env python3.12
"""Run the Phase 4 reset/recovery scenarios on the Phase 3 pair bench.

The RTL pin is tenstorrent/tt-oca-harness-aou at
701208f6d66b265f5bfae185c542e22a4d449ed7. The transport remains
oca_fdi_wire_v1. A RECORDED verdict is an observation of the documented
sequence or of a labeled violation. It is not UCIe conformance, CRC,
replay, or mainband retry.

  python3.12 simulation/experiments/oca_phase4_reset.py --check
  python3.12 simulation/experiments/oca_phase4_reset.py
  python3.12 simulation/experiments/oca_phase4_reset.py --scn a_b_held
"""

from __future__ import annotations

import argparse
import csv
import os
import subprocess
import sys
from pathlib import Path

PIN = "701208f6d66b265f5bfae185c542e22a4d449ed7"
FORBIDDEN = "080724cadbed25fccf24a61ed893d40d7d6ab97c"
SCENARIOS = [
    "a_before_req",
    "a_mid_w",
    "a_queued",
    "a_wire",
    "a_after_exec",
    "a_b_held",
    "a_early",
    "a_stale",
    "a_linkerror",
    "a_retrain",
    "a_core_rst",
    "b_keep_b",
    "b_uni",
]


def git(root: Path, *args: str) -> str:
    p = subprocess.run(["git", "-C", str(root), *args], check=True, text=True, capture_output=True)
    return p.stdout.strip()


def check_tree(root: Path) -> None:
    if not (root / "RTL" / "filelist.f").is_file():
        sys.exit(f"{root} has no RTL/filelist.f")
    head = git(root, "rev-parse", "HEAD")
    if head == FORBIDDEN:
        sys.exit("HEAD is 080724c. Phase 4 uses the standalone pin, not the harness snapshot.")
    if head != PIN:
        sys.exit(f"HEAD {head} is not {PIN}")
    dirty = git(root, "status", "--porcelain", "--untracked-files=no")
    if dirty:
        sys.exit("the AoU checkout has tracked changes.\n" + dirty)
    print(f"AoU HEAD {head}")


def verilator_cmd(workspace: Path, aou: Path, obj: Path, jobs: int) -> list[str]:
    checker = aou / "hw/ip/aou/dv/uvm/env/checker"
    return [
        "verilator",
        "--binary",
        "--timing",
        "-Wno-fatal",
        "-Wno-WIDTH",
        "-Wno-WIDTHEXPAND",
        "-Wno-WIDTHTRUNC",
        "-Wno-TIMESCALEMOD",
        "--top-module",
        "tb_aou_pair",
        "-j",
        str(jobs),
        "--output-groups",
        "16",
        "-CFLAGS",
        "-DVM_TIMING=1",
        "--Mdir",
        str(obj),
        "+incdir+" + str(workspace / "simulation/oca_integration/phase3/tb"),
        "-f",
        str(aou / "RTL" / "filelist.f"),
        str(checker / "aou_fdi_wire_pkg.sv"),
        str(checker / "aou_fdi_checker_pkg.sv"),
        str(checker / "AOU_FDI_CHECKER.sv"),
        str(workspace / "simulation/oca_integration/phase3/rtl/oca_fdi_wire.sv"),
        str(workspace / "simulation/oca_integration/phase3/tb/oca_pair_mem.sv"),
        str(workspace / "simulation/oca_integration/phase3/tb/tb_aou_pair.sv"),
    ]


def parse_sum(text: str) -> dict[str, str]:
    out: dict[str, str] = {}
    for line in text.splitlines():
        if line.startswith("RST_SUM "):
            for tok in line.split()[1:]:
                if "=" in tok:
                    k, v = tok.split("=", 1)
                    out[k] = v
        elif line.startswith("RST_DONE"):
            out["done"] = "1"
        elif "timeout" in line and "PRECONDITION" not in line and "OBS" not in line:
            out.setdefault("timeout", "1")
    if "done" not in out:
        out["done"] = "0"
    return out


def write_table(log_dir: Path, out_dir: Path, names: list[str]) -> int:
    rows = []
    fails = 0
    for name in names:
        log = log_dir / f"{name}.log"
        text = log.read_text() if log.is_file() else ""
        fields = parse_sum(text)
        if fields.get("done") != "1" or fields.get("pre") == "fail":
            fails += 1
        rows.append((name, fields))
    header = [
        "scenario", "done", "class", "contract", "seq", "pre", "progress", "verdict",
        "chk0", "chk1", "pulse_hs0", "pulse_hs1", "old_b0", "old_b1", "new_b0", "new_b1",
        "late0", "late1", "discard_w0", "discard_w1", "mgr_b0", "mgr_b1", "mem_b0", "mem_b1",
    ]
    with (out_dir / "reset_summary.csv").open("w", newline="") as fh:
        writer = csv.writer(fh)
        writer.writerow(header)
        for name, fields in rows:
            def pair(key: str) -> tuple[str, str]:
                raw = fields.get(key, "")
                parts = raw.split("/") if raw else ["", ""]
                if len(parts) == 1:
                    return parts[0], ""
                return parts[0], parts[1]

            chk = pair("chk")
            pulse = pair("pulse_hs")
            old_b = pair("old_b")
            new_b = pair("new_b")
            late = pair("late")
            discard = pair("discard_w")
            mgr = pair("mgr_b")
            mem = pair("mem_b")
            writer.writerow([
                name, fields.get("done", ""), fields.get("class", ""), fields.get("contract", ""),
                fields.get("seq", ""), fields.get("pre", ""), fields.get("progress", ""),
                fields.get("verdict", ""), chk[0], chk[1], pulse[0], pulse[1],
                old_b[0], old_b[1], new_b[0], new_b[1], late[0], late[1],
                discard[0], discard[1], mgr[0], mgr[1], mem[0], mem[1],
            ])
    return fails


def main() -> None:
    here = Path(__file__).resolve()
    workspace = here.parents[2]
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--aou-root", default=os.environ.get("AOU_ROOT", "/tmp/tt-oca-harness-aou"))
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--scn", action="append", default=[])
    parser.add_argument("--binary", default="", help="existing Vtb_aou_pair; skip the build")
    parser.add_argument("--summarize", action="store_true")
    args = parser.parse_args()
    aou = Path(args.aou_root)
    out = workspace / "simulation/results/oca_integration_phase4"
    logs = out / "logs"
    names = args.scn or SCENARIOS
    unknown = [n for n in names if n not in SCENARIOS]
    if unknown:
        sys.exit(f"unknown scenario {unknown}")
    if args.check:
        check_tree(aou)
        print("scenarios:", " ".join(names))
        return
    logs.mkdir(parents=True, exist_ok=True)
    out.mkdir(parents=True, exist_ok=True)
    if not args.summarize:
        check_tree(aou)
        if args.binary:
            binary = Path(args.binary)
        else:
            obj = out / "obj"
            obj.mkdir(parents=True, exist_ok=True)
            env = os.environ.copy()
            env["AOU_CORE_HOME"] = str(aou)
            cmd = verilator_cmd(workspace, aou, obj, args.jobs)
            print("+", " ".join(cmd), flush=True)
            subprocess.run(cmd, cwd=workspace, env=env, check=True)
            binary = obj / "Vtb_aou_pair"
        for name in names:
            print(f"run {name}", flush=True)
            with (logs / f"{name}.log").open("w") as fh:
                subprocess.run([str(binary), f"+scn={name}"], cwd=workspace, stdout=fh, stderr=subprocess.STDOUT, check=False)
    fails = write_table(logs, out, names)
    print(f"summary {out / 'reset_summary.csv'}")
    if fails:
        sys.exit(f"{fails} scenario logs did not finish with a reached precondition")


if __name__ == "__main__":
    main()
