"""Self-contained regression of OCA profile contracts; upstream RTL not required."""
import subprocess
import sys
import tempfile
from pathlib import Path
from compare import FIELDS, cases, parse, check

# @test-ids: TEST_OCA_PROFILE_CONTRACTS
with tempfile.TemporaryDirectory(prefix='oca-contracts-') as tmp:
    for case in cases():
        stimulus=Path(tmp)/(case['name']+'.txt')
        stimulus.write_text(''.join(' '.join(str(row[f]) for f in FIELDS)+'\n' for row in case['rows']))
        p=subprocess.run([sys.argv[1],str(stimulus)],text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=15)
        if p.returncode: raise RuntimeError(p.stdout)
        issues=check(parse(p.stdout),case)
        if case['name']=='early_then_remote_slverr' and 'completion=OKAY origin=LOCAL_EARLY effect_knowledge=INDETERMINATE' not in p.stdout:
            issues.append('early OKAY knowledge contract')
        if issues: raise AssertionError((case['name'],issues))
        print(case['name'],'PASS')
