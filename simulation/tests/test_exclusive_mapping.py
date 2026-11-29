"""Checks for the V0.8 exclusive-ID requirements experiment.

A counterexample is an expected observation. These tests fail if the model
breaks its own monitor contract or if a recorded outcome class changes.
"""

from __future__ import annotations

import inspect
import unittest

from simulation.experiments.exclusive_mapping_campaign import (
    ADDR,
    ALIAS_DATA,
    INIT,
    INTERFERE,
    SRC_A,
    SRC_C,
    STORE,
    run_campaign,
)
from simulation.model.exclusive_id_mapping import (
    ExclusiveMonitor,
    MappingSystem,
    Operation,
    ProfileError,
    ProtocolError,
    check_profile,
)


def _one(runs: list[dict], **expected: object) -> dict:
    found = [run for run in runs if all(run[key] == value for key, value in expected.items())]
    if len(found) != 1:
        raise AssertionError(f"{expected} matched {len(found)} runs")
    return found[0]


class MonitorContractTests(unittest.TestCase):
    def test_target_api_has_no_source_id(self) -> None:
        parameters = inspect.signature(ExclusiveMonitor.observe).parameters
        self.assertNotIn("source_id", parameters)
        self.assertIn("target_id", parameters)

    def test_matching_pair_succeeds_and_interference_does_not_store(self) -> None:
        monitor = ExclusiveMonitor(supported=True)
        kwargs = dict(size_bytes=4, beats=1, burst="INCR", cache=0)
        read = monitor.observe(target_id=7, kind="read", addr=0x1000, exclusive=True, data=None, **kwargs)
        self.assertEqual(read.response, "EXOKAY")
        other = monitor.observe(
            target_id=8, kind="write", addr=0x1000, exclusive=False, data=0x99, **kwargs
        )
        self.assertEqual(other.response, "OKAY")
        self.assertTrue(other.updated)
        denied = monitor.observe(
            target_id=7, kind="write", addr=0x1000, exclusive=True, data=0x22, **kwargs
        )
        self.assertEqual(denied.response, "OKAY")
        self.assertFalse(denied.updated)
        self.assertEqual(denied.memory_after, 0x99)

    def test_other_id_does_not_consume_a_reservation(self) -> None:
        monitor = ExclusiveMonitor(supported=True)
        kwargs = dict(size_bytes=4, beats=1, burst="INCR", cache=0, data=None)
        monitor.observe(target_id=1, kind="read", addr=0x1000, exclusive=True, **kwargs)
        monitor.observe(target_id=2, kind="read", addr=0x2000, exclusive=True, **kwargs)
        denied = monitor.observe(
            target_id=2, kind="write", addr=0x1000, exclusive=True, data=0x22, size_bytes=4, beats=1, burst="INCR", cache=0
        )
        self.assertEqual(denied.response, "OKAY")
        self.assertFalse(denied.updated)
        granted = monitor.observe(
            target_id=1, kind="write", addr=0x1000, exclusive=True, data=0x22, size_bytes=4, beats=1, burst="INCR", cache=0
        )
        self.assertEqual(granted.response, "EXOKAY")
        self.assertEqual(granted.memory_after, 0x22)

    def test_same_id_read_resets_only_that_id(self) -> None:
        monitor = ExclusiveMonitor(supported=True)
        kwargs = dict(size_bytes=4, beats=1, burst="INCR", cache=0)
        monitor.observe(target_id=1, kind="read", addr=0x1000, exclusive=True, data=None, **kwargs)
        monitor.observe(target_id=1, kind="read", addr=0x2000, exclusive=True, data=None, **kwargs)
        stale = monitor.observe(
            target_id=1, kind="write", addr=0x1000, exclusive=True, data=0x22, **kwargs
        )
        self.assertFalse(stale.updated)
        self.assertEqual(stale.response, "OKAY")

    def test_failed_exclusive_write_does_not_clear_another_id(self) -> None:
        monitor = ExclusiveMonitor(supported=True)
        kwargs = dict(size_bytes=4, beats=1, burst="INCR", cache=0)
        monitor.observe(target_id=1, kind="read", addr=0x1000, exclusive=True, data=None, **kwargs)
        failed = monitor.observe(
            target_id=2, kind="write", addr=0x1000, exclusive=True, data=0x55, **kwargs
        )
        self.assertFalse(failed.updated)
        granted = monitor.observe(
            target_id=1, kind="write", addr=0x1000, exclusive=True, data=0x22, **kwargs
        )
        self.assertEqual(granted.response, "EXOKAY")

    def test_unsupported_target_returns_okay_and_stores(self) -> None:
        monitor = ExclusiveMonitor(supported=False)
        kwargs = dict(size_bytes=4, beats=1, burst="INCR", cache=0)
        read = monitor.observe(target_id=3, kind="read", addr=0x1000, exclusive=True, data=None, **kwargs)
        write = monitor.observe(
            target_id=3, kind="write", addr=0x1000, exclusive=True, data=STORE, **kwargs
        )
        self.assertEqual(read.response, "OKAY")
        self.assertEqual(write.response, "OKAY")
        self.assertTrue(write.updated)
        self.assertEqual(write.memory_after, STORE)
        self.assertEqual(monitor.slots, {})


class MappingRuleTests(unittest.TestCase):
    def test_narrow_source_id_and_misaligned_exclusive_are_rejected(self) -> None:
        with self.assertRaises(ProfileError):
            check_profile(Operation("n", 0x11, "read", ADDR, True))
        with self.assertRaises(ProfileError):
            check_profile(Operation("m", SRC_A, "read", 0x1001, True))

    def test_same_channel_reordering_is_refused_without_dropping_the_head(self) -> None:
        system = MappingSystem("B", "outstanding_only", 4, "lowest_free", True)
        first = Operation("r1", SRC_A, "read", ADDR, False)
        second = Operation("r2", SRC_A, "read", ADDR, False)
        system.accept(first)
        system.accept(second)
        with self.assertRaises(ProtocolError):
            system.respond(second.op_id)
        system.respond(first.op_id)
        system.respond(second.op_id)
        self.assertEqual(
            [event["restored_source_id"] for event in system.events if event["kind"] == "response_accepted"],
            [SRC_A, SRC_A],
        )


class CampaignTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.runs = run_campaign()

    def test_every_run_satisfies_the_model_contract(self) -> None:
        failed = [run for run in self.runs if not run["assertions_passed"]]
        self.assertEqual(failed, [])
        for run in self.runs:
            for event in run["events"]:
                if event.get("source_id") is None:
                    continue
                self.assertGreater(event["source_id"], 0xFF)
                target = event.get("target_id")
                if isinstance(target, int):
                    self.assertNotEqual(target, event["source_id"])
                    self.assertLess(target, run["table_size"])

    def test_clean_pair_can_pass_without_proving_the_lifetime_rule(self) -> None:
        for size in (4, 256):
            run = _one(
                self.runs,
                role="primary",
                variant="B",
                scenario="A_clean",
                table_size=size,
                strategy="lowest_free",
                monitor_mode="per_id",
            )
            self.assertFalse(run["counterexample"])
            self.assertEqual(run["exclusive_result"], "held")
            self.assertEqual(run["primary"]["read_tid"], 0)
            self.assertEqual(run["primary"]["write_tid"], 0)
            self.assertEqual(run["primary"]["read_outstanding_after"], 0)
            self.assertEqual(run["primary"]["response"], "EXOKAY")
            self.assertEqual(run["write_effects"], 1)

    def test_smallest_and_full_tid_space_show_the_same_avoidable_failure(self) -> None:
        for size in (2, 4, 256):
            role = "boundary" if size == 2 else "primary"
            run = _one(
                self.runs,
                role=role,
                variant="B",
                scenario="B_remap",
                table_size=size,
                strategy="lowest_free",
                monitor_mode="per_id",
            )
            primary = run["primary"]
            self.assertTrue(run["counterexample"])
            self.assertEqual(run["exclusive_result"], "not_held")
            self.assertEqual(primary["outcome_class"], "avoidable_failure")
            self.assertEqual(primary["read_tid"], 0)
            self.assertEqual(primary["write_tid"], 1)
            self.assertEqual(primary["read_outstanding_after"], 0)
            self.assertFalse(primary["endpoint_ids_equal"])
            self.assertEqual(primary["response"], "OKAY")
            self.assertFalse(primary["updated"])
            self.assertEqual(primary["memory_before"], INIT)
            self.assertEqual(primary["memory_after"], INIT)
            self.assertEqual(primary["oracle_response"], "EXOKAY")
            self.assertEqual(run["write_effects"], 0)
            self.assertEqual(run["backpressure_count"], 0)
        stalled = _one(
            self.runs,
            role="boundary",
            variant="B",
            scenario="B_remap",
            table_size=1,
            strategy="lowest_free",
        )
        self.assertFalse(stalled["counterexample"])
        self.assertEqual(stalled["exclusive_result"], "unresolved")
        self.assertEqual(stalled["primary"]["outcome_class"], "backpressured")
        self.assertEqual(stalled["write_effects"], 0)

    def test_stable_and_retained_mappings_keep_the_pair(self) -> None:
        for variant, size in (("A", 65536), ("C", 4), ("C", 256)):
            run = _one(
                self.runs,
                role="primary",
                variant=variant,
                scenario="B_remap",
                table_size=size,
                strategy="lowest_free",
                monitor_mode="per_id",
            )
            self.assertFalse(run["counterexample"])
            self.assertEqual(run["primary"]["outcome_class"], "exclusive_success")
            self.assertEqual(run["primary"]["read_tid"], run["primary"]["write_tid"])
            self.assertEqual(run["primary"]["memory_after"], STORE)
            self.assertEqual(run["write_effects"], 1)

    def test_same_address_write_is_a_real_failure_on_every_primary_variant(self) -> None:
        for variant, size in (("A", 65536), ("B", 4), ("B", 256), ("C", 4), ("C", 256)):
            run = _one(
                self.runs,
                role="primary",
                variant=variant,
                scenario="C_interfere",
                table_size=size,
                monitor_mode="per_id",
            )
            self.assertFalse(run["counterexample"])
            self.assertEqual(run["primary"]["outcome_class"], "correct_failure")
            self.assertEqual(run["primary"]["response"], "OKAY")
            self.assertFalse(run["primary"]["updated"])
            self.assertEqual(run["primary"]["memory_after"], INTERFERE)
            self.assertEqual(run["write_effects"], 1)

    def test_tid_reuse_is_not_the_same_outcome_as_a_changed_endpoint(self) -> None:
        reused = _one(
            self.runs, role="primary", variant="B", scenario="D_reuse", table_size=256, monitor_mode="per_id"
        )
        self.assertTrue(reused["counterexample"])
        self.assertEqual(reused["primary"]["outcome_class"], "avoidable_failure")
        self.assertTrue(reused["primary"]["endpoint_ids_equal"])
        self.assertTrue(reused["primary"]["tid_used_by_other_source"])
        self.assertFalse(reused["primary"]["updated"])
        self.assertEqual(reused["write_effects"], 0)
        stable = _one(
            self.runs, role="primary", variant="C", scenario="D_reuse", table_size=256, monitor_mode="per_id"
        )
        self.assertEqual(stable["primary"]["outcome_class"], "exclusive_success")
        self.assertFalse(stable["primary"]["tid_used_by_other_source"])

    def test_alias_after_invalidation_is_a_false_success_only_when_ids_are_reused(self) -> None:
        broken = _one(
            self.runs,
            role="primary",
            variant="B",
            scenario="H_alias_after_invalidation",
            table_size=256,
            monitor_mode="per_id",
        )
        self.assertEqual(broken["primary"]["outcome_class"], "false_success")
        self.assertEqual(broken["primary"]["response"], "EXOKAY")
        self.assertTrue(broken["primary"]["updated"])
        self.assertEqual(broken["primary"]["memory_before"], INTERFERE)
        self.assertEqual(broken["primary"]["memory_after"], ALIAS_DATA)
        self.assertEqual(broken["primary"]["oracle_response"], "OKAY")
        self.assertEqual(broken["write_effects"], 2)
        held = _one(
            self.runs,
            role="primary",
            variant="A",
            scenario="H_alias_after_invalidation",
            monitor_mode="per_id",
        )
        self.assertEqual(held["primary"]["outcome_class"], "correct_failure")
        self.assertEqual(held["primary"]["memory_after"], INTERFERE)
        self.assertEqual(held["write_effects"], 1)

    def test_abandoned_sequences_either_alias_or_exhaust_the_table(self) -> None:
        broken = _one(
            self.runs, role="primary", variant="B", scenario="E_abandon", table_size=256, monitor_mode="per_id"
        )
        self.assertEqual(broken["primary"]["outcome_class"], "false_success")
        self.assertEqual(broken["primary"]["response"], "EXOKAY")
        self.assertEqual(broken["primary"]["write_tid"], 0)
        self.assertEqual(broken["abandoned_reads"], 256)
        self.assertEqual(broken["write_effects"], 1)
        held = _one(
            self.runs, role="primary", variant="C", scenario="E_abandon", table_size=256, monitor_mode="per_id"
        )
        self.assertFalse(held["counterexample"])
        self.assertEqual(held["exclusive_result"], "held")
        self.assertTrue(held["progress_limited"])
        self.assertEqual(held["primary"]["outcome_class"], "backpressured")
        self.assertEqual(held["occupancy_end"], 256)
        self.assertEqual(held["backpressured_ops"], ["probe"])
        self.assertEqual(held["write_effects"], 0)
        old = [event for event in held["events"] if event.get("op_id") == "old" and event["kind"] == "request_accepted"]
        self.assertEqual(len(old), 1)
        self.assertEqual(old[0]["target_id"], 0)
        self.assertEqual(old[0]["source_id"], 0x8000)

    def test_full_table_stalls_a_new_binding_and_does_not_drop_it(self) -> None:
        stalled = _one(
            self.runs, role="primary", variant="B", scenario="B_table_full", table_size=256, monitor_mode="per_id"
        )
        self.assertFalse(stalled["counterexample"])
        self.assertEqual(stalled["exclusive_result"], "unresolved")
        self.assertIn("aw", stalled["backpressured_ops"])
        self.assertEqual(stalled["write_effects"], 0)
        continued = _one(
            self.runs, role="primary", variant="C", scenario="B_table_full", table_size=256, monitor_mode="per_id"
        )
        self.assertEqual(continued["primary"]["outcome_class"], "exclusive_success")
        self.assertEqual(continued["primary"]["read_tid"], continued["primary"]["write_tid"])
        self.assertGreater(continued["backpressure_count"], 0)
        self.assertEqual(continued["occupancy_end"], 256)

    def test_outstanding_normal_traffic_keeps_response_identity(self) -> None:
        released = _one(
            self.runs, role="primary", variant="B", scenario="F_outstanding", table_size=256, monitor_mode="per_id"
        )
        responses = [event for event in released["events"] if event["kind"] == "response_accepted"]
        self.assertTrue(all(event["restored_source_id"] == event["source_id"] for event in responses))
        self.assertTrue(all(not event["released"] or event["outstanding_after"] == 0 for event in responses))
        self.assertTrue(all(event["outstanding_after"] == 0 or not event["released"] for event in responses))
        later = next(event for event in released["events"] if event.get("op_id") == "rc" and event["kind"] == "map_alloc")
        release = next(event for event in released["events"] if event.get("op_id") == "w1" and event["kind"] == "map_release")
        self.assertLess(release["index"], later["index"])
        self.assertEqual(later["target_id"], 0)
        retained = _one(
            self.runs, role="primary", variant="C", scenario="F_outstanding", table_size=256, monitor_mode="per_id"
        )
        self.assertEqual(
            [event for event in retained["events"] if event["kind"] == "map_release"],
            [],
        )
        first = next(event for event in retained["events"] if event.get("op_id") == "r1" and event["kind"] == "map_alloc")
        third = next(event for event in retained["events"] if event.get("op_id") == "rc" and event["kind"] == "map_alloc")
        self.assertNotEqual(first["target_id"], third["target_id"])
        self.assertEqual(retained["write_effects"], 1)

    def test_unsupported_target_is_not_counted_as_a_lost_reservation(self) -> None:
        run = _one(
            self.runs,
            role="primary",
            variant="B",
            scenario="G_no_exclusive_support",
            table_size=4,
            monitor_mode="per_id",
        )
        self.assertEqual(run["exclusive_result"], "not_applicable")
        self.assertFalse(run["counterexample"])
        self.assertEqual(run["primary"]["read_response"], "OKAY")
        self.assertEqual(run["primary"]["response"], "OKAY")
        self.assertTrue(run["primary"]["updated"])
        self.assertEqual(run["primary"]["memory_after"], STORE)
        self.assertEqual(run["exclusive_support"], False)

    def test_allocator_and_monitor_sensitivities_do_not_erase_the_mapping_gap(self) -> None:
        sequential = _one(
            self.runs,
            role="sensitivity",
            variant="B",
            scenario="A_clean",
            table_size=256,
            strategy="sequential",
            monitor_mode="per_id",
        )
        self.assertEqual(sequential["primary"]["outcome_class"], "avoidable_failure")
        self.assertEqual(sequential["primary"]["subtype"], "endpoint_id_changed")
        self.assertFalse(sequential["primary"]["tid_used_by_other_source"])
        self.assertEqual(sequential["primary"]["read_tid"], 0)
        self.assertEqual(sequential["primary"]["write_tid"], 1)
        reduced = _one(
            self.runs,
            role="sensitivity",
            variant="A",
            scenario="D_reuse",
            monitor_mode="single_latest",
        )
        self.assertEqual(reduced["primary"]["outcome_class"], "avoidable_failure")
        aliased = _one(
            self.runs,
            role="sensitivity",
            variant="B",
            scenario="B_remap",
            table_size=4,
            monitor_mode="single_latest",
        )
        self.assertEqual(aliased["primary"]["outcome_class"], "avoidable_failure")
        self.assertEqual(aliased["primary"]["read_tid"], 0)
        self.assertEqual(aliased["primary"]["write_tid"], 1)


if __name__ == "__main__":
    unittest.main()
