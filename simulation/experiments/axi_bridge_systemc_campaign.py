#!/usr/bin/env python3
"""Run the v05_systemc_integrated cell matrix into a fresh result tree.

Does not delete historical result directories. A failing cell is left in place.
"""

import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "simulation" / "results" / "v05_systemc_integration_review"
SIM = ROOT / "build" / "ucie_sim"
CFG_DIR = OUT / "configs"

CELLS = [
    "clean_write",
    "clean_read",
    "aw_w_delay",
    "w_backpressure",
    "bready_backpressure",
    "rready_backpressure",
    "partial_write_link",
    "partial_read_beats",
    "commit_before",
    "commit_at",
    "commit_after",
    "resp_before_wdt",
    "resp_tie_watchdog_first",
    "resp_tie_offer_first",
    "resp_after_wdt",
    "same_id_order",
    "different_id",
    "late_id_reuse",
    "read_retry_in",
    "read_retry_out",
    "read_side_effect",
    "decerr_no_retry",
    "retry_sticky_block",
    "retry_link_down",
    "quiesce_drops_retry",
    "escalation_outstanding",
    "no_rewrite_committed",
    "no_rewrite_unreached",
    "software_store",
    "software_increment",
    "recovery_retrain",
    "recovery_linkreset",
    "recovery_linkerror",
    "missing_wlast",
    "missing_final_beat",
    "wlast_ready_low",
    "delayed_final_beat",
    "older_incomplete_same_id",
    "different_id_while_stalled",
    "slverr_offered_held",
    "partial_read_held",
    "offer_held_through_wdt",
    "offer_replace_probe",
    "withheld_ready",
    "min_commit_lost_resp",
    "min_discard_before_commit",
    "min_retry_during_linkerror",
    "min_retry_sticky",
    "min_same_id_recovery",
    "min_late_after_close",
    "min_recovery_occupied",
    "commit_after_min_cfg",
    "defaults_no_retry",
    "exclusive_no_retry",
    "per_id_fault",
    "sens_delay_100",
    "sens_delay_1000",
    "sens_wdt_long",
    "sens_outstanding",
    "premature_guard",
    "duplicate_probe",
]


def git_rev():
    try:
        return subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    except subprocess.CalledProcessError:
        return "unknown"


def main():
    if not SIM.exists():
        print("missing", SIM, file=sys.stderr)
        return 2
    CFG_DIR.mkdir(parents=True, exist_ok=True)
    rev = git_rev()
    commands = []
    rows = []
    failed = 0
    for cell in CELLS:
        cfg = CFG_DIR / f"{cell}.yaml"
        cfg.write_text(
            "\n".join(
                [
                    "clock_period_ns: 1",
                    "cycle_mode: true",
                    "sim_timeout_ns: 800000",
                    "axi_bridge:",
                    "  enabled: true",
                    f"  cell: {cell}",
                    "  retry_delay_ns: -1",
                    "  region_enable: false",
                    "  wr_retry_max: 0",
                    "  rd_retry_max: 2",
                    "  consec_max: 3",
                    "",
                ]
            )
        )
        dest = OUT / cell
        dest.mkdir(parents=True, exist_ok=True)
        cmd = [str(SIM), "--experiment", "axi_bridge", "--config", str(cfg), "--output", str(dest)]
        commands.append(" ".join(cmd))
        print("run", cell, flush=True)
        proc = subprocess.run(cmd, cwd=ROOT, text=True, capture_output=True)
        (dest / "stdout.txt").write_text(proc.stdout)
        (dest / "stderr.txt").write_text(proc.stderr)
        result_path = dest / "result.json"
        row = {"cell": cell, "exit": proc.returncode, "fresh": result_path.exists()}
        if result_path.exists():
            data = json.loads(result_path.read_text())
            row.update(
                {
                    "pass": data.get("pass"),
                    "level": data.get("v05_level"),
                    "schema": data.get("result_schema"),
                    "timing_profile": data.get("v05_timing_profile"),
                    "configured_linkerror_residency_ns": data.get("v05_configured_linkerror_residency_ns"),
                    "linkerror_enter_ns": data.get("v05_linkerror_enter_ns"),
                    "linkerror_exit_ns": data.get("v05_linkerror_exit_ns"),
                    "transport_permitted_ns": data.get("v05_transport_permitted_ns"),
                    "master_reissues": data.get("v05_master_reissues"),
                    "software_reissues": data.get("v05_software_reissues"),
                    "quiesced": data.get("v05_quiesced"),
                    "deadlock": data.get("deadlock"),
                    "failures": data.get("failures", []),
                }
            )
        if proc.returncode != 0 or not row.get("pass"):
            failed += 1
        rows.append(row)
        print(" ", row.get("pass"), row.get("level"), row.get("failures"), flush=True)
    (OUT / "commands.txt").write_text(
        "\n".join(
            [
                f"git_rev: {rev}",
                "profile: v05_systemc_integrated",
                "result_schema: response-obs-1",
                "selected_linkerror_minimum_ns: 16000000",
                "timing_groups: accelerated_event_order deviates from the 16 ms minimum; "
                "linkerror_min_residency uses that minimum; "
                "minimum_residency_configured_not_entered configures it without entering LinkError",
                "prepare_note: C++ prepare_axi_bridge overrides yaml timeout and residency after the overlay",
                "integration_note: only cells with v05_level integrated traversed UCIe",
                "historical_trees_not_rewritten: simulation/results/v05_systemc_integration and simulation/results/v05_final",
                "",
                *commands,
                "",
            ]
        )
    )
    (OUT / "summary.json").write_text(
        json.dumps(
            {
                "git_rev": rev,
                "result_schema": "response-obs-1",
                "selected_linkerror_minimum_ns": 16000000,
                "failed": failed,
                "cells": rows,
            },
            indent=2,
        )
    )
    lines = [
        "# V0.5 SystemC integration review",
        "",
        f"git `{rev}`",
        "",
        "schema `response-obs-1`",
        "",
        f"failed: {failed}",
        "",
    ]
    for row in rows:
        lines.append(
            f"- {row['cell']}: pass={row.get('pass')} level={row.get('level')} "
            f"profile={row.get('timing_profile')} reissues={row.get('master_reissues')} exit={row['exit']}"
        )
        for why in row.get("failures") or []:
            lines.append(f"  - {why}")
    (OUT / "summary.md").write_text("\n".join(lines) + "\n")
    print("failed", failed)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
