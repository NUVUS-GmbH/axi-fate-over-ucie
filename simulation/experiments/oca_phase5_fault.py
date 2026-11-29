#!/usr/bin/env python3.12
"""Phase 5 fault campaign on the Phase 3 pair bench.

The pin is tenstorrent/tt-oca-harness-aou at
701208f6d66b265f5bfae185c542e22a4d449ed7. Transport is oca_fdi_wire_v1.
A HELD row met the predeclared checks. A RECORDED row is a labeled
contract violation or an observation. A DISCREPANCY row missed a
predeclared check. None of these is UCIe CRC, replay, or mainband retry.

Random sequences run only after every deterministic row is HELD or
RECORDED. Their length is not a reliability estimate.

  python3.12 simulation/experiments/oca_phase5_fault.py --check
  python3.12 simulation/experiments/oca_phase5_fault.py
  python3.12 simulation/experiments/oca_phase5_fault.py --scn f_early0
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

DETERMINISTIC = [
    "f_early0",
    "f_early1",
    "f_multi",
    "f_ids",
    "f_reissue",
    "f_buf_near",
    "f_buf_full",
    "f_bp_local",
    "f_bp_remote",
    "f_bp_trdy",
    "f_delay_ret",
    "f_lost_before",
    "f_lost_after",
    "f_early_before",
    "f_early_after",
    "f_mid",
    "f_retrain",
    "f_linkerror",
    "f_core",
    "f_wdt_before",
    "f_wdt_after",
    "f_wdt_early",
    "f_viol_delay",
    "f_viol_uni",
]

# Not executed. The adapter in this profile does not implement them.
BLOCKED = [
    ("crc_detect", "UCIe CRC", "oca_fdi_wire_v1 has no CRC checker. pl_flit_cancel stays 0."),
    ("replay_retry", "UCIe replay / mainband retry", "No replay buffer. A discarded beat is not replayed."),
    ("flit_cancel", "FDI flit cancel lifecycle", "pl_flit_cancel is tied 0. Not a cancellation test."),
    ("stallreq", "pl_stallreq", "pl_stallreq is tied 0. pl_trdy low is a different stall."),
    ("resp_slverr", "AXI SLVERR injection", "The target drives OKAY. A forced SLVERR would not be a DUT response. The scoreboard exemption stays unexercised."),
    ("l1_disabled_pm", "L1, Disabled, PM entry, LinkDisable", "Not driven on this profile."),
]


def git(root: Path, *args: str) -> str:
    p = subprocess.run(["git", "-C", str(root), *args], check=True, text=True, capture_output=True)
    return p.stdout.strip()


def check_tree(root: Path) -> None:
    if not (root / "RTL" / "filelist.f").is_file():
        sys.exit(f"{root} has no RTL/filelist.f")
    head = git(root, "rev-parse", "HEAD")
    if head == FORBIDDEN:
        sys.exit("HEAD is 080724c. Phase 5 uses the standalone pin, not the harness snapshot.")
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
        if line.startswith("F5_SUM "):
            for tok in line.split()[1:]:
                if "=" in tok:
                    k, v = tok.split("=", 1)
                    out[k] = v
            out["has_sum"] = "1"
        elif line.startswith("F5_DONE") or line.startswith("RST_DONE"):
            out["done"] = "1"
        elif line.startswith("F5_CHECK fail"):
            out["fail_text"] = line[len("F5_CHECK fail "):]
        elif line.startswith("%Error") or line.startswith("PAIR FAIL") or "PAIR_TIMEOUT" in line:
            out["crash"] = "1"
    if "done" not in out:
        out["done"] = "0"
    return out


def write_tables(log_dir: Path, out_dir: Path, names: list[str]) -> tuple[int, bool]:
    rows = []
    bad = 0
    for name in names:
        log = log_dir / f"{name}.log"
        text = log.read_text(errors="replace") if log.is_file() else ""
        fields = parse_sum(text)
        if fields.get("has_sum") != "1" or fields.get("crash") == "1":
            bad += 1
            fields["verdict"] = fields.get("verdict", "DISCREPANCY")
        elif fields.get("verdict") == "DISCREPANCY":
            bad += 1
        rows.append((name, fields))
    header = [
        "scenario", "verdict", "judge", "contract", "timing", "pre", "progress",
        "bad", "delta", "old_b", "new_b", "late", "effect", "wbeat", "b_hs",
        "int_wdt", "int_early", "slverr_b", "slverr_r", "chk", "sideband_nz", "fail",
    ]
    with (out_dir / "fault_matrix.csv").open("w", newline="") as fh:
        w = csv.writer(fh)
        w.writerow(header)
        for name, f in rows:
            w.writerow([
                name, f.get("verdict", ""), f.get("judge", ""), f.get("contract", ""),
                f.get("timing", ""), f.get("pre", ""), f.get("progress", ""),
                f.get("bad", ""), f.get("delta", ""), f.get("old_b", ""), f.get("new_b", ""),
                f.get("late", ""), f.get("effect", ""), f.get("wbeat", ""), f.get("b_hs", ""),
                f.get("int_wdt", ""), f.get("int_early", ""), f.get("slverr_b", ""),
                f.get("slverr_r", ""), f.get("chk", ""), f.get("sideband_nz", ""),
                f.get("fail_text", ""),
            ])
    with (out_dir / "coverage_gaps.csv").open("w", newline="") as fh:
        w = csv.writer(fh)
        w.writerow(["item", "status", "why"])
        w.writerow(["slverr_scoreboard_exemption", "unresolved",
                    "No accepted BRESP or RRESP was SLVERR. The exemption was not entered and was not forced."])
        for key, title, why in BLOCKED:
            w.writerow([key, "blocked", f"{title}. {why}"])
        w.writerow(["rtl_outstanding_32", "not_measured",
                    "A full pipe or a refused AW is this profile's buffer wall. It is not a measurement that 32 RTL slots were occupied."])
        w.writerow(["rx_fifo_44_600", "not_measured", "Default 1x512-sp64. Occupancy of those FIFOs was not read."])
        w.writerow(["random_count", "not_a_reliability_estimate",
                    "A seeded sequence length is the number of operations in that sequence."])
    return bad, all(f.get("verdict") in ("HELD", "RECORDED") and f.get("has_sum") == "1" for _, f in rows)


def run_one(binary: Path, logs: Path, name: str, extra: list[str], cwd: Path) -> None:
    cmd = [str(binary), f"+scn={name}", *extra]
    print("run", " ".join(cmd), flush=True)
    with (logs / f"{name}.log").open("w") as fh:
        subprocess.run(cmd, cwd=cwd, stdout=fh, stderr=subprocess.STDOUT, check=False)


def minimize(binary: Path, logs: Path, seed: int, early: bool, nops: int, cwd: Path) -> None:
    """Shorten a failing seeded sequence by prefix. The seed stays fixed."""
    tag = f"rand_s{seed}_e{int(early)}"

    def launch(cut: int) -> dict[str, str]:
        extra = [f"+p5_seed={seed}", f"+p5_n={nops}", f"+p5_cut={cut}"]
        if early:
            extra.append("+p5_early")
        name = f"{tag}_c{cut}"
        run_one(binary, logs, "f_random", extra, cwd)
        # The runner always writes f_random.log. Keep each cut.
        text = (logs / "f_random.log").read_text(errors="replace")
        (logs / f"{name}.log").write_text(text)
        return parse_sum(text)

    failing = []
    lo, hi = 1, nops
    # Confirm the ends, then binary-search the shortest failing prefix.
    at_full = launch(nops)
    if at_full.get("verdict") in ("HELD", "RECORDED") and at_full.get("has_sum") == "1":
        (logs / f"{tag}_pass.txt").write_text(
            f"seed={seed} early={int(early)} n={nops} verdict={at_full.get('verdict')}\n"
        )
        return
    failing.append(nops)
    at_one = launch(1)
    if at_one.get("verdict") not in ("HELD", "RECORDED") or at_one.get("has_sum") != "1":
        shortest = 1
    else:
        lo = 2
        shortest = nops
        while lo <= hi:
            mid = (lo + hi) // 2
            got = launch(mid)
            if got.get("verdict") in ("HELD", "RECORDED") and got.get("has_sum") == "1":
                lo = mid + 1
            else:
                shortest = mid
                failing.append(mid)
                hi = mid - 1
    src = logs / f"{tag}_c{shortest}.log"
    text = src.read_text(errors="replace") if src.is_file() else ""
    ops = [ln for ln in text.splitlines() if ln.startswith("F5_OP ") or ln.startswith("F5_CHECK fail") or ln.startswith("F5_SUM ")]
    (logs.parent / "minimized_failures.txt").open("a").write(
        f"seed={seed} early={int(early)} shortest_cut={shortest} n={nops}\n"
        + "\n".join(ops) + "\n\n"
    )


def main() -> None:
    here = Path(__file__).resolve()
    workspace = here.parents[2]
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--aou-root", default=os.environ.get("AOU_ROOT", "/tmp/tt-oca-harness-aou"))
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--scn", action="append", default=[])
    parser.add_argument("--binary", default="")
    parser.add_argument("--no-random", action="store_true")
    args = parser.parse_args()
    aou = Path(args.aou_root)
    out = workspace / "simulation/results/oca_integration_phase5"
    logs = out / "logs"
    names = args.scn or DETERMINISTIC
    unknown = [n for n in names if n not in DETERMINISTIC and n != "f_random"]
    if unknown:
        sys.exit(f"unknown scenario {unknown}")
    if args.check:
        check_tree(aou)
        print("scenarios:", " ".join(names))
        print("blocked:", " ".join(k for k, _, _ in BLOCKED))
        return
    logs.mkdir(parents=True, exist_ok=True)
    out.mkdir(parents=True, exist_ok=True)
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
        if name == "f_random":
            continue
        run_one(binary, logs, name, [], workspace)
    if args.scn:
        bad, _ = write_tables(logs, out, names)
        print(f"summary {out / 'fault_matrix.csv'}")
        if bad:
            sys.exit(f"{bad} scenario logs are DISCREPANCY or did not finish")
        return
    bad, clean = write_tables(logs, out, names)
    print(f"summary {out / 'fault_matrix.csv'} bad={bad} clean={clean}")
    if not clean:
        (out / "random_skipped.txt").write_text(
            "Seeded random was not run. A deterministic row is DISCREPANCY or has no F5_SUM.\n"
        )
        sys.exit(f"{bad} deterministic scenario logs are not HELD or RECORDED")
    if args.no_random:
        return
    (out / "minimized_failures.txt").write_text("")
    seeds = [(1, False), (2, True)]
    (out / "seeds.csv").write_text("seed,early,n,note\n")
    for seed, early in seeds:
        extra = [f"+p5_seed={seed}", "+p5_n=6", "+p5_cut=6"]
        if early:
            extra.append("+p5_early")
        run_one(binary, logs, "f_random", extra, workspace)
        text = (logs / "f_random.log").read_text(errors="replace")
        label = f"rand_s{seed}_e{int(early)}"
        (logs / f"{label}.log").write_text(text)
        fields = parse_sum(text)
        with (out / "seeds.csv").open("a") as fh:
            fh.write(f"{seed},{int(early)},6,not a reliability estimate\n")
        if fields.get("verdict") not in ("HELD", "RECORDED") or fields.get("has_sum") != "1":
            minimize(binary, logs, seed, early, 6, workspace)
        else:
            with (out / "minimized_failures.txt").open("a") as fh:
                fh.write(f"seed={seed} early={int(early)} no failing prefix\n")
    print(f"seeds {out / 'seeds.csv'}")


if __name__ == "__main__":
    main()
