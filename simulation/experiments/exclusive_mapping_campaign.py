"""Exclusive-ID mapping experiment for Torsten's V0.8 TABLE rule.

Run from the repository root:

    python3 -m simulation.experiments.exclusive_mapping_campaign \
        --output simulation/results/v08_exclusive_mapping

The model is a requirements experiment. It does not execute UCIe, Synopsys IP,
or Tenstorrent RTL.
"""

from __future__ import annotations

import argparse
import csv
import json
from collections import defaultdict
from pathlib import Path

from simulation.model.exclusive_id_mapping import (
    PROFILE_BURST,
    PROFILE_CACHE,
    PROFILE_SIZE_BYTES,
    ExclusiveMonitor,
    MappingSystem,
    Operation,
)

ADDR = 0x1000
ADDR_Y = 0x2000
ADDR_FAR = 0x3000
INIT = 0x11111111
STORE = 0x22222222
INTERFERE = 0x33333333
ALIAS_DATA = 0x44444444
SRC_A = 0x1001
SRC_H = 0x1002
SRC_W = 0x1003
SRC_B = 0x1004
SRC_C = 0x1005
SRC_NEW = 0x9001
UNBOUNDED = 65536

PRIMARY_SCENARIOS = (
    "A_clean",
    "B_remap",
    "B_table_full",
    "C_interfere",
    "D_reuse",
    "E_abandon",
    "F_outstanding",
    "G_no_exclusive_support",
)
ADDITIONAL_SCENARIOS = ("H_alias_after_invalidation",)


def _op(
    op_id: str,
    source_id: int,
    kind: str,
    addr: int,
    exclusive: bool,
    data: int | None = None,
) -> Operation:
    return Operation(
        op_id=op_id,
        source_id=source_id,
        kind=kind,
        addr=addr,
        exclusive=exclusive,
        data=data,
    )


def _pair(system: MappingSystem, op: Operation) -> str:
    return system.accept(op)


def _finish(system: MappingSystem, op: Operation, status: str) -> None:
    if status == "accepted":
        system.respond(op.op_id)


def scenario_a_clean(system: MappingSystem) -> dict:
    system.init_memory(ADDR, INIT)
    read = _op("ar", SRC_A, "read", ADDR, True)
    write = _op("aw", SRC_A, "write", ADDR, True, STORE)
    _finish(system, read, _pair(system, read))
    _finish(system, write, _pair(system, write))
    return _exclusive_meta(
        "A_clean",
        "Clean exclusive pair. No other access between the read response and the write.",
        read.op_id,
        write.op_id,
    )


def scenario_b_remap(system: MappingSystem) -> dict:
    system.init_memory(ADDR, INIT)
    read = _op("ar", SRC_A, "read", ADDR, True)
    hold = _op("hold", SRC_H, "read", ADDR_FAR, False)
    write = _op("aw", SRC_A, "write", ADDR, True, STORE)
    _finish(system, read, _pair(system, read))
    hold_status = system.accept(hold)
    write_status = system.accept(write)
    _finish(system, write, write_status)
    _finish(system, hold, hold_status)
    return _exclusive_meta(
        "B_remap",
        "After the exclusive read completes, one other source holds the former TID if the allocator released it.",
        read.op_id,
        write.op_id,
    )


def scenario_b_table_full(system: MappingSystem) -> dict:
    system.init_memory(ADDR, INIT)
    read = _op("ar", SRC_A, "read", ADDR, True)
    write = _op("aw", SRC_A, "write", ADDR, True, STORE)
    _finish(system, read, _pair(system, read))
    holders: list[Operation] = []
    index = 0
    while True:
        holder = _op(
            f"h{index}",
            0x5000 + index,
            "read",
            0x80000 + index * 0x1000,
            False,
        )
        status = system.accept(holder)
        if status == "backpressure":
            break
        holders.append(holder)
        index += 1
        if index > system.table_size:
            raise RuntimeError("table did not reach backpressure")
    _finish(system, write, system.accept(write))
    for holder in holders:
        system.respond(holder.op_id)
    return _exclusive_meta(
        "B_table_full",
        "Every TID is held before the exclusive write. A full table stalls a new binding; it does not by itself change an ID.",
        read.op_id,
        write.op_id,
    )


def scenario_c_interfere(system: MappingSystem) -> dict:
    system.init_memory(ADDR, INIT)
    read = _op("ar", SRC_A, "read", ADDR, True)
    foreign = _op("ww", SRC_W, "write", ADDR, False, INTERFERE)
    write = _op("aw", SRC_A, "write", ADDR, True, STORE)
    _finish(system, read, _pair(system, read))
    _finish(system, foreign, _pair(system, foreign))
    _finish(system, write, _pair(system, write))
    return _exclusive_meta(
        "C_interfere",
        "A normal write to the same address separates the pair. No extra holder keeps the old TID busy.",
        read.op_id,
        write.op_id,
    )


def scenario_d_reuse(system: MappingSystem) -> dict:
    system.init_memory(ADDR, INIT)
    system.init_memory(ADDR_Y, 0)
    read = _op("ar", SRC_A, "read", ADDR, True)
    other = _op("br", SRC_B, "read", ADDR_Y, True)
    write = _op("aw", SRC_A, "write", ADDR, True, STORE)
    _finish(system, read, _pair(system, read))
    _finish(system, other, _pair(system, other))
    _finish(system, write, _pair(system, write))
    return _exclusive_meta(
        "D_reuse",
        "Source B performs an exclusive read after A's read has completed. A's matching write follows.",
        read.op_id,
        write.op_id,
    )


def scenario_e_abandon(system: MappingSystem) -> dict:
    count = 4 if system.variant == "A" else system.table_size
    last_addr = 0
    for index in range(count):
        addr = 0xA000 + index * 0x1000
        last_addr = addr
        system.init_memory(addr, 0x10 + index)
        read = _op(f"ar{index}", 0x8000 + index, "read", addr, True)
        _finish(system, read, _pair(system, read))
    probe = _op("probe", SRC_NEW, "write", last_addr, True, 0xAB)
    _finish(system, probe, system.accept(probe))
    continued = _op("old", 0x8000, "read", 0xA000, False)
    _finish(system, continued, system.accept(continued))
    meta = _exclusive_meta(
        "E_abandon",
        "Exclusive reads with no matching write, then a new source and the first source.",
        f"ar{count - 1}",
        "probe",
    )
    meta["claim"] = "abandon"
    meta["abandoned_reads"] = count
    return meta


def scenario_f_outstanding(system: MappingSystem) -> dict:
    system.init_memory(ADDR, INIT)
    system.init_memory(ADDR_Y, 0)
    first = _op("r1", SRC_A, "read", ADDR, False)
    second = _op("r2", SRC_A, "read", ADDR, False)
    write = _op("w1", SRC_A, "write", ADDR, False, STORE)
    other = _op("rb", SRC_B, "read", ADDR_Y, False)
    later = _op("rc", SRC_C, "read", ADDR_FAR, False)
    for item in (first, second, write, other):
        system.accept(item)
    system.respond(other.op_id)
    system.respond(first.op_id)
    system.respond(second.op_id)
    system.respond(write.op_id)
    _finish(system, later, system.accept(later))
    return {
        "scenario": "F_outstanding",
        "claim": "normal",
        "primary_read": None,
        "primary_write": None,
        "note": "Two reads and one write stay outstanding for one source, with another source interleaved.",
    }


def scenario_g_unsupported(system: MappingSystem) -> dict:
    system.init_memory(ADDR, INIT)
    read = _op("ar", SRC_A, "read", ADDR, True)
    write = _op("aw", SRC_A, "write", ADDR, True, STORE)
    _finish(system, read, _pair(system, read))
    _finish(system, write, _pair(system, write))
    meta = _exclusive_meta(
        "G_no_exclusive_support",
        "Separate target that ignores AxLOCK. Not used for reservation checks.",
        read.op_id,
        write.op_id,
    )
    meta["claim"] = "unsupported"
    return meta


def scenario_h_alias(system: MappingSystem) -> dict:
    system.init_memory(ADDR, INIT)
    read = _op("ar", SRC_A, "read", ADDR, True)
    foreign = _op("ww", SRC_W, "write", ADDR, False, INTERFERE)
    other = _op("br", SRC_B, "read", ADDR, True)
    write = _op("aw", SRC_A, "write", ADDR, True, ALIAS_DATA)
    _finish(system, read, _pair(system, read))
    _finish(system, foreign, _pair(system, foreign))
    _finish(system, other, _pair(system, other))
    _finish(system, write, _pair(system, write))
    meta = _exclusive_meta(
        "H_alias_after_invalidation",
        "Additional sequence. A's reservation is invalidated, then B exclusive-reads the same address on whatever TID the allocator gives B.",
        read.op_id,
        write.op_id,
    )
    meta["additional"] = True
    return meta


def _exclusive_meta(name: str, note: str, read_id: str, write_id: str) -> dict:
    return {
        "scenario": name,
        "claim": "exclusive_pair",
        "primary_read": read_id,
        "primary_write": write_id,
        "note": note,
        "additional": name in ADDITIONAL_SCENARIOS,
    }


SCENARIOS = {
    "A_clean": scenario_a_clean,
    "B_remap": scenario_b_remap,
    "B_table_full": scenario_b_table_full,
    "C_interfere": scenario_c_interfere,
    "D_reuse": scenario_d_reuse,
    "E_abandon": scenario_e_abandon,
    "F_outstanding": scenario_f_outstanding,
    "G_no_exclusive_support": scenario_g_unsupported,
    "H_alias_after_invalidation": scenario_h_alias,
}


def _events(system: MappingSystem, kind: str) -> list[dict]:
    return [event for event in system.events if event["kind"] == kind]


def _by_op(events: list[dict]) -> dict[str, dict]:
    return {event["op_id"]: event for event in events if "op_id" in event}


def check_assertions(system: MappingSystem) -> list[dict]:
    checks: list[dict] = []

    def record(name: str, passed: bool, detail: str) -> None:
        checks.append({"id": name, "passed": passed, "detail": detail})

    requests = _events(system, "request_accepted")
    responses = _events(system, "response_accepted")
    request_ids = [event["op_id"] for event in requests]
    response_ids = [event["op_id"] for event in responses]
    record(
        "no_silent_drop",
        set(request_ids) == set(response_ids)
        and len(request_ids) == len(response_ids)
        and set(request_ids).isdisjoint(system.backpressured),
        f"accepted={len(request_ids)} responded={len(response_ids)} backpressured={len(system.backpressured)}",
    )
    id_ok = all(event["restored_source_id"] == event["source_id"] for event in responses)
    record("response_source_id", id_ok, "restored source ID matches the accepted operation")

    order_ok = True
    accepted_order: dict[tuple[int, str], list[str]] = defaultdict(list)
    responded_order: dict[tuple[int, str], list[str]] = defaultdict(list)
    for event in requests:
        accepted_order[(event["source_id"], event["channel"])].append(event["op_id"])
    for event in responses:
        responded_order[(event["source_id"], event["channel"])].append(event["op_id"])
    if accepted_order != responded_order:
        order_ok = False
    record("same_channel_response_order", order_ok, "R and W ordered separately per source ID")

    release_ok = True
    release_detail = system.policy
    if system.policy == "outstanding_only":
        if _events(system, "map_retain_at_zero"):
            release_ok = False
            release_detail = "retain event under outstanding-only policy"
        for event in responses:
            if event["outstanding_after"] > 0 and event["released"]:
                release_ok = False
            if event["outstanding_after"] == 0 and not event["released"]:
                release_ok = False
    else:
        if _events(system, "map_release"):
            release_ok = False
            release_detail = "release event under retain policy"
        for event in responses:
            if event["released"] or not event["binding_retained"]:
                release_ok = False
    record("binding_lifetime_policy", release_ok, release_detail)

    bound: dict[int, int] = {}
    stable = True
    for event in system.events:
        kind = event["kind"]
        source = event.get("source_id")
        tid = event.get("target_id")
        if kind == "map_alloc" and source is not None:
            if source in bound or tid in bound.values():
                stable = False
            bound[source] = tid
        elif kind == "map_hit":
            if bound.get(source) != tid:
                stable = False
        elif kind == "map_release":
            if bound.get(source) != tid:
                stable = False
            bound.pop(source, None)
    record("no_conflicting_alloc_while_bound", stable, "one live binding per source and TID")

    replay = ExclusiveMonitor(supported=system.exclusive_support, mode=system.monitor_mode)
    for event in system.events:
        if event["kind"] == "memory_init":
            replay.memory[event["addr"]] = event["value"]
    replay_ok = True
    replay_detail = "target-visible replay matches recorded responses"
    for event in requests:
        observed = replay.observe(
            target_id=event["target_id"],
            kind=event["kind_op"],
            addr=event["addr"],
            exclusive=event["exclusive"],
            data=event["data"],
            size_bytes=event["size_bytes"],
            beats=event["beats"],
            burst=event["burst"],
            cache=event["cache"],
        )
        if (
            observed.response != event["response_at_target"]
            or observed.updated != event["updated"]
            or observed.memory_after != event["memory_after"]
            or observed.monitor_after != event["monitor_after"]
        ):
            replay_ok = False
            replay_detail = event["op_id"]
            break
    record("monitor_contract_replay", replay_ok, replay_detail)

    memory_ok = True
    memory_detail = "exclusive memory rules"
    for event in requests:
        if event["kind_op"] != "write":
            continue
        if event["exclusive"] and system.exclusive_support:
            if event["response_at_target"] == "OKAY" and event["memory_before"] != event["memory_after"]:
                memory_ok = False
            if event["response_at_target"] == "EXOKAY" and event["memory_after"] != event["data"]:
                memory_ok = False
            if event["response_at_target"] not in {"OKAY", "EXOKAY"}:
                memory_ok = False
        elif event["exclusive"] and not system.exclusive_support:
            if event["response_at_target"] != "OKAY" or event["memory_after"] != event["data"]:
                memory_ok = False
        elif event["memory_after"] != event["data"] or not event["updated"]:
            memory_ok = False
    record("exclusive_memory_effect", memory_ok, memory_detail)
    return checks


def _foreign_use(system: MappingSystem, read_event: dict, write_event: dict) -> bool:
    for event in system.events:
        if event["index"] <= read_event["index"] or event["index"] >= write_event["index"]:
            continue
        if event["kind"] != "request_accepted":
            continue
        if event["target_id"] == read_event["target_id"] and event["source_id"] != read_event["source_id"]:
            return True
    return False


def _classify_write(
    system: MappingSystem, write_event: dict | None, backpressured: bool
) -> dict:
    if backpressured or write_event is None:
        return {
            "outcome_class": "backpressured",
            "endpoint_ids_equal": None,
            "tid_used_by_other_source": None,
            "response": None,
            "updated": None,
            "read_tid": None,
            "write_tid": None,
            "read_outstanding_after": None,
            "memory_before": None,
            "memory_after": None,
            "oracle_response": None,
            "oracle_updated": None,
        }
    reads = [
        event
        for event in _events(system, "request_accepted")
        if event["source_id"] == write_event["source_id"]
        and event["exclusive"]
        and event["kind_op"] == "read"
        and event["addr"] == write_event["addr"]
        and event["index"] < write_event["index"]
    ]
    read_event = reads[-1] if reads else None
    read_response = None
    if read_event is not None:
        matching = [
            event
            for event in _events(system, "response_accepted")
            if event["op_id"] == read_event["op_id"]
        ]
        read_response = matching[-1] if matching else None
    foreign = False if read_event is None else _foreign_use(system, read_event, write_event)
    endpoint_equal = None if read_event is None else read_event["target_id"] == write_event["target_id"]
    read_response_code = None if read_event is None else read_event["response_at_target"]
    if not system.exclusive_support:
        outcome = (
            "unsupported_target_update"
            if write_event["response_at_target"] == "OKAY" and write_event["updated"]
            else "contract_mismatch"
        )
    elif (
        write_event["response_at_target"] == write_event["oracle_response"]
        and write_event["updated"] == write_event["oracle_updated"]
    ):
        outcome = "exclusive_success" if write_event["response_at_target"] == "EXOKAY" else "correct_failure"
    elif write_event["response_at_target"] == "EXOKAY" and write_event["updated"] and not write_event["oracle_updated"]:
        outcome = "false_success"
    elif (
        write_event["response_at_target"] == "OKAY"
        and not write_event["updated"]
        and write_event["oracle_response"] == "EXOKAY"
    ):
        outcome = "avoidable_failure"
    else:
        outcome = "outcome_disagreement"
    subtype = None
    if outcome == "false_success" and read_event is None:
        subtype = "write_matched_another_sources_reservation"
    elif outcome in {"avoidable_failure", "false_success"}:
        if endpoint_equal is False and foreign:
            subtype = "endpoint_changed_and_tid_reused"
        elif endpoint_equal is False:
            subtype = "endpoint_id_changed"
        elif foreign:
            subtype = "tid_reused_by_other_source"
        else:
            subtype = "monitor_disagrees_without_tid_reuse"
    return {
        "outcome_class": outcome,
        "subtype": subtype,
        "endpoint_ids_equal": endpoint_equal,
        "tid_used_by_other_source": foreign,
        "response": write_event["response_at_target"],
        "updated": write_event["updated"],
        "read_tid": None if read_event is None else read_event["target_id"],
        "write_tid": write_event["target_id"],
        "read_outstanding_after": None
        if read_response is None
        else read_response["outstanding_after"],
        "memory_before": write_event["memory_before"],
        "memory_after": write_event["memory_after"],
        "oracle_response": write_event["oracle_response"],
        "oracle_updated": write_event["oracle_updated"],
        "read_response": read_response_code,
        "source_id": write_event["source_id"],
        "addr": write_event["addr"],
        "op_id": write_event["op_id"],
    }


def analyze(system: MappingSystem, meta: dict, *, role: str) -> dict:
    checks = check_assertions(system)
    requests = _by_op(_events(system, "request_accepted"))
    write_id = meta.get("primary_write")
    if not write_id:
        finding = {"outcome_class": None, "subtype": None}
    else:
        finding = _classify_write(
            system,
            requests.get(write_id),
            write_id in system.backpressured,
        )
    all_writes = []
    for event in _events(system, "request_accepted"):
        if event["exclusive"] and event["kind_op"] == "write":
            all_writes.append(_classify_write(system, event, False))
    bad = {"false_success", "avoidable_failure", "outcome_disagreement", "contract_mismatch"}
    bad_found = [item["outcome_class"] for item in all_writes if item["outcome_class"] in bad]
    if meta["claim"] == "unsupported":
        exclusive_result = "not_applicable"
    elif bad_found:
        exclusive_result = "not_held"
    elif meta["claim"] == "exclusive_pair" and finding.get("outcome_class") == "backpressured":
        # The write never reached the target, so this run neither confirms
        # the exclusive guarantee nor shows a wrong response.
        exclusive_result = "unresolved"
    else:
        exclusive_result = "held"
    counterexample = any(item in {"false_success", "avoidable_failure"} for item in bad_found)
    write_effects = sum(1 for event in _events(system, "request_accepted") if event["updated"])
    history = [
        {
            "index": event["index"],
            "kind": event["kind"],
            "op_id": event.get("op_id"),
            "source_id": event.get("source_id"),
            "target_id": event.get("target_id"),
            "outstanding": event.get("outstanding", event.get("outstanding_after")),
            "occupancy": event.get("occupancy"),
        }
        for event in system.events
        if event["kind"] in {"map_alloc", "map_hit", "map_release", "map_retain_at_zero", "map_backpressure"}
    ]
    return {
        "role": role,
        "variant": system.variant,
        "scenario": meta["scenario"],
        "claim": meta["claim"],
        "additional": bool(meta.get("additional", False)),
        "note": meta["note"],
        "policy": system.policy,
        "strategy": system.strategy,
        "monitor_mode": system.monitor_mode,
        "table_size": system.table_size,
        "exclusive_support": system.exclusive_support,
        "assertions_passed": all(item["passed"] for item in checks),
        "assertions": checks,
        "exclusive_result": exclusive_result,
        "counterexample": counterexample,
        "counterexample_class": finding["outcome_class"] if counterexample else None,
        "progress_limited": bool(system.backpressured),
        "primary": finding,
        "exclusive_writes": all_writes,
        "accepted_count": len(requests),
        "backpressure_count": len(system.backpressured),
        "backpressured_ops": list(system.backpressured),
        "write_effects": write_effects,
        "occupancy_end": system.table.occupancy(),
        "abandoned_reads": meta.get("abandoned_reads"),
        "allocation_history": history,
        "events": system.events,
    }


def _system(
    variant: str,
    table_size: int,
    strategy: str,
    monitor_mode: str,
    exclusive_support: bool,
) -> MappingSystem:
    policy = "retain" if variant in {"A", "C"} else "outstanding_only"
    return MappingSystem(
        variant=variant,
        policy=policy,
        table_size=table_size,
        strategy=strategy,
        exclusive_support=exclusive_support,
        monitor_mode=monitor_mode,
    )


def iter_plan() -> list[dict]:
    """Primary matrix plus the boundary and sensitivity runs needed to interpret it."""
    plan: list[dict] = []
    primary = list(PRIMARY_SCENARIOS) + list(ADDITIONAL_SCENARIOS)
    for scenario in primary:
        if scenario == "B_table_full":
            continue
        plan.append(
            {
                "variant": "A",
                "table_size": UNBOUNDED,
                "strategy": "lowest_free",
                "monitor_mode": "per_id",
                "scenario": scenario,
                "role": "primary",
            }
        )
    for size in (4, 256):
        for variant in ("B", "C"):
            for scenario in primary:
                plan.append(
                    {
                        "variant": variant,
                        "table_size": size,
                        "strategy": "lowest_free",
                        "monitor_mode": "per_id",
                        "scenario": scenario,
                        "role": "primary",
                    }
                )
    for size in (1, 2):
        plan.append(
            {
                "variant": "B",
                "table_size": size,
                "strategy": "lowest_free",
                "monitor_mode": "per_id",
                "scenario": "B_remap",
                "role": "boundary",
            }
        )
    for size in (4, 256):
        for scenario in ("A_clean", "B_remap"):
            plan.append(
                {
                    "variant": "B",
                    "table_size": size,
                    "strategy": "sequential",
                    "monitor_mode": "per_id",
                    "scenario": scenario,
                    "role": "sensitivity",
                }
            )
    for scenario in ("A_clean", "B_remap", "C_interfere", "D_reuse", "H_alias_after_invalidation"):
        plan.append(
            {
                "variant": "A",
                "table_size": UNBOUNDED,
                "strategy": "lowest_free",
                "monitor_mode": "single_latest",
                "scenario": scenario,
                "role": "sensitivity",
            }
        )
        plan.append(
            {
                "variant": "B",
                "table_size": 4,
                "strategy": "lowest_free",
                "monitor_mode": "single_latest",
                "scenario": scenario,
                "role": "sensitivity",
            }
        )
    return plan


def run_campaign(plan: list[dict] | None = None) -> list[dict]:
    runs: list[dict] = []
    for item in plan if plan is not None else iter_plan():
        support = item["scenario"] != "G_no_exclusive_support"
        system = _system(
            item["variant"],
            item["table_size"],
            item["strategy"],
            item["monitor_mode"],
            support,
        )
        meta = SCENARIOS[item["scenario"]](system)
        runs.append(analyze(system, meta, role=item["role"]))
    return runs


def config_document() -> dict:
    return {
        "experiment": "v08_exclusive_mapping",
        "kind": "requirements_model",
        "not_validated": ["UCIe transport", "Synopsys UCIe IP", "Tenstorrent RTL"],
        "transport": "error-free abstract request acceptance and response acceptance",
        "source_id_width_bits": 16,
        "source_ids_are_wider_than_tid": True,
        "v08_tid_width_bits": 8,
        "v08_table_entries_executed": 256,
        "reduced_table_entries_executed": [1, 2, 4],
        "reduced_table_is_a_test_parameter": True,
        "unbounded_control_entries": UNBOUNDED,
        "allocator_primary": "lowest numbered free TID",
        "allocator_sensitivity": "sequential next free TID, no preference for the previous TID",
        "policies": {
            "A": "stable retain, unbounded for these scenarios; not V0.8 DIRECT and not TABLE",
            "B": "shared table; release when outstanding_count becomes 0; reassignment permitted",
            "C": "shared table; do not release at outstanding 0; no cross-source reuse; backpressure when full",
        },
        "exclusive_profile": {
            "axlock": "AXI4 one-bit exclusive",
            "axlen": 0,
            "beats": 1,
            "axsize_bytes": PROFILE_SIZE_BYTES,
            "total_bytes": 4,
            "alignment_bytes": 4,
            "axburst": PROFILE_BURST,
            "axcache": PROFILE_CACHE,
            "axcache_meaning": "Device Non-bufferable, so the monitoring target sees the transaction",
            "not_executed": "bursts of 2..16 beats and transactions larger than 4 bytes up to the 128-byte AXI maximum",
        },
        "monitor": {
            "primary": "one reservation per target-visible ID",
            "sensitivity": "single latest exclusive read in the whole monitor; not the A7.2.3 per-ID rule",
            "granule": "exact 4-byte transaction",
            "larger_granule_not_executed": "addresses used together are at least 0x1000 apart, so a legal 128-byte granule would not overlap these addresses",
            "failed_exclusive_write_updates_memory": False,
            "failed_exclusive_write_clears_reservation": False,
            "unsupported_exclusive_write_updates_memory": True,
            "reservation_survives_completed_read": True,
        },
        "oracle": "same monitor contract, keyed by original source ID, per-ID only; the target never receives that ID",
    }


def _public_run(run: dict) -> dict:
    copied = dict(run)
    copied.pop("events", None)
    return copied


def _csv_row(run: dict) -> dict:
    primary = run["primary"]
    return {
        "role": run["role"],
        "variant": run["variant"],
        "scenario": run["scenario"],
        "table_size": run["table_size"],
        "strategy": run["strategy"],
        "monitor_mode": run["monitor_mode"],
        "assertions_passed": run["assertions_passed"],
        "exclusive_result": run["exclusive_result"],
        "counterexample": run["counterexample"],
        "counterexample_class": run["counterexample_class"] or "",
        "outcome_class": primary.get("outcome_class") or "",
        "subtype": primary.get("subtype") or "",
        "endpoint_ids_equal": primary.get("endpoint_ids_equal"),
        "tid_used_by_other_source": primary.get("tid_used_by_other_source"),
        "read_tid": primary.get("read_tid"),
        "write_tid": primary.get("write_tid"),
        "read_outstanding_after": primary.get("read_outstanding_after"),
        "response": primary.get("response") or "",
        "updated": primary.get("updated"),
        "memory_before": "" if primary.get("memory_before") is None else f"0x{primary['memory_before']:08x}",
        "memory_after": "" if primary.get("memory_after") is None else f"0x{primary['memory_after']:08x}",
        "oracle_response": primary.get("oracle_response") or "",
        "write_effects": run["write_effects"],
        "backpressure_count": run["backpressure_count"],
        "accepted_count": run["accepted_count"],
        "occupancy_end": run["occupancy_end"],
        "progress_limited": run["progress_limited"],
    }


def write_outputs(runs: list[dict], output: Path) -> None:
    output.mkdir(parents=True, exist_ok=True)
    trace_dir = output / "traces"
    trace_dir.mkdir(exist_ok=True)
    for child in trace_dir.glob("*.jsonl"):
        child.unlink()
    public = [_public_run(run) for run in runs]
    (output / "config.json").write_text(json.dumps(config_document(), indent=2) + "\n", encoding="utf-8")
    (output / "summary.json").write_text(json.dumps(public, indent=2) + "\n", encoding="utf-8")
    counterexamples = []
    for run in public:
        if not run["counterexample"]:
            continue
        primary = run["primary"]
        counterexamples.append(
            {
                "role": run["role"],
                "variant": run["variant"],
                "scenario": run["scenario"],
                "table_size": run["table_size"],
                "strategy": run["strategy"],
                "monitor_mode": run["monitor_mode"],
                "exclusive_result": run["exclusive_result"],
                "outcome_class": primary.get("outcome_class"),
                "subtype": primary.get("subtype"),
                "read_tid": primary.get("read_tid"),
                "write_tid": primary.get("write_tid"),
                "response": primary.get("response"),
                "updated": primary.get("updated"),
                "memory_before": primary.get("memory_before"),
                "memory_after": primary.get("memory_after"),
                "oracle_response": primary.get("oracle_response"),
                "write_effects": run["write_effects"],
            }
        )
    (output / "counterexamples.json").write_text(
        json.dumps(counterexamples, indent=2) + "\n", encoding="utf-8"
    )
    fieldnames = list(_csv_row(runs[0]).keys())
    with (output / "summary.csv").open("w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=fieldnames)
        writer.writeheader()
        for run in runs:
            writer.writerow(_csv_row(run))
    for run in runs:
        name = (
            f"{run['variant']}__{run['scenario']}__ts{run['table_size']}"
            f"__{run['strategy']}__{run['monitor_mode']}.jsonl"
        )
        lines = [json.dumps(event, sort_keys=True) for event in run["events"]]
        (trace_dir / name).write_text("\n".join(lines) + "\n", encoding="utf-8")
    witness = next(
        run
        for run in runs
        if run["variant"] == "B"
        and run["scenario"] == "B_remap"
        and run["table_size"] == 2
        and run["strategy"] == "lowest_free"
        and run["monitor_mode"] == "per_id"
    )
    witness_256 = next(
        run
        for run in runs
        if run["variant"] == "B"
        and run["scenario"] == "B_remap"
        and run["table_size"] == 256
        and run["strategy"] == "lowest_free"
        and run["monitor_mode"] == "per_id"
    )
    (output / "witness.json").write_text(
        json.dumps(
            {
                "smallest_table": _public_run(witness),
                "smallest_events": witness["events"],
                "tid_space_256": _public_run(witness_256),
            },
            indent=2,
        )
        + "\n",
        encoding="utf-8",
    )
    script = """#!/bin/sh
set -eu
cd "$(dirname "$0")/../../.."
python3 -m simulation.experiments.exclusive_mapping_campaign --output simulation/results/v08_exclusive_mapping
python3 -m unittest simulation.tests.test_exclusive_mapping -v
"""
    path = output / "reproduce.sh"
    path.write_text(script, encoding="utf-8")
    path.chmod(0o755)


def main(argv: list[str] | None = None) -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--output",
        type=Path,
        default=Path("simulation/results/v08_exclusive_mapping"),
    )
    args = parser.parse_args(argv)
    runs = run_campaign()
    failed = [run for run in runs if not run["assertions_passed"]]
    write_outputs(runs, args.output)
    print(f"runs={len(runs)} assertion_failures={len(failed)} output={args.output}")
    if failed:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
