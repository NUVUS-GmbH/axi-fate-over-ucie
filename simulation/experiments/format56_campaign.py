#!/usr/bin/env python3
"""Format 5 / Format 6 and AXI5-Stream measurements.

Does not overwrite historical fault_handling, axis_p1, or axi5_mm_p1 trees.
A missing result.json is a failure even if an older file would have said PASS.
"""

from __future__ import annotations

import json
import os
import shutil
import subprocess
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BIN = ROOT / "build" / "ucie_sim"
BASE_CFG = (ROOT / "configs" / "automotive.yaml").read_text()
# Fresh tree. The 95/96 run stays in simulation/results/format56_extension.
# UCIE_FORMAT56_OUT redirects a regression run so the historical tree stays put.
OUT = Path(os.environ["UCIE_FORMAT56_OUT"]) if os.environ.get("UCIE_FORMAT56_OUT") else (
    ROOT / "simulation" / "results" / "format56_extension_corrected"
)


def result_is_stale(result_path: Path, started_at: float) -> bool:
    """A PASS file written before this invocation is not a result of this run."""
    if not result_path.exists():
        return False
    return result_path.stat().st_mtime + 0.05 < started_at

# User payload of the MM write-data or stream packet. The bridge adds
# format.bridge_header_bytes (default 8) inside the protocol region.
PAYLOADS = [16, 112, 113, 116, 117, 228, 229, 242, 243, 500]


def git_state() -> dict:
    rev = subprocess.run(["git", "rev-parse", "HEAD"], cwd=ROOT, capture_output=True, text=True)
    status = subprocess.run(["git", "status", "--short"], cwd=ROOT, capture_output=True, text=True)
    return {
        "head": rev.stdout.strip(),
        "status_short": status.stdout,
    }


def write_cfg(path: Path, fields: dict) -> None:
    lines = ["format:"]
    for key, value in fields.items():
        if isinstance(value, bool):
            rendered = "true" if value else "false"
        else:
            rendered = str(value)
        lines.append(f"  {key}: {rendered}")
    path.write_text(BASE_CFG + "\n" + "\n".join(lines) + "\n")


def cells() -> list[dict]:
    out = []
    for fmt in (5, 6):
        for delivery in ("half", "full"):
            for payload in PAYLOADS:
                out.append(
                    {
                        "name": f"mm_w_f{fmt}_{delivery}_p{payload}",
                        "group": "mm_write_sweep",
                        "format": fmt,
                        "delivery": delivery,
                        "payload": payload,
                        "fields": {
                            "executable": True,
                            "number": fmt,
                            "mapping": "separate",
                            "delivery": delivery,
                            "kind": "mm_write",
                            "data_bytes": payload,
                            "fault": "none",
                            "buffer_mode": "wire_flits",
                            "buffer_flits": 8,
                            "outstanding": 1,
                            "single_inflight": False,
                        },
                    }
                )
    def pressure(name, group, fmt, payload, mode, **extra):
        fields = {
            "executable": True,
            "number": fmt,
            "mapping": "separate",
            "delivery": "half",
            "kind": "mm_write",
            "data_bytes": payload,
            "fault": extra.pop("fault", "none"),
            "buffer_mode": mode,
            "outstanding": extra.pop("outstanding", 4),
            "single_inflight": False,
            "credit_hold_ns": extra.pop("credit_hold_ns", 30),
            "expect_pressure": extra.pop("expect_pressure", True),
        }
        fields.update(extra)
        out.append(
            {
                "name": name,
                "group": group,
                "format": fmt,
                "delivery": "half",
                "payload": payload,
                "fault": fields["fault"],
                "fields": fields,
            }
        )

    for fmt in (5, 6):
        pressure(
            f"pressure_slots_f{fmt}_p229",
            "pressure_flit_slots",
            fmt,
            229,
            "flit_slots",
            buffer_flits=2,
        )
        pressure(
            f"pressure_slots_f{fmt}_p228",
            "pressure_flit_slots",
            fmt,
            228,
            "flit_slots",
            buffer_flits=2,
        )
        pressure(
            f"pressure_wire512_f{fmt}_p229",
            "pressure_wire_bytes",
            fmt,
            229,
            "wire_bytes",
            budget_bytes=512,
        )
        pressure(
            f"pressure_wire700_f{fmt}_p229",
            "pressure_wire_bytes",
            fmt,
            229,
            "wire_bytes",
            budget_bytes=700,
        )
        pressure(
            f"pressure_atleast700_f{fmt}_p229",
            "pressure_at_least",
            fmt,
            229,
            "usable_at_least",
            budget_bytes=700,
        )
        pressure(
            f"pressure_strict700_f{fmt}_p229",
            "pressure_strict",
            fmt,
            229,
            "usable_strict",
            budget_bytes=700,
        )
        pressure(
            f"pressure_replay_f{fmt}_p229",
            "pressure_replay",
            fmt,
            229,
            "flit_slots",
            buffer_flits=2,
            fault="crc0_data",
        )
        out.append(
            {
                "name": f"budget_refuse_f{fmt}",
                "group": "budget_refuse",
                "format": fmt,
                "delivery": "half",
                "payload": 16,
                "fault": "none",
                "fields": {
                    "executable": True,
                    "number": fmt,
                    "mapping": "separate",
                    "delivery": "half",
                    "kind": "mm_write",
                    "data_bytes": 16,
                    "fault": "none",
                    "buffer_mode": "usable_strict",
                    "budget_bytes": 200,
                    "outstanding": 1,
                    "expect_pressure": False,
                },
            }
        )
    for fmt in (5, 6):
        for kind in ("axis4", "axis5"):
            for mapping in ("separate", "dense"):
                for payload in (16, 256):
                    out.append(
                        {
                            "name": f"{kind}_f{fmt}_{mapping}_p{payload}",
                            "group": "stream",
                            "format": fmt,
                            "delivery": "half",
                            "payload": payload,
                            "fields": {
                                "executable": True,
                                "number": fmt,
                                "mapping": mapping,
                                "delivery": "half",
                                "kind": kind,
                                "data_bytes": payload,
                                "fault": "none",
                                "flush_ns": 0,
                                "buffer_flits": 8,
                                "outstanding": 1,
                            },
                        }
                    )
    for flush in (0, 1, 50):
        out.append(
            {
                "name": f"axis4_f6_dense_flush_{flush}",
                "group": "flush",
                "format": 6,
                "delivery": "half",
                "payload": 200,
                "fields": {
                    "executable": True,
                    "number": 6,
                    "mapping": "dense",
                    "delivery": "half",
                    "kind": "axis4",
                    "data_bytes": 200,
                    "fault": "none",
                    "flush_ns": flush,
                    "outstanding": 1,
                },
            }
        )
    for fmt in (5, 6):
        for payload in (64, 243):
            out.append(
                {
                    "name": f"mm_r_f{fmt}_p{payload}",
                    "group": "mm_read",
                    "format": fmt,
                    "delivery": "half",
                    "payload": payload,
                    "fields": {
                        "executable": True,
                        "number": fmt,
                        "mapping": "separate",
                        "delivery": "half",
                        "kind": "mm_read",
                        "data_bytes": payload,
                        "fault": "none",
                        "outstanding": 1,
                    },
                }
            )
        out.append(
            {
                "name": f"atomic_f{fmt}",
                "group": "atomic",
                "format": fmt,
                "delivery": "half",
                "payload": 16,
                "fields": {
                    "executable": True,
                    "number": fmt,
                    "mapping": "separate",
                    "delivery": "half",
                    "kind": "atomic",
                    "data_bytes": 16,
                    "fault": "none",
                    "outstanding": 1,
                },
            }
        )
        out.append(
            {
                "name": f"credit1_f{fmt}",
                "group": "backpressure",
                "format": fmt,
                "delivery": "half",
                "payload": 64,
                "fields": {
                    "executable": True,
                    "number": fmt,
                    "mapping": "separate",
                    "delivery": "half",
                    "kind": "mm_write",
                    "data_bytes": 64,
                    "fault": "none",
                    "buffer_mode": "wire_flits",
                    "buffer_flits": 1,
                    "outstanding": 1,
                    "single_inflight": False,
                },
            }
        )
    for fmt in (5, 6):
        for payload in (64, 243):
            for fault in ("crc0_data", "crc1_data", "drop_data", "response_drop", "ack_suppress"):
                out.append(
                    {
                        "name": f"fault_{fault}_f{fmt}_p{payload}",
                        "group": "fault",
                        "format": fmt,
                        "delivery": "half",
                        "payload": payload,
                        "fault": fault,
                        "fields": {
                            "executable": True,
                            "number": fmt,
                            "mapping": "separate",
                            "delivery": "half",
                            "kind": "mm_write",
                            "data_bytes": payload,
                            "fault": fault,
                            "outstanding": 1,
                            "single_inflight": True,
                        },
                    }
                )
    for fmt in (5, 6):
        for fault in (
            "atomic_blind_oneshot",
            "atomic_blind_persistent",
            "atomic_noretry_oneshot",
            "atomic_noretry_persistent",
        ):
            out.append(
                {
                    "name": f"{fault}_f{fmt}",
                    "group": "atomic_retry",
                    "format": fmt,
                    "delivery": "half",
                    "payload": 16,
                    "fault": fault,
                    "fields": {
                        "executable": True,
                        "number": fmt,
                        "mapping": "separate",
                        "delivery": "half",
                        "kind": "atomic",
                        "data_bytes": 16,
                        "fault": fault,
                        "outstanding": 1,
                        "single_inflight": True,
                    },
                }
            )
    return out


def run_cell(cell: dict, cfg_dir: Path, run_dir: Path) -> dict:
    cfg = cfg_dir / f"{cell['name']}.yaml"
    write_cfg(cfg, cell["fields"])
    dest = run_dir / cell["name"]
    if dest.exists():
        shutil.rmtree(dest)
    dest.mkdir(parents=True)
    cmd = [str(BIN), "--config", str(cfg), "--experiment", "fmt_study", "--seed", "1", "--output", str(dest)]
    started = time.time()
    proc = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
    result_path = dest / "result.json"
    if result_is_stale(result_path, started):
        return {
            "name": cell["name"],
            "group": cell["group"],
            "format": cell["format"],
            "delivery": cell["delivery"],
            "payload": cell["payload"],
            "fault": cell.get("fault", cell["fields"].get("fault", "none")),
            "command": cmd,
            "exit_code": proc.returncode,
            "pass": False,
            "failures": ["stale result.json predates this invocation"],
        }
    row = {
        "name": cell["name"],
        "group": cell["group"],
        "format": cell["format"],
        "delivery": cell["delivery"],
        "payload": cell["payload"],
        "fault": cell.get("fault", cell["fields"].get("fault", "none")),
        "command": cmd,
        "exit_code": proc.returncode,
    }
    if not result_path.exists():
        row["pass"] = False
        row["failures"] = ["no result.json", proc.stdout[-400:], proc.stderr[-400:]]
        return row
    data = json.loads(result_path.read_text())
    txs = data.get("transactions") or []
    row["pass"] = bool(data.get("pass")) and proc.returncode == 0
    row["failures"] = data.get("failures") or []
    row["deadlock"] = data.get("deadlock")
    row["crc_failures"] = data.get("crc_failures")
    row["transparent_retries"] = data.get("transparent_retries")
    row["format_flits_sent"] = data.get("format_flits_sent")
    row["format_protocol_bytes"] = data.get("format_protocol_bytes")
    row["format_pad_bytes"] = data.get("format_pad_bytes")
    row["credit_depth"] = data.get("credit_depth") if "credit_depth" in data else None
    row["format_buffer_mode"] = data.get("format_buffer_mode")
    row["format_buffer_flits"] = data.get("format_buffer_flits")
    row["format_usable_budget_bytes"] = data.get("format_usable_budget_bytes")
    row["format_budget_ok"] = data.get("format_budget_ok")
    row["format_budget_mode"] = data.get("format_budget_mode")
    row["format_budgeted"] = data.get("format_budgeted")
    row["format_budget_rounding"] = data.get("format_budget_rounding")
    row["format_effective_slots"] = data.get("format_effective_slots")
    row["format_effective_wire_bytes"] = data.get("format_effective_wire_bytes")
    row["format_effective_protocol_bytes"] = data.get("format_effective_protocol_bytes")
    row["format_effective_application_bytes"] = data.get("format_effective_application_bytes")
    row["credit_depth"] = data.get("credit_depth")
    resources = data.get("resources") or {}
    row["stall_credit_ns"] = resources.get("stall_credit_ns")
    row["stall_retry_cap_ns"] = resources.get("stall_retry_cap_ns")
    row["stall_tx_slot_ns"] = resources.get("stall_tx_slot_ns")
    row["stall_events"] = resources.get("stall_events")
    row["peak_credits_held"] = resources.get("peak_credits_held")
    row["peak_retry_slots"] = resources.get("peak_retry_slots")
    row["peak_occupied_protocol_bytes"] = resources.get("peak_occupied_protocol_bytes")
    row["peak_occupied_application_bytes"] = resources.get("peak_occupied_application_bytes")
    row["peak_allocated_protocol_bytes"] = resources.get("peak_allocated_protocol_bytes")
    row["peak_allocated_wire_bytes"] = resources.get("peak_allocated_wire_bytes")
    row["credits_consumed"] = data.get("credits_consumed")
    row["credits_returned"] = data.get("credits_returned")
    row["atomic_ops_applied"] = data.get("atomic_ops_applied")
    row["atomic_value"] = data.get("atomic_value")
    row["crc_failures"] = data.get("crc_failures")
    row["linkerror_events"] = data.get("linkerror_events")
    row["violations"] = data.get("violations") or []
    row["deadlock"] = data.get("deadlock")
    commits = []
    for tx in txs:
        commits.append(
            {
                "commit_count": tx.get("commit_count"),
                "software_retries": tx.get("software_retries"),
                "axi5_transfer_attempt": tx.get("axi5_transfer_attempt"),
                "axi5_logical_op_id": tx.get("axi5_logical_op_id"),
                "axi5_value_before": tx.get("axi5_value_before"),
                "axi5_value_after": tx.get("axi5_value_after"),
                "axi5_operand": tx.get("axi5_operand"),
                "completed_ok": tx.get("completed_ok"),
                "completed_err": tx.get("completed_err"),
                "axis_app_effects": tx.get("axis_app_effects"),
                "axi5_atomic_effects": tx.get("axi5_atomic_effects"),
                "fate_a": tx.get("fate_a"),
                "fate_d": tx.get("fate_d"),
                "knowledge_d": tx.get("knowledge_d"),
                "proto_state": tx.get("proto_state"),
                "latency_ns": tx.get("latency_ns"),
                "t_created_ns": tx.get("t_created_ns"),
                "t_axi_accepted_ns": tx.get("t_axi_accepted_ns"),
                "t_pack_ready_ns": tx.get("t_pack_ready_ns"),
                "t_tx_start_ns": tx.get("t_tx_start_ns"),
                "t_tx_half_ns": tx.get("t_tx_half_ns"),
                "t_tx_finish_ns": tx.get("t_tx_finish_ns"),
                "t_remote_deliver_ns": tx.get("t_remote_deliver_ns"),
                "t_commit_ns": tx.get("t_commit_ns"),
                "t_completion_ns": tx.get("t_completion_ns"),
                "replay_count": tx.get("replay_count"),
                "transport_flits": tx.get("transport_flits"),
            }
        )
    row["transactions"] = commits
    if commits:
        row["effect_ns"] = commits[0].get("t_commit_ns")
        row["completion_ns"] = commits[0].get("t_completion_ns")
        row["latency_ns"] = commits[0].get("latency_ns")
    return row


def pair_table(rows: list[dict], group: str) -> list[dict]:
    by = {}
    for row in rows:
        if row["group"] != group or row.get("fault") not in (None, "none"):
            continue
        key = (row["delivery"], row["payload"], row["name"].split("_f5_")[-1] if False else row["name"])
        by.setdefault((row["delivery"], row["payload"]), {})[row["format"]] = row
    # The sweep names encode delivery and payload. Match f5/f6 by stripping the format token.
    grouped = {}
    for row in rows:
        if row["group"] != group:
            continue
        key = row["name"].replace(f"_f{row['format']}_", "_fX_")
        grouped.setdefault(key, {})[row["format"]] = row
    out = []
    for key, pair in sorted(grouped.items()):
        a = pair.get(5)
        b = pair.get(6)
        if not a or not b:
            continue
        def num(row, field):
            value = row.get(field)
            return value if isinstance(value, (int, float)) else None
        la = num(a, "latency_ns")
        lb = num(b, "latency_ns")
        ea = num(a, "effect_ns")
        eb = num(b, "effect_ns")
        out.append(
            {
                "key": key,
                "payload": a["payload"],
                "delivery": a["delivery"],
                "pass_f5": a["pass"],
                "pass_f6": b["pass"],
                "flits_f5": a.get("format_flits_sent"),
                "flits_f6": b.get("format_flits_sent"),
                "pad_f5": a.get("format_pad_bytes"),
                "pad_f6": b.get("format_pad_bytes"),
                "latency_f5": la,
                "latency_f6": lb,
                "latency_delta_f6_minus_f5": None if la is None or lb is None else lb - la,
                "effect_f5": ea,
                "effect_f6": eb,
                "effect_delta_f6_minus_f5": None if ea is None or eb is None else eb - ea,
            }
        )
    return out


def main() -> int:
    if not BIN.exists():
        raise SystemExit("build/ucie_sim missing")
    OUT.mkdir(parents=True, exist_ok=True)
    cfg_dir = OUT / "configs"
    run_dir = OUT / "runs"
    cfg_dir.mkdir(exist_ok=True)
    state = git_state()
    (OUT / "code_state.json").write_text(json.dumps(state, indent=2) + "\n")
    rows = []
    for cell in cells():
        row = run_cell(cell, cfg_dir, run_dir)
        rows.append(row)
        print(
            f"{row['name']}: pass={row['pass']} flits={row.get('format_flits_sent')} "
            f"lat={row.get('latency_ns')} effect={row.get('effect_ns')}"
        )
    summary = {
        "code_state": state,
        "n": len(rows),
        "n_pass": sum(1 for r in rows if r["pass"]),
        "failed": [r["name"] for r in rows if not r["pass"]],
        "mm_write_pairs": pair_table(rows, "mm_write_sweep"),
        "rows": rows,
    }
    # No-constant-bonus check: a write whose protocol payload fits both first
    # halves must not grow a format-dependent offset. 16 user bytes + 8 byte
    # bridge header = 24 protocol bytes, inside both 120 and 124.
    bonus = []
    for item in summary["mm_write_pairs"]:
        if item["payload"] == 16 and item["delivery"] == "half":
            delta = item["latency_delta_f6_minus_f5"]
            bonus.append({"payload": 16, "delivery": "half", "delta_ns": delta})
            if delta is None or abs(delta) > 1.0:
                summary["constant_bonus_invariant"] = False
            else:
                summary["constant_bonus_invariant"] = True
    summary["constant_bonus_checks"] = bonus
    (OUT / "summary.json").write_text(json.dumps(summary, indent=2) + "\n")
    commands = OUT / "commands.sh"
    commands.write_text(
        "#!/bin/sh\n" + "\n".join(" ".join(r["command"]) for r in rows if r.get("command")) + "\n"
    )
    print(f"pass {summary['n_pass']}/{summary['n']} failed={summary['failed']}")
    return 0 if summary["n_pass"] == summary["n"] and summary.get("constant_bonus_invariant", False) else 1


if __name__ == "__main__":
    raise SystemExit(main())
