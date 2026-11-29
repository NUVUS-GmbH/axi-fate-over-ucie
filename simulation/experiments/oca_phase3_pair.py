#!/usr/bin/env python3.12
"""Build and run the two-AOU_TOP pair bench.

The RTL pin is tenstorrent/tt-oca-harness-aou at
701208f6d66b265f5bfae185c542e22a4d449ed7. This runner compiles that tree
with the pair bench in this repository. It does not modify the pin.
080724c is refused. The generated Verilator tree is
simulation/results/oca_integration_phase3/obj/ and is not a source artifact.

  python3.12 simulation/experiments/oca_phase3_pair.py --check
  python3.12 simulation/experiments/oca_phase3_pair.py
  python3.12 simulation/experiments/oca_phase3_pair.py --scn rw

A passing run writes one log per scenario and refreshes pair_summary.csv
and coverage_bins.csv. The transport profile is oca_fdi_wire_v1. The
target contract is oca_pair_mem_v1. Neither is a UCIe retry or conformance
result.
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
    "rw",
    "multi",
    "ids",
    "bp_b",
    "bp_r",
    "bp_trdy",
    "bp_w",
    "buf",
    "early0",
    "early1",
    "gap",
]


def git(root: Path, *args: str) -> str:
    p = subprocess.run(["git", "-C", str(root), *args], check=True, text=True, capture_output=True)
    return p.stdout.strip()


def check_tree(root: Path) -> None:
    if not (root / "RTL" / "filelist.f").is_file():
        sys.exit(f"{root} has no RTL/filelist.f")
    head = git(root, "rev-parse", "HEAD")
    if head == FORBIDDEN:
        sys.exit("HEAD is 080724c. Phase 3 uses the standalone pin, not the harness snapshot.")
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


def parse_log(text: str) -> dict[str, str]:
    out: dict[str, str] = {}
    for line in text.splitlines():
        if line.startswith("PAIR_SUM "):
            for tok in line.split()[1:]:
                k, v = tok.split("=", 1)
                out[k] = v
        elif line.startswith("PAIR PASS"):
            out["verdict"] = "PASS"
        elif "PAIR FAIL" in line or "timeout" in line:
            out["verdict"] = "FAIL"
    if "verdict" not in out:
        out["verdict"] = "FAIL"
    return out


def write_tables(log_dir: Path, out_dir: Path) -> int:
    summary = out_dir / "pair_summary.csv"
    coverage = out_dir / "coverage_bins.csv"
    rows = []
    fails = 0
    for name in SCENARIOS:
        log = log_dir / f"{name}.log"
        text = log.read_text() if log.is_file() else ""
        fields = parse_log(text)
        if fields.get("verdict") != "PASS":
            fails += 1
        axi = [ln for ln in text.splitlines() if ln.startswith("PAIR_AXI ")]
        tgt = next((ln for ln in text.splitlines() if ln.startswith("PAIR_TGT ")), "")
        fdi = next((ln for ln in text.splitlines() if ln.startswith("PAIR_FDI ")), "")
        early = next((ln for ln in text.splitlines() if ln.startswith("PAIR_EARLY ")), "")
        chk = next((ln for ln in text.splitlines() if ln.startswith("PAIR_CHK ")), "")
        rows.append((name, fields, axi, tgt, fdi, early, chk))
    summary_header = [
        "scenario", "verdict", "cycles", "errors", "early", "max_ost_both_dies",
        "d0_aw", "d0_wbeat", "d0_wlast", "d0_b_hs", "d0_b_okay", "d0_b_offer",
        "d0_ar", "d0_rbeat", "d0_rlast", "d0_r_hs", "d0_r_okay", "d0_r_offer",
        "d1_aw", "d1_wbeat", "d1_wlast", "d1_b_hs", "d1_b_okay", "d1_b_offer",
        "d1_ar", "d1_rbeat", "d1_rlast", "d1_r_hs", "d1_r_okay", "d1_r_offer",
    ]
    with summary.open("w", newline="") as fh:
        writer = csv.writer(fh)
        writer.writerow(summary_header)
        for name, fields, axi, _tgt, _fdi, _early, _chk in rows:
            def grab(line: str) -> dict[str, str]:
                got = {}
                for tok in line.split()[2:]:
                    k, v = tok.split("=", 1)
                    got[k] = v
                return got

            d0 = grab(axi[0]) if len(axi) > 0 else {}
            d1 = grab(axi[1]) if len(axi) > 1 else {}
            keys = ["aw", "wbeat", "wlast", "b_hs", "b_okay", "b_offer", "ar", "rbeat", "rlast", "r_hs", "r_okay", "r_offer"]
            writer.writerow(
                [
                    name,
                    fields.get("verdict", ""),
                    fields.get("cyc", ""),
                    fields.get("err", ""),
                    fields.get("early", ""),
                    fields.get("max_ost", ""),
                    *[d0.get(k, "") for k in keys],
                    *[d1.get(k, "") for k in keys],
                ]
            )
    verdict = {name: fields.get("verdict", "") for name, fields, *_rest in rows}
    bins = [
        ("direction", "rw", "both dies issue reads and writes"),
        ("single_beat", "rw", "AWLEN 0, SIZE 6"),
        ("multi_beat", "multi", "AWLEN 3, four data beats, RLAST checked"),
        ("same_id", "ids", "two id 7 writes then reads at different addresses"),
        ("multi_id", "ids", "id 1 and id 3 issued with BREADY low; die 1 uses id 2"),
        ("bready_backpressure", "bp_b", "BVALID, BID, and BRESP held 40 cycles"),
        ("rready_backpressure", "bp_r", "RVALID, RID, RDATA, RLAST, and RRESP held 40 cycles"),
        ("pl_trdy_backpressure", "bp_trdy", "pl_trdy held low 40 cycles; blocked-cycle count is in the log"),
        ("wready_backpressure", "bp_w", "target WREADY low for 40 cycles after the first WVALID"),
        ("buffer_pressure", "buf", "8 writes per direction with BREADY low; high-water is observed, not a full 32-deep claim"),
        ("early_disabled", "early0", "local B after the peer target WLAST"),
        ("early_enabled", "early1", "early_bresp_en and always_en set, wdt_en left 0; slot 0 ties local B to remote WLAST"),
        ("gapless_r", "gap", "four R beats, one rise, three gapless offers, payload stable"),
        ("fdi_checker", "rw", "AOU_FDI_CHECKER enabled; not AoU or UCIe conformance"),
        ("reset_during_response", "none", "not in this list; Phase 4 a_b_held held BVALID and recorded the pulse"),
    ]
    with coverage.open("w", newline="") as fh:
        writer = csv.writer(fh)
        writer.writerow(["bin", "scenario", "verdict", "note"])
        for bin_name, scenario, note in bins:
            seen = "not_run" if scenario == "none" else verdict.get(scenario, "missing")
            writer.writerow([bin_name, scenario, seen, note])
    return fails


def main() -> None:
    here = Path(__file__).resolve()
    workspace = here.parents[2]
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--aou-root", default=os.environ.get("AOU_ROOT", "/tmp/tt-oca-harness-aou"))
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--scn", action="append", default=[], help="scenario name; default is the full list")
    parser.add_argument("--summarize", action="store_true", help="rewrite the CSVs from logs already on disk")
    args = parser.parse_args()
    aou = Path(args.aou_root)
    out = workspace / "simulation/results/oca_integration_phase3"
    logs = out / "logs"
    obj = out / "obj"
    check_tree(aou)
    if not shutil_which("verilator"):
        sys.exit("verilator is required")
    names = args.scn or SCENARIOS
    unknown = [n for n in names if n not in SCENARIOS]
    if unknown:
        sys.exit(f"unknown scenario {unknown}; choose from {SCENARIOS}")
    if args.check:
        print("scenarios:", " ".join(names))
        return
    if not args.summarize:
        env = os.environ.copy()
        env["AOU_CORE_HOME"] = str(aou)
        obj.mkdir(parents=True, exist_ok=True)
        logs.mkdir(parents=True, exist_ok=True)
        build = verilator_cmd(workspace, aou, obj, args.jobs)
        print("+", " ".join(build), flush=True)
        subprocess.run(build, cwd=workspace, env=env, check=True)
        binary = obj / "Vtb_aou_pair"
        for name in names:
            print(f"run {name}", flush=True)
            with (logs / f"{name}.log").open("w") as fh:
                subprocess.run([str(binary), f"+scn={name}"], cwd=workspace, stdout=fh, stderr=subprocess.STDOUT, check=False)
    fails = write_tables(logs, out)
    print(f"summary {out / 'pair_summary.csv'}")
    if fails:
        sys.exit(f"{fails} scenario logs are not PASS")


def shutil_which(name: str) -> str | None:
    from shutil import which

    return which(name)


if __name__ == "__main__":
    main()
