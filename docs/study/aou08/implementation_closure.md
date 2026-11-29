# AoU 0.8 implementation closure

The simulator binding now implements the previously deferred Basic Profile
features: wide and narrow bursts, four resource planes, attributes and USER,
partial strobes, per-ID/channel ordering, exclusive accesses, per-beat response
acceptance, bounded burst assembly, firmware profile/status access, clock-step
FDI staging/cancel and software-quiesced deactivation.

The authoritative local assessment and requirement matrix are in
`docs/source/aou_compliance.rst`. Historical Python/AXIS/AXI5 profiles remain
separate, and no Additional Profile or physical UCIe implementation is claimed.

## Unclosed reference qualification

The pinned RTL emits ActivateAck at G0 and CrdtGrant at G12 in the same flit.
This violates AoU 0.8 §4.4. The raw fixture and its provenance are in
`tests/fixtures/aou08/rtl_activation_copacked.wire` and the adjacent JSON.
`rtl_audit_summary.json` retains eleven original RTL PASS results and eleven
independent decoder failures. The live audit exits nonzero; the fixture test
passes only when the nonconforming traffic is rejected.

The pin remains `701208f6d66b265f5bfae185c542e22a4d449ed7`. The reference checkout is unchanged and no issue was published. A tested
candidate is provided as `activation_isolation.patch`: non-activation inputs
are held while `r_act_in_flight` tracks an activation already in the flit.
`rtl_candidate_summary.json` records eleven original bench PASS results and
eleven independent wire-audit PASS results. The runner compiles a generated
candidate copy and records the patch hash, preserving the unmodified baseline.

The fix is implemented and tested locally for the one-RP, 512-bit AXI / 64-byte
FDI pair profile. Upstream closure still requires maintainer review and a new
reference pin. Captured-wire acceptance is not a live RTL/C++ endpoint
co-simulation or exhaustive certification of every RTL configuration.

## Upstream recheck — 2026-11-29

Fetched upstream and tested main at `c2e603848281d518c47b5e92f66a4ff6a5faf910`
without the candidate patch. All eleven pair scenarios pass their original
checks, but all eleven captures still fail the independent decoder with
`activation is not isolated at G0`. Results are in `rtl_latest_summary.json`.
The activation-packing issue remains reproducible; the established reference
pin is therefore unchanged. Upstream's separate registered 256-byte FDI
MsgCredit correction does not change the activation gates.

To repeat against a clean checkout of that revision:

```sh
python3 scripts/check_aou08_rtl.py --rtl "$AOU_ROOT" \
  --revision c2e603848281d518c47b5e92f66a4ff6a5faf910 \
  --output /tmp/aou08-rtl-latest
```

The expected exit status is nonzero because the captured traffic fails the audit.

## Upstream discussion discovered during PR preparation

Issue https://github.com/tenstorrent/tt-oca-harness-aou/issues/127 already
documents the activation-packing difference from v0.8 and a proposed future
specification relaxation. The strict v0.8 audit remains valid, but this is an
existing upstream design/specification discussion, not a newly discovered bug.
Our all-input isolation patch is broader than the request-only gating proposal
discussed there and should be reviewed as a strict-v0.8 alternative.
