# AoU 0.8 activation isolation: upstream status (working notes)

Not published on the documentation site. The public status page is
`docs/source/aou_compliance.rst`.

## Dated audits (2026-11-29)

- Pinned RTL `tt-oca-harness-aou@701208f6d66b265f5bfae185c542e22a4d449ed7`:
  eleven legacy PASS results, eleven strict-0.8 rejects
  (`rtl_audit_summary.json`).
- Upstream main `c2e603848281d518c47b5e92f66a4ff6a5faf910`: eleven legacy PASS
  results, eleven strict-0.8 rejects (`rtl_latest_summary.json`).
- Candidate commit `580f9b357b614ab14d2d0faefe4e6e3f92b6fcca` on that main,
  prepared for a PR: all eleven candidate scenarios passed
  (`rtl_pr_summary.json`).

These are dated observations, not a claim about future upstream revisions.

## Relation to upstream issue #127

Upstream already documents the difference and a proposed later specification
rule in <https://github.com/tenstorrent/tt-oca-harness-aou/issues/127>. That
rule would permit one CrdtGrant after ActivateReq/ActivateAck and response
messages after DeactivateReq. The candidate here blocks all six non-activation
inputs and is broader than the request-only hold discussed upstream. The
observed layout fails published v0.8 as assessed here; it must not be described
as a newly discovered upstream defect or judged against the proposed later rule
without naming that rule.

## PR status

No issue or PR was filed and nothing was pushed upstream; PR work was stopped.
The drafted patch and body are `upstream_pr.patch` and `upstream_pr_body.md`.
The upstream-required full UVM regression was not run for the candidate.
Upstream acceptance and any future pin update are separate decisions, not
outstanding simulator implementation tasks.
