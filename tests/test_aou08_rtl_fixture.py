import hashlib,json,pathlib,subprocess,sys
# @test-ids: TEST_AOU08_RTL_REJECTION_FIXTURE
root=pathlib.Path(__file__).parent/'fixtures/aou08'
meta=json.loads((root/'rtl_activation_copacked.json').read_text())
raw=(root/'rtl_activation_copacked.wire').read_bytes()
assert hashlib.sha256(raw).hexdigest()==meta['sha256']
wire=bytes.fromhex(raw.decode().split()[1])
# Independent direct-byte check of the observed activation + credit starts.
assert wire[62]>>4==1 and wire[63]==0 and wire[64]>>4==1 and wire[65]==0
assert wire[2:4]==bytes.fromhex('0420') and wire[66]>>1==4
r=subprocess.run([sys.argv[1],str(root/'rtl_activation_copacked.wire')],capture_output=True,text=True,check=False)
assert r.returncode==1 and meta['expected_rejection'] in r.stderr
print('Pinned nonconforming RTL capture rejected as required by AoU 0.8 §4.4')
positive=root/'rtl_candidate_rw.wire'
meta=json.loads(positive.with_suffix('.json').read_text())
repo=pathlib.Path(__file__).resolve().parents[1]
assert hashlib.sha256(positive.read_bytes()).hexdigest()==meta['capture_sha256']
assert hashlib.sha256((repo/meta['patch']).read_bytes()).hexdigest()==meta['patch_sha256']
r=subprocess.run([sys.argv[1],str(positive)],capture_output=True,text=True)
assert r.returncode==0 and f"{meta['frames']} flits" in r.stdout and f"{meta['axi_messages']} AXI messages" in r.stdout
print('Candidate RTL capture accepted; source pin and patch/capture hashes verified')
