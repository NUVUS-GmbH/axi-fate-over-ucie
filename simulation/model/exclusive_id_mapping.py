"""Requirements model for AXI4 exclusive accesses under a compressed ID map.

This is not a UCIe, Synopsys, or Tenstorrent model. Transport accepts a
request and later accepts its response. Those are abstract acceptance events,
not cycle-level AXI VALID/READY handshakes.

The target observes only the mapped ID and the transaction attributes. It does
not receive the original source ID. A checker may keep a second monitor keyed
by that source ID.
"""

from __future__ import annotations

from collections import defaultdict, deque
from dataclasses import dataclass, field


PROFILE_SIZE_BYTES = 4
PROFILE_BEATS = 1
PROFILE_BURST = "INCR"
PROFILE_CACHE = 0  # Device Non-bufferable: the target is required to see it.


class ProfileError(ValueError):
    """Transaction is outside the exclusive profile this experiment executes."""


class ProtocolError(RuntimeError):
    """Model invariant broken by the caller, not by the mapping under test."""


@dataclass(frozen=True)
class Reservation:
    addr: int
    size_bytes: int
    beats: int
    burst: str
    cache: int

    @property
    def nbytes(self) -> int:
        return self.size_bytes * self.beats


def ranges_overlap(addr: int, nbytes: int, other: int, other_nbytes: int) -> bool:
    return addr < other + other_nbytes and other < addr + nbytes


@dataclass
class TargetObservation:
    response: str
    read_data: int | None
    updated: bool
    memory_before: int
    memory_after: int
    monitor_events: list[dict]
    monitor_after: list[dict]


class ExclusiveMonitor:
    """AXI exclusive monitor keyed by the ID this component is allowed to see.

    Contract, taken from ARM IHI 0022F.b A7.2 and fixed for this experiment:

    - One reservation per visible ID. A new exclusive read by that ID replaces
      its previous reservation, including when the address changes.
    - Any write that updates a location clears every reservation whose monitored
      bytes overlap that location. Overlap here is the transaction itself
      (4 bytes), not the larger granule of up to 128 bytes that A7.2.4 permits.
    - An exclusive write succeeds only when that visible ID still has a
      reservation with the same address, size, length, burst, and cache value.
      Success returns EXOKAY and updates memory. Failure returns OKAY and does
      not update memory. A failed exclusive write does not clear reservations:
      the location was not written.
    - With exclusive support disabled, AxLOCK is ignored. Reads and writes
      return OKAY. An exclusive write still updates memory.
    """

    def __init__(self, *, supported: bool, mode: str = "per_id") -> None:
        if mode not in {"per_id", "single_latest"}:
            raise ValueError(mode)
        self.supported = supported
        self.mode = mode
        self.slots: dict[int, Reservation] = {}
        self.memory: dict[int, int] = {}

    def snapshot(self) -> list[dict]:
        return [
            {"target_id": tid, "addr": slot.addr, "nbytes": slot.nbytes}
            for tid, slot in sorted(self.slots.items())
        ]

    def observe(
        self,
        *,
        target_id: int,
        kind: str,
        addr: int,
        exclusive: bool,
        data: int | None,
        size_bytes: int,
        beats: int,
        burst: str,
        cache: int,
    ) -> TargetObservation:
        reservation = Reservation(addr, size_bytes, beats, burst, cache)
        before = self.memory.get(addr, 0)
        events: list[dict] = []
        updated = False
        read_data: int | None = None
        if kind == "read":
            read_data = before
            if exclusive and self.supported:
                self._set(target_id, reservation, events)
                response = "EXOKAY"
            else:
                response = "OKAY"
        elif kind == "write":
            if data is None:
                raise ProtocolError("write without data")
            if exclusive and self.supported:
                current = self.slots.get(target_id)
                if current == reservation:
                    self._clear_overlap(addr, reservation.nbytes, events)
                    self.memory[addr] = data
                    updated = True
                    response = "EXOKAY"
                else:
                    events.append(
                        {
                            "kind": "exclusive_fail",
                            "target_id": target_id,
                            "addr": addr,
                            "monitored": None
                            if current is None
                            else {"addr": current.addr, "nbytes": current.nbytes},
                        }
                    )
                    response = "OKAY"
            else:
                self._clear_overlap(addr, reservation.nbytes, events)
                self.memory[addr] = data
                updated = True
                response = "OKAY"
        else:
            raise ProtocolError(kind)
        after = self.memory.get(addr, 0)
        return TargetObservation(
            response=response,
            read_data=read_data,
            updated=updated,
            memory_before=before,
            memory_after=after,
            monitor_events=events,
            monitor_after=self.snapshot(),
        )

    def _set(self, target_id: int, reservation: Reservation, events: list[dict]) -> None:
        if self.mode == "single_latest" and self.slots:
            self._clear_all(events)
        previous = self.slots.get(target_id)
        self.slots[target_id] = reservation
        events.append(
            {
                "kind": "monitor_reset" if previous is not None else "monitor_set",
                "target_id": target_id,
                "addr": reservation.addr,
                "previous_addr": None if previous is None else previous.addr,
            }
        )

    def _clear_all(self, events: list[dict]) -> None:
        for tid, slot in list(self.slots.items()):
            events.append(
                {
                    "kind": "monitor_clear",
                    "target_id": tid,
                    "addr": slot.addr,
                    "reason": "single_latest_replaced",
                }
            )
        self.slots.clear()

    def _clear_overlap(self, addr: int, nbytes: int, events: list[dict]) -> None:
        for tid, slot in list(self.slots.items()):
            if ranges_overlap(addr, nbytes, slot.addr, slot.nbytes):
                events.append(
                    {
                        "kind": "monitor_clear",
                        "target_id": tid,
                        "addr": slot.addr,
                        "reason": "write_updated_location",
                    }
                )
                del self.slots[tid]


@dataclass
class Binding:
    source_id: int
    tid: int
    outstanding: int = 0


@dataclass
class AllocResult:
    tid: int | None
    event: str


class MappingTable:
    """Shared read/write source-ID to TID table.

    ``outstanding_only`` drops a binding on the transition to outstanding 0.
    That is permitted by the V0.8 sentence that a binding remains occupied
    while the counter is greater than zero. It is not required by that sentence.

    ``retain`` never drops a binding because the counter reached zero, and it
    never gives that TID to another source. A new source waits when the table
    is full.
    """

    def __init__(self, *, policy: str, table_size: int, strategy: str) -> None:
        if policy not in {"outstanding_only", "retain"}:
            raise ValueError(policy)
        if strategy not in {"lowest_free", "sequential"}:
            raise ValueError(strategy)
        if table_size < 1:
            raise ValueError(table_size)
        self.policy = policy
        self.table_size = table_size
        self.strategy = strategy
        self.by_source: dict[int, Binding] = {}
        self.by_tid: dict[int, Binding] = {}
        self._cursor = 0

    def occupancy(self) -> int:
        return len(self.by_tid)

    def allocate(self, source_id: int) -> AllocResult:
        existing = self.by_source.get(source_id)
        if existing is not None:
            return AllocResult(existing.tid, "map_hit")
        tid = self._pick()
        if tid is None:
            return AllocResult(None, "map_backpressure")
        binding = Binding(source_id=source_id, tid=tid, outstanding=0)
        self.by_source[source_id] = binding
        self.by_tid[tid] = binding
        return AllocResult(tid, "map_alloc")

    def source_of(self, tid: int) -> int:
        return self.by_tid[tid].source_id

    def outstanding_of(self, source_id: int) -> int:
        binding = self.by_source.get(source_id)
        return 0 if binding is None else binding.outstanding

    def increment(self, source_id: int) -> int:
        binding = self.by_source[source_id]
        binding.outstanding += 1
        return binding.outstanding

    def decrement(self, source_id: int) -> tuple[int, bool]:
        binding = self.by_source[source_id]
        if binding.outstanding < 1:
            raise ProtocolError(f"outstanding underflow for source {source_id:#x}")
        binding.outstanding -= 1
        if binding.outstanding == 0 and self.policy == "outstanding_only":
            del self.by_tid[binding.tid]
            del self.by_source[source_id]
            return 0, True
        return binding.outstanding, False

    def _pick(self) -> int | None:
        if self.strategy == "lowest_free":
            for tid in range(self.table_size):
                if tid not in self.by_tid:
                    return tid
            return None
        start = self._cursor
        for offset in range(self.table_size):
            tid = (start + offset) % self.table_size
            if tid not in self.by_tid:
                self._cursor = (tid + 1) % self.table_size
                return tid
        return None


@dataclass
class Operation:
    op_id: str
    source_id: int
    kind: str
    addr: int
    exclusive: bool
    data: int | None = None
    size_bytes: int = PROFILE_SIZE_BYTES
    beats: int = PROFILE_BEATS
    burst: str = PROFILE_BURST
    cache: int = PROFILE_CACHE

    @property
    def channel(self) -> str:
        if self.kind == "read":
            return "R"
        if self.kind == "write":
            return "W"
        raise ProtocolError(self.kind)


def check_profile(op: Operation) -> None:
    if op.kind not in {"read", "write"}:
        raise ProfileError(op.kind)
    if op.source_id < 0 or op.source_id > 0xFFFF:
        raise ProfileError("source ID outside the 16-bit experiment space")
    if op.source_id <= 0xFF:
        raise ProfileError("source ID must be wider than the 8-bit TID space")
    total = op.size_bytes * op.beats
    if op.exclusive:
        if op.beats != 1 or op.size_bytes != 4 or total != 4:
            raise ProfileError("exclusive profile is one aligned 4-byte beat")
        if op.burst != "INCR" or op.cache != 0:
            raise ProfileError("exclusive burst must be INCR and non-cacheable")
        if op.addr % total != 0:
            raise ProfileError("exclusive address must be aligned to its byte count")
        if op.kind == "write" and op.data is None:
            raise ProfileError("exclusive write needs data")
    else:
        if (op.size_bytes, op.beats, op.burst, op.cache) != (4, 1, "INCR", 0):
            raise ProfileError("this harness issues only the documented 4-byte profile")
        if op.addr % 4 != 0:
            raise ProfileError("address must be 4-byte aligned")


@dataclass
class Accepted:
    op: Operation
    tid: int
    effect: TargetObservation
    oracle_effect: TargetObservation


@dataclass
class MappingSystem:
    """Initiator, mapping table, abstract transport, and target monitor."""

    variant: str
    policy: str
    table_size: int
    strategy: str
    exclusive_support: bool
    monitor_mode: str = "per_id"
    events: list[dict] = field(default_factory=list)
    target: ExclusiveMonitor = field(init=False)
    oracle: ExclusiveMonitor = field(init=False)
    table: MappingTable = field(init=False)
    accepted: dict[str, Accepted] = field(default_factory=dict)
    channel_order: dict[tuple[int, str], deque[str]] = field(
        default_factory=lambda: defaultdict(deque)
    )
    backpressured: list[str] = field(default_factory=list)
    _seq: int = 0

    def __post_init__(self) -> None:
        self.target = ExclusiveMonitor(
            supported=self.exclusive_support, mode=self.monitor_mode
        )
        # Checker-only. Keyed later by source ID, always one slot per source.
        # It is not passed to the target and does not follow monitor_mode.
        self.oracle = ExclusiveMonitor(supported=self.exclusive_support, mode="per_id")
        self.table = MappingTable(
            policy=self.policy, table_size=self.table_size, strategy=self.strategy
        )

    def init_memory(self, addr: int, value: int) -> None:
        self.target.memory[addr] = value
        self.oracle.memory[addr] = value
        self._emit("memory_init", addr=addr, value=value, source_id=None, target_id=None)

    def accept(self, op: Operation) -> str:
        check_profile(op)
        if op.op_id in self.accepted or op.op_id in self.backpressured:
            raise ProtocolError(f"duplicate op {op.op_id}")
        allocation = self.table.allocate(op.source_id)
        self._emit(
            allocation.event,
            op_id=op.op_id,
            source_id=op.source_id,
            target_id=allocation.tid,
            outstanding=self.table.outstanding_of(op.source_id),
            occupancy=self.table.occupancy(),
            channel=op.channel,
            exclusive=op.exclusive,
            addr=op.addr,
        )
        if allocation.tid is None:
            self.backpressured.append(op.op_id)
            self._emit(
                "backpressure",
                op_id=op.op_id,
                source_id=op.source_id,
                target_id=None,
                outstanding=self.table.outstanding_of(op.source_id),
                occupancy=self.table.occupancy(),
                note="not accepted and not dropped",
            )
            return "backpressure"
        outstanding = self.table.increment(op.source_id)
        effect = self.target.observe(
            target_id=allocation.tid,
            kind=op.kind,
            addr=op.addr,
            exclusive=op.exclusive,
            data=op.data,
            size_bytes=op.size_bytes,
            beats=op.beats,
            burst=op.burst,
            cache=op.cache,
        )
        oracle_effect = self.oracle.observe(
            target_id=op.source_id,
            kind=op.kind,
            addr=op.addr,
            exclusive=op.exclusive,
            data=op.data,
            size_bytes=op.size_bytes,
            beats=op.beats,
            burst=op.burst,
            cache=op.cache,
        )
        for monitor_event in effect.monitor_events:
            self._emit(
                monitor_event["kind"],
                op_id=op.op_id,
                source_id=op.source_id,
                target_id=monitor_event.get("target_id", allocation.tid),
                addr=monitor_event.get("addr", op.addr),
                detail=monitor_event,
            )
        self.accepted[op.op_id] = Accepted(op, allocation.tid, effect, oracle_effect)
        self.channel_order[(op.source_id, op.channel)].append(op.op_id)
        self._emit(
            "request_accepted",
            op_id=op.op_id,
            source_id=op.source_id,
            target_id=allocation.tid,
            channel=op.channel,
            kind_op=op.kind,
            exclusive=op.exclusive,
            addr=op.addr,
            data=op.data,
            size_bytes=op.size_bytes,
            beats=op.beats,
            burst=op.burst,
            cache=op.cache,
            response_at_target=effect.response,
            updated=effect.updated,
            memory_before=effect.memory_before,
            memory_after=effect.memory_after,
            read_data=effect.read_data,
            outstanding=outstanding,
            occupancy=self.table.occupancy(),
            monitor_after=effect.monitor_after,
            oracle_response=oracle_effect.response,
            oracle_updated=oracle_effect.updated,
            oracle_memory_after=oracle_effect.memory_after,
        )
        return "accepted"

    def respond(self, op_id: str) -> None:
        accepted = self.accepted.get(op_id)
        if accepted is None:
            raise ProtocolError(f"response for op that was not accepted: {op_id}")
        op = accepted.op
        queue = self.channel_order[(op.source_id, op.channel)]
        if not queue or queue[0] != op_id:
            raise ProtocolError(
                f"same-ID {op.channel}-channel response order violated at {op_id}"
            )
        queue.popleft()
        restored = self.table.source_of(accepted.tid)
        outstanding, released = self.table.decrement(op.source_id)
        self._emit(
            "response_accepted",
            op_id=op_id,
            source_id=op.source_id,
            restored_source_id=restored,
            target_id=accepted.tid,
            channel=op.channel,
            exclusive=op.exclusive,
            addr=op.addr,
            response=accepted.effect.response,
            updated=accepted.effect.updated,
            memory_before=accepted.effect.memory_before,
            memory_after=accepted.effect.memory_after,
            outstanding_after=outstanding,
            released=released,
            binding_retained=op.source_id in self.table.by_source,
            occupancy=self.table.occupancy(),
        )
        if released:
            self._emit(
                "map_release",
                op_id=op_id,
                source_id=op.source_id,
                target_id=accepted.tid,
                outstanding_after=0,
                occupancy=self.table.occupancy(),
            )
        elif outstanding == 0:
            self._emit(
                "map_retain_at_zero",
                op_id=op_id,
                source_id=op.source_id,
                target_id=accepted.tid,
                outstanding_after=0,
                occupancy=self.table.occupancy(),
            )

    def respond_ready(self) -> None:
        progressed = True
        seen: set[str] = set()
        while progressed:
            progressed = False
            for queue in list(self.channel_order.values()):
                if queue and queue[0] not in seen:
                    op_id = queue[0]
                    seen.add(op_id)
                    self.respond(op_id)
                    progressed = True

    def _emit(self, kind: str, **payload: object) -> None:
        event = {"index": self._seq, "kind": kind, "variant": self.variant}
        event.update(payload)
        self._seq += 1
        self.events.append(event)
