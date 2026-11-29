#!/usr/bin/env python3.12
"""Reproduce the Phase 2 AoU T1 baseline on the pinned upstream tree.

The recorded run is tenstorrent/tt-oca-harness-aou at
701208f6d66b265f5bfae185c542e22a4d449ed7, TB=t1, CONFIG=1x512-sp64,
Verilator, seed 1. 080724c, the snapshot vendored by tt-oca-harness, is 22 commits behind this pin
in the same history. The runner refuses that commit as HEAD and refuses a
dirty tree, so the two checkouts are not combined.

GNU Make 4 is required (gmake on the host where Make 3.81 is the default).
LSF=0 is exported so a machine with bsub still runs locally. No RTL files
are edited.

  python3.12 simulation/experiments/oca_phase2_baseline.py --check
  python3.12 simulation/experiments/oca_phase2_baseline.py
  python3.12 simulation/experiments/oca_phase2_baseline.py --observe

--check verifies the checkout, the dependency pins, and the tools.
The default run rebuilds only when the Verilator binary is missing, runs
aou_sanity_test, then the 15-item seed-1 list. --observe adds the waved
software-reset and backpressure runs that produced the pin tables in
simulation/results/oca_integration_phase2/. A rerun writes under
simulation/results/oca_integration_phase2/rerun-<utc>/ and leaves the
recorded logs in place.
"""

from __future__ import annotations

import argparse
import datetime as dt
import os
import shutil
import subprocess
import sys
from pathlib import Path

PIN = "701208f6d66b265f5bfae185c542e22a4d449ed7"
FORBIDDEN = "080724cadbed25fccf24a61ed893d40d7d6ab97c"
UVM_PIN = "78c06547a2a0a29b3dc9dcafae62b75b2ff61544"
OCAH_PIN = "1391eb24074976e694660372281e4d84c5483a7f"
CONFIG = "1x512-sp64"
TB = "t1"

ITEMS = [
    "aou_t1_slice_test",
    "aou_t1_deact_test",
    "aou_fdi_t1_bringup_test",
    "aou_dp_size_test.dp_size-0_1_2_3_4_5_6",
    "aou_dp_random_test.dp_dir-both",
    "aou_dp_random_test.dp_dir-both.dp_profile-stall",
    "aou_stress_test.st_bp-b",
    "aou_stress_test.st_bp-r",
    "aou_stress_test.st_bp-fdi",
    "aou_t1_sw_reset_test",
    "aou_t1_hard_reset_test",
    "aou_reset_test.reset-sw",
    "aou_reset_test.reset-core.when-traffic",
    "aou_link_event_test.event-link_reset",
    "aou_link_event_test.event-linkerror",
]

OBSERVE = [
    ("aou_reset_test", "1", "phase2-sw-traffic", "+reset=sw +when=traffic +loops=1", True),
    ("aou_reset_test", "1", "phase2-sw-traffic-t80", "+reset=sw +when=traffic +loops=1 +T1_TXN=80", True),
    ("aou_stress_test", "1", "phase2-bp-b", "+st_bp=b", True),
    ("aou_stress_test", "1", "phase2-bp-r", "+st_bp=r", True),
    ("aou_stress_test", "1", "phase2-bp-fdi", "+st_bp=fdi", True),
    ("aou_dp_random_test", "1", "phase2-dp-stall", "+dp_dir=both +dp_profile=stall", True),
]


def run(cmd: list[str], cwd: Path, env: dict[str, str] | None = None) -> None:
    print("+", " ".join(cmd), flush=True)
    subprocess.run(cmd, cwd=cwd, env=env, check=True)


def git(root: Path, *args: str) -> str:
    p = subprocess.run(["git", "-C", str(root), *args], check=True, text=True, capture_output=True)
    return p.stdout.strip()


def require_make() -> str:
    for name in ("gmake", "make"):
        path = shutil.which(name)
        if not path:
            continue
        out = subprocess.run([path, "--version"], check=True, text=True, capture_output=True).stdout
        first = out.splitlines()[0]
        if first.startswith("GNU Make 4"):
            return path
    sys.exit("GNU Make 4 is required. This Makefile uses $(file), which GNU Make 3.81 rejects. Install gmake.")


def require_tools() -> str:
    py = shutil.which("python3.12")
    if not py:
        sys.exit("python3.12 is required. The bench setup selects it ahead of python3.")
    if not shutil.which("verilator"):
        sys.exit("verilator is required. VCS is optional and was absent for the recorded baseline.")
    ver = subprocess.run(["verilator", "--version"], check=True, text=True, capture_output=True).stdout.strip()
    print(ver)
    return py


def check_tree(root: Path) -> None:
    if not (root / "hw/ip/aou/dv/Makefile").is_file():
        sys.exit(f"{root} has no hw/ip/aou/dv/Makefile. Point AOU_ROOT at tt-oca-harness-aou.")
    head = git(root, "rev-parse", "HEAD")
    if head == FORBIDDEN:
        sys.exit(
            "HEAD is 080724c, the AoU snapshot vendored by tt-oca-harness. "
            "The baseline uses the standalone tree at the pin, with that snapshot left untouched."
        )
    if head != PIN:
        sys.exit(f"HEAD {head} is not the Phase 2 pin {PIN}")
    dirty = git(root, "status", "--porcelain", "--untracked-files=no")
    if dirty:
        sys.exit("the AoU checkout has tracked changes. The baseline runs the pinned tree as checked out.\n" + dirty)
    print(f"AoU HEAD {head}")


def check_deps(dv: Path) -> None:
    uvm = dv / ".deps/uvm-core"
    ocah = dv / ".deps/ocah_lib"
    z3 = dv / ".deps/z3/bin/z3"
    if not uvm.is_dir() or not ocah.is_dir() or not z3.is_file():
        sys.exit("dependencies are missing. Re-run without --check so setup can fetch the pinned revisions.")
    uvm_head = git(uvm, "rev-parse", "HEAD")
    ocah_head = git(ocah, "rev-parse", "HEAD")
    if uvm_head != UVM_PIN:
        sys.exit(f"uvm-core {uvm_head} is not {UVM_PIN}")
    if ocah_head != OCAH_PIN:
        sys.exit(f"ocah_lib {ocah_head} is not {OCAH_PIN}")
    z3v = subprocess.run([str(z3), "--version"], check=True, text=True, capture_output=True).stdout.strip()
    if "4.15.3" not in z3v:
        sys.exit(f"z3 version {z3v} is not 4.15.3")
    print(f"uvm-core {uvm_head}")
    print(f"ocah_lib {ocah_head}")
    print(z3v)


def make_env(make: str) -> dict[str, str]:
    env = os.environ.copy()
    env["LSF"] = "0"
    env["MAKE"] = make
    return env


def main() -> None:
    here = Path(__file__).resolve()
    workspace = here.parents[2]
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--aou-root", default=os.environ.get("AOU_ROOT", "/tmp/tt-oca-harness-aou"))
    parser.add_argument("--jobs", type=int, default=4, help="Verilator compile jobs and run_list jobs")
    parser.add_argument("--check", action="store_true", help="verify pins and tools, then print the runs")
    parser.add_argument("--observe", action="store_true", help="also run the waved reset and backpressure observations")
    parser.add_argument("--out", default="", help="directory for copied logs (default: a new rerun-<utc> directory)")
    args = parser.parse_args()

    root = Path(args.aou_root).resolve()
    dv = root / "hw/ip/aou/dv"
    make = require_make()
    py = require_tools()
    check_tree(root)
    env = make_env(make)

    if not (dv / ".deps/z3/bin/z3").is_file():
        if args.check:
            sys.exit("dependencies are not set up")
        run([make, "setup"], dv, env)
    check_deps(dv)

    binary = dv / "build" / f"verilator-{TB}-{CONFIG}" / "Vtb_top"
    print(f"make: {make}")
    print(f"binary: {binary} ({'present' if binary.is_file() else 'absent'})")
    print("sanity: gmake run SIM=verilator TB=t1 CONFIG=1x512-sp64 TEST=aou_sanity_test SEED=1 LSF=0")
    print("list: " + " ".join(ITEMS))
    if args.check:
        return

    if not binary.is_file():
        run(
            [make, "build", "SIM=verilator", f"TB={TB}", f"CONFIG={CONFIG}", "LSF=0", f"JOBS={args.jobs}"],
            dv,
            env,
        )

    rid = "phase2-rerun"
    run(
        [make, "run", "SIM=verilator", f"TB={TB}", f"CONFIG={CONFIG}",
         "TEST=aou_sanity_test", "SEED=1", "LSF=0", f"RID={rid}"],
        dv,
        env,
    )
    run(
        [py, "scripts/run_list.py", "--sim", "verilator", "--tb", TB,
         "--target", CONFIG, "--reseed", "1", "--rid", rid, "-j", str(min(args.jobs, 3)),
         "--items", *ITEMS],
        dv,
        env,
    )
    if args.observe:
        for test, seed, observe_rid, plus, waves in OBSERVE:
            cmd = [make, "run", "SIM=verilator", f"TB={TB}", f"CONFIG={CONFIG}",
                   f"TEST={test}", f"SEED={seed}", "LSF=0", f"RID={observe_rid}", f"PLUSARGS={plus}"]
            if waves:
                cmd.append("WAVES=1")
            run(cmd, dv, env)

    stamp = dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    out = Path(args.out) if args.out else workspace / "simulation/results/oca_integration_phase2" / f"rerun-{stamp}"
    out.mkdir(parents=True, exist_ok=True)
    src = dv / "out" / f"verilator-{TB}-{CONFIG}"
    csv = src / f"results_rid.{rid}.csv"
    if csv.is_file():
        shutil.copy2(csv, out / csv.name)
    log_dir = out / "logs"
    log_dir.mkdir(exist_ok=True)
    for sim in src.glob(f"*.rid.{rid}*/sim.log"):
        shutil.copy2(sim, log_dir / f"{sim.parent.name}.sim.log")
    if args.observe:
        for _test, _seed, observe_rid, _plus, _waves in OBSERVE:
            for sim in src.glob(f"*.rid.{observe_rid}*/sim.log"):
                shutil.copy2(sim, log_dir / f"{sim.parent.name}.sim.log")
    print(f"copied logs to {out}")


if __name__ == "__main__":
    main()
