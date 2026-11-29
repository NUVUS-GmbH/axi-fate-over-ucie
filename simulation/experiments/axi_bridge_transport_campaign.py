#!/usr/bin/env python3
"""Phase 2 packing and latency runs.

Writes only simulation/results/v05_phase2. Does not delete historical trees.
Passing cells are model results. They do not change a requirement to verified.
Latency deltas are recorded. They are not pass/fail expectations.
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
TRANSPORT = ROOT / "build" / "ucie_axi_bridge_transport_study"
BASE_CFG = (ROOT / "configs" / "automotive.yaml").read_text()
OUT = ROOT / "simulation" / "results" / "v05_phase2"
PROFILE_DIR = ROOT / "configs" / "profiles" / "axi_bridge"

HISTORICAL_PAYLOADS = [16, 112, 113, 116, 117, 228, 229, 242, 243, 500]
BRIDGE_PROFILES = [
    "v05_format6_zero_optional",
    "study_format6_use_capacity",
    "study_format5_compare",
]
OPAQUE_PROFILES = [
    "opaque_format6_zero",
    "opaque_format6_use",
    "opaque_format5",
]


def parse_format_block(text: str) -> dict:
    fields = {}
    in_format = False
    for raw in text.splitlines():
        line = raw.split("#", 1)[0].rstrip()
        if not line.strip():
            continue
        if not line.startswith(" "):
            in_format = line.startswith("format:")
            continue
        if not in_format or ":" not in line:
            continue
        key, value = line.strip().split(":", 1)
        fields[key.strip()] = value.strip()
    return fields


def write_cfg(path: Path, fields: dict) -> None:
    lines = ["format:"]
    for key, value in fields.items():
        if isinstance(value, bool):
            rendered = "true" if value else "false"
        else:
            rendered = str(value)
        lines.append(f"  {key}: {rendered}")
    path.write_text(BASE_CFG + "\n" + "\n".join(lines) + "\n")


def git_state() -> dict:
    rev = subprocess.run(["git", "rev-parse", "HEAD"], cwd=ROOT, capture_output=True, text=True)
    status = subprocess.run(["git", "status", "--short"], cwd=ROOT, capture_output=True, text=True)
    return {"head": rev.stdout.strip(), "status_short": status.stdout}


def result_is_stale(result_path: Path, started_at: float) -> bool:
    if not result_path.exists():
        return False
    return result_path.stat().st_mtime + 0.05 < started_at


def boundaries(profile: dict) -> list[int]:
    values = [
        16,
        500,
        int(profile["max_application_first_half"]) - 1,
        int(profile["max_application_first_half"]),
        int(profile["max_application_first_half"]) + 1,
        int(profile["max_application_one_flit"]) - 1,
        int(profile["max_application_one_flit"]),
        int(profile["max_application_one_flit"]) + 1,
    ]
    out = []
    for value in values:
        if value > 0 and value not in out:
            out.append(value)
    return out


def add_cell(cells: list, name: str, group: str, fields: dict, payload: int, **extra) -> None:
    cell = {
        "name": name,
        "group": group,
        "payload": payload,
        "expect_pass": extra.pop("expect_pass", True),
        "fields": dict(fields),
    }
    cell["fields"]["data_bytes"] = payload
    cell["fields"].update(extra)
    cells.append(cell)


def build_cells(derived: dict) -> list[dict]:
    by_name = {item["name"]: item for item in derived["profiles"]}
    cells = []
    bridge_payloads = []
    for name in BRIDGE_PROFILES:
        for payload in boundaries(by_name[name]):
            if payload not in bridge_payloads:
                bridge_payloads.append(payload)
    bridge_payloads.sort()
    for name in BRIDGE_PROFILES:
        base = parse_format_block((PROFILE_DIR / f"{name}.yaml").read_text())
        for payload in bridge_payloads:
            add_cell(cells, f"{name}_p{payload}", "v05_sweep", base, payload)
    for name in OPAQUE_PROFILES:
        base = parse_format_block((PROFILE_DIR / f"{name}.yaml").read_text())
        for payload in HISTORICAL_PAYLOADS:
            add_cell(cells, f"{name}_p{payload}", "opaque_sweep", base, payload)
    for name in BRIDGE_PROFILES:
        base = parse_format_block((PROFILE_DIR / f"{name}.yaml").read_text())
        profile = by_name[name]
        over = int(profile["max_application_one_flit"]) + 1
        add_cell(
            cells,
            f"pressure_{name}",
            "pressure",
            base,
            over,
            buffer_mode="flit_slots",
            buffer_flits=2,
            outstanding=4,
            credit_hold_ns=30,
            expect_pressure=True,
        )
        add_cell(
            cells,
            f"replay_{name}",
            "replay",
            base,
            over,
            fault="crc0_data",
            outstanding=1,
            single_inflight=True,
        )
        add_cell(
            cells,
            f"slots4_{name}",
            "resources",
            base,
            16,
            buffer_mode="flit_slots",
            buffer_flits=4,
        )
        add_cell(
            cells,
            f"wire1024_{name}",
            "resources",
            base,
            16,
            buffer_mode="wire_bytes",
            budget_bytes=1024,
        )
        add_cell(
            cells,
            f"wire700_{name}",
            "resources",
            base,
            16,
            buffer_mode="wire_bytes",
            budget_bytes=700,
        )
        add_cell(
            cells,
            f"strict700_{name}",
            "resources",
            base,
            16,
            buffer_mode="usable_strict",
            budget_bytes=700,
        )
        add_cell(
            cells,
            f"atleast700_{name}",
            "resources",
            base,
            16,
            buffer_mode="usable_at_least",
            budget_bytes=700,
        )
        add_cell(
            cells,
            f"strict10_{name}",
            "budget_refuse",
            base,
            16,
            buffer_mode="usable_strict",
            budget_bytes=10,
        )
    return cells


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
    row = {
        "name": cell["name"],
        "group": cell["group"],
        "payload": cell["payload"],
        "profile": cell["fields"].get("profile"),
        "format": int(cell["fields"].get("number", 0)),
        "optional_bytes": cell["fields"].get("optional_bytes"),
        "encoding": cell["fields"].get("bridge_encoding"),
        "delivery": cell["fields"].get("delivery"),
        "expect_pass": cell["expect_pass"],
        "command": cmd,
        "exit_code": proc.returncode,
    }
    if result_is_stale(result_path, started) or not result_path.exists():
        row["pass"] = False
        row["failures"] = ["missing or stale result.json"]
        return row
    data = json.loads(result_path.read_text())
    sim_pass = bool(data.get("pass")) and proc.returncode == 0
    row["sim_pass"] = sim_pass
    row["pass"] = (not sim_pass) if not cell["expect_pass"] else sim_pass
    if not cell["expect_pass"]:
        slots = data.get("format_effective_slots")
        row["pass"] = (not sim_pass) and slots == 0
    row["failures"] = data.get("failures") or []
    resources = data.get("resources") or {}
    for key in (
        "format_flits_sent",
        "format_protocol_bytes",
        "format_pad_bytes",
        "format_optional_ignored_bytes",
        "format_metadata_bytes",
        "format_accepted_per_slot",
        "format_raw_protocol_per_slot",
        "format_optional_ignored_per_slot",
        "format_first_half_accepted",
        "format_effective_slots",
        "format_effective_wire_bytes",
        "format_effective_protocol_bytes",
        "format_effective_application_bytes",
        "format_application_per_slot",
        "format_budget_rounding",
        "format_budgeted",
        "format_v05_provision_header",
        "fdi_protocol_retrain_requests",
        "credits_consumed",
        "credits_returned",
        "credit_depth",
        "retrain_events",
    ):
        row[key] = data.get(key)
    for key in (
        "stall_credit_ns",
        "stall_retry_cap_ns",
        "stall_tx_slot_ns",
        "stall_events",
        "peak_credits_held",
        "peak_retry_slots",
        "peak_occupied_protocol_bytes",
        "peak_occupied_application_bytes",
        "peak_occupied_metadata_bytes",
        "peak_occupied_optional_ignored_bytes",
        "peak_allocated_protocol_bytes",
        "peak_allocated_raw_protocol_bytes",
        "peak_allocated_wire_bytes",
    ):
        row[key] = resources.get(key)
    txs = data.get("transactions") or []
    if txs:
        row["latency_ns"] = txs[0].get("latency_ns")
        row["completion_ns"] = txs[0].get("t_completion_ns")
        row["effect_ns"] = txs[0].get("t_commit_ns")
        row["t_pack_ready_ns"] = txs[0].get("t_pack_ready_ns")
        row["t_tx_start_ns"] = txs[0].get("t_tx_start_ns")
        row["t_tx_half_ns"] = txs[0].get("t_tx_half_ns")
        row["t_tx_finish_ns"] = txs[0].get("t_tx_finish_ns")
        row["t_integrity_ns"] = txs[0].get("t_integrity_ns")
        row["t_remote_deliver_ns"] = txs[0].get("t_remote_deliver_ns")
        row["t_completion_ns"] = txs[0].get("t_completion_ns")
        row["replay_count"] = txs[0].get("replay_count")
        row["transport_flits"] = txs[0].get("transport_flits")
    checks = []
    if row.get("delivery") != "full":
        checks.append("delivery is not full")
    if data.get("fdi_protocol_retrain_requests") not in (0, None):
        checks.append("streaming path requested FDI retrain")
    if data.get("credits_consumed") != data.get("credits_returned"):
        checks.append("credits were not conserved")
    ignored_each = data.get("format_optional_ignored_per_slot") or 0
    ignored_total = data.get("format_optional_ignored_bytes") or 0
    flits = data.get("format_flits_sent") or 0
    if ignored_each == 0:
        if ignored_total != 0:
            checks.append("optional bytes were counted on a profile that accepts them")
    elif ignored_total % ignored_each != 0:
        checks.append("optional-zero total is not a whole number of flit regions")
    else:
        packed = ignored_total // ignored_each
        if packed > flits:
            checks.append("more optional-zero regions than transmitted flits")
        if row.get("replay_count") in (0, None) and cell["group"] != "budget_refuse" and packed != flits:
            checks.append("optional-zero bytes do not match one ignored region per sent flit")
    if cell["group"] == "budget_refuse":
        if data.get("format_budget_rounding") != "refused" or data.get("format_effective_slots") != 0:
            checks.append("strict budget below one slot did not refuse")
        if data.get("transactions"):
            checks.append("refused budget still issued traffic")
    if checks:
        row["pass"] = False
        row["failures"] = list(row["failures"]) + checks
    row["accounting_checks"] = checks
    return row


def mechanism(delta_ns, flit_delta, wire_ns: float) -> str:
    if delta_ns is None or flit_delta is None:
        return "not_measured"
    if flit_delta == 0 and abs(delta_ns) < 0.6:
        return "no_flit_count_change"
    if flit_delta != 0 and abs(delta_ns - flit_delta * wire_ns) < 0.6:
        return "full_flit_link_serialization"
    return "residual_not_explained_by_flit_count"


def pair_rows(rows: list[dict], group: str, names: list[str]) -> list[dict]:
    by_payload = {}
    for row in rows:
        if row["group"] != group or row["profile"] not in names:
            continue
        by_payload.setdefault(row["payload"], {})[row["profile"]] = row
    out = []
    wire_ns = 4.0
    for payload, present in sorted(by_payload.items()):
        if any(name not in present for name in names):
            continue
        zero, use, fmt5 = (present[name] for name in names)
        def delta(a, b, field):
            av = a.get(field)
            bv = b.get(field)
            if not isinstance(av, (int, float)) or not isinstance(bv, (int, float)):
                return None
            return av - bv
        flit_use_minus_zero = delta(use, zero, "format_flits_sent")
        lat_use_minus_zero = delta(use, zero, "completion_ns")
        flit_zero_minus_f5 = delta(zero, fmt5, "format_flits_sent")
        lat_zero_minus_f5 = delta(zero, fmt5, "completion_ns")
        flit_use_minus_f5 = delta(use, fmt5, "format_flits_sent")
        lat_use_minus_f5 = delta(use, fmt5, "completion_ns")
        out.append(
            {
                "payload": payload,
                "completion_zero_or_opaque_zero": zero.get("completion_ns"),
                "completion_use": use.get("completion_ns"),
                "completion_format5": fmt5.get("completion_ns"),
                "flits_zero_or_opaque_zero": zero.get("format_flits_sent"),
                "flits_use": use.get("format_flits_sent"),
                "flits_format5": fmt5.get("format_flits_sent"),
                "use_minus_zero_ns": lat_use_minus_zero,
                "zero_minus_format5_ns": lat_zero_minus_f5,
                "use_minus_format5_ns": lat_use_minus_f5,
                "mechanism_use_minus_zero": mechanism(lat_use_minus_zero, flit_use_minus_zero, wire_ns),
                "mechanism_zero_minus_format5": mechanism(lat_zero_minus_f5, flit_zero_minus_f5, wire_ns),
                "mechanism_use_minus_format5": mechanism(lat_use_minus_f5, flit_use_minus_f5, wire_ns),
            }
        )
    return out


def unresolved_half_table(derived: dict) -> list[dict]:
    by_name = {item["name"]: item for item in derived["profiles"]}
    rows = []
    index = {}
    for name in ("opaque_format6_use", "opaque_format5", "opaque_format6_zero"):
        index[name] = {item["application"]: item for item in by_name[name]["payloads"]}
    for payload in HISTORICAL_PAYLOADS:
        use = index["opaque_format6_use"][payload]
        fmt5 = index["opaque_format5"][payload]
        zero = index["opaque_format6_zero"][payload]
        rows.append(
            {
                "payload": payload,
                "status": "unresolved_cancel_lifecycle",
                "exercised_in_sim": False,
                "half_use_minus_format5_ps": use["eligible_half_unresolved_ps"] - fmt5["eligible_half_unresolved_ps"],
                "full_use_minus_format5_ps": use["eligible_full_ps"] - fmt5["eligible_full_ps"],
                "half_zero_minus_format5_ps": zero["eligible_half_unresolved_ps"] - fmt5["eligible_half_unresolved_ps"],
                "full_zero_minus_format5_ps": zero["eligible_full_ps"] - fmt5["eligible_full_ps"],
                "half_use_completes_first": use["completes_on_first_half_unresolved"],
                "half_format5_completes_first": fmt5["completes_on_first_half_unresolved"],
                "half_zero_completes_first": zero["completes_on_first_half_unresolved"],
            }
        )
    return rows


def resource_note(rows: list[dict]) -> list[dict]:
    notes = []
    grouped = {}
    for row in rows:
        if row["group"] != "resources":
            continue
        kind = row["name"].split("_v05_")[0].split("_study_")[0].split("_opaque_")[0]
        # name is slots4_<profile>
        prefix = row["name"].rsplit("_", 1)[0]
        # profiles contain underscores, so split on known profile names
        for profile in BRIDGE_PROFILES:
            if row["name"].endswith(profile):
                kind = row["name"][: -(len(profile) + 1)]
                grouped.setdefault(kind, {})[profile] = row
    for kind, present in sorted(grouped.items()):
        if len(present) < 3:
            continue
        wires = {name: row.get("format_effective_wire_bytes") for name, row in present.items()}
        accepted = {name: row.get("format_effective_protocol_bytes") for name, row in present.items()}
        raw = {name: row.get("peak_allocated_raw_protocol_bytes") for name, row in present.items()}
        application = {name: row.get("format_effective_application_bytes") for name, row in present.items()}
        notes.append(
            {
                "comparison": kind,
                "requested_note": "see cell budget or slot count",
                "effective_wire_bytes": wires,
                "effective_accepted_protocol_bytes": accepted,
                "peak_allocated_raw_protocol_bytes": raw,
                "effective_application_bytes": application,
                "wire_bytes_equal": len(set(wires.values())) == 1,
                "accepted_protocol_equal": len(set(accepted.values())) == 1,
                "application_bytes_equal": len(set(application.values())) == 1,
                "equal_bytes_claim": False,
            }
        )
    return notes


def main() -> int:
    if not BIN.exists() or not TRANSPORT.exists():
        raise SystemExit("build the simulator and ucie_axi_bridge_transport_study first")
    if OUT.exists():
        shutil.rmtree(OUT)
    OUT.mkdir(parents=True)
    cfg_dir = OUT / "configs"
    run_dir = OUT / "runs"
    cfg_dir.mkdir()
    run_dir.mkdir()
    derived_path = OUT / "derived_geometry.json"
    subprocess.run([str(TRANSPORT), "--dump", str(derived_path)], cwd=ROOT, check=True)
    derived = json.loads(derived_path.read_text())
    # The payload sweep is large. Keep the profile headers beside a slim copy.
    slim = []
    for profile in derived["profiles"]:
        item = {key: value for key, value in profile.items() if key != "payloads"}
        item["payload_count"] = len(profile["payloads"])
        slim.append(item)
    (OUT / "derived_profiles.json").write_text(json.dumps({"profiles": slim, "flit_wire_ps": derived["flit_wire_ps"], "half_wire_ps": derived["half_wire_ps"], "credit_model": derived["credit_model"], "early_credit_return": derived["early_credit_return"]}, indent=2) + "\n")
    state = git_state()
    (OUT / "code_state.json").write_text(json.dumps(state, indent=2) + "\n")
    cells = build_cells(derived)
    rows = []
    for cell in cells:
        row = run_cell(cell, cfg_dir, run_dir)
        rows.append(row)
        print(f"{row['name']}: pass={row['pass']} flits={row.get('format_flits_sent')} completion={row.get('completion_ns')}")
    summary = {
        "code_state": state,
        "n": len(rows),
        "n_pass": sum(1 for row in rows if row["pass"]),
        "failed": [row["name"] for row in rows if not row["pass"]],
        "requirement_status": "unchanged; passing runs are not verification",
        "credit_model": "study_one_per_transport_flit",
        "early_credit_return": "not_defined",
        "half_delivery": "not_exercised; cancellation lifecycle unresolved",
        "v05_pairs": pair_rows(rows, "v05_sweep", BRIDGE_PROFILES),
        "opaque_pairs": pair_rows(rows, "opaque_sweep", OPAQUE_PROFILES),
        "unresolved_half_model_opaque": unresolved_half_table(derived),
        "resource_comparisons": resource_note(rows),
        "rows": rows,
    }
    (OUT / "summary.json").write_text(json.dumps(summary, indent=2) + "\n")
    commands = ["#!/bin/sh", "set -eu", f"cd {ROOT}", "cmake -S . -B build", "cmake --build build -j"]
    commands.append(f"{TRANSPORT} --dump {derived_path}")
    for row in rows:
        if row.get("command"):
            commands.append(" ".join(row["command"]))
    (OUT / "reproduce.sh").write_text("\n".join(commands) + "\n")
    os.chmod(OUT / "reproduce.sh", 0o755)
    trace_dir = OUT / "traces"
    trace_dir.mkdir()
    wanted = []
    for profile in derived["profiles"]:
        if profile["name"] not in BRIDGE_PROFILES:
            continue
        for payload in (
            profile["max_application_first_half"],
            profile["max_application_one_flit"],
            profile["max_application_one_flit"] + 1,
        ):
            wanted.append(f"{profile['name']}_p{payload}")
    for payload in (229, 242):
        for name in OPAQUE_PROFILES:
            wanted.append(f"{name}_p{payload}")
    wanted += [f"pressure_{name}" for name in BRIDGE_PROFILES]
    wanted += [f"replay_{name}" for name in BRIDGE_PROFILES]
    for name in wanted:
        src = run_dir / name
        if not src.exists():
            continue
        dest = trace_dir / name
        dest.mkdir()
        for filename in ("result.json", "trace.txt"):
            source = src / filename
            if not source.exists():
                continue
            if filename == "trace.txt" and source.stat().st_size > 200_000:
                text = source.read_text(errors="replace").splitlines()
                (dest / "trace_head.txt").write_text("\n".join(text[:200]) + "\n")
            else:
                shutil.copy2(source, dest / filename)
    print(f"pass {summary['n_pass']}/{summary['n']} failed={summary['failed']}")
    return 0 if summary["n_pass"] == summary["n"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
