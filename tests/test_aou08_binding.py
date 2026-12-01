"""Fail-closed configuration and bounded activation failures in the real executable."""
import json
import pathlib
import subprocess
import sys
import tempfile

# @test-ids: TEST_AOU08_BINDING_GUARDS
with tempfile.TemporaryDirectory(prefix="aou08-binding-") as tmp:
    root = pathlib.Path(tmp)
    for width in (32,64,128,256):
        cfg=root/'fdi.yaml'; cfg.write_text(f'aou:\n  fdi_bytes: {width}\n  fdi_stall_cycles: 2\n  shutdown_after_run: true\n')
        out=root/f'fdi{width}'
        subprocess.run([sys.argv[1],'--experiment','aou08_clean','--config',str(cfg),'--output',str(out)],check=True,capture_output=True,timeout=20)
        report=json.loads((out/'result.json').read_text())
        assert report['aou08_fdi_tx_beats']==report['aou08_frames_tx']*256//width
        assert report['aou08_deactivations']==1 and report['aou08_settled']
    cases = [
        ("baseline_unknown", "aou:\n  basic08: true\nucie:\n  single_inflight_slot: false\n",
         "Basic Profile memory requests"),
        ("aou08_clean", "aou:\n  capacity_granules: 7\n", "capacity 8..65535"),
        ("aou08_clean", "format:\n  executable: true\n", "no experimental bridge"),
        ("aou08_clean", "axis:\n  enabled: true\n", "no experimental bridge"),
        ("aou08_clean", "policy:\n  retrain_preserves_retry: false\n", "no experimental bridge"),
        ("aou08_clean", "aou:\n  activation_timeout_ns: 1\n", "AoU activation did not complete"),
    ]
    for n, (experiment, config, reason) in enumerate(cases):
        cfg = root / f"{n}.yaml"
        cfg.write_text(config)
        output = root / str(n)
        result = subprocess.run([sys.argv[1], "--experiment", experiment, "--config", str(cfg),
                                 "--output", str(output)], capture_output=True, text=True, timeout=20)
        assert result.returncode != 0, (n, result.stdout)
        if n == len(cases)-1:
            report = json.loads((output / "result.json").read_text())
            assert report["aou08_activations"] == 0
            assert reason in json.dumps(report), report
        else:
            assert reason in result.stdout + result.stderr, (n, result.stdout, result.stderr)
print("AoU binding configuration and activation guards passed")
