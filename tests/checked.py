import pathlib
import subprocess
import sys
import tempfile

runtime=pathlib.Path(sys.argv[1]).resolve()
plugin=pathlib.Path(__file__).resolve().parents[1]/"hajimu_config.hjp"
with tempfile.TemporaryDirectory() as tmp:
    root=pathlib.Path(tmp);p=root/"case.jp"
    header=f'''取り込む "{plugin}" として C
var rules = [{{"path":["version"],"type":"integer","enum":[1]}},{{"path":["zoom"],"type":"number","min":0.5,"max":4}}]
'''
    def run(src):
        p.write_text(header+src,encoding="utf8")
        r=subprocess.run([runtime,p],cwd=root,capture_output=True,text=True,check=True,timeout=20)
        assert not r.stderr,r
        return r.stdout.splitlines()
    assert run('''print(C["検証新規保存"]("prefs.toml",{"version":1,"zoom":2.5},rules))
var cfg = C["検証読込"]("prefs.toml",rules)
print(cfg["zoom"])
print(C["save_checked_new"]("prefs.toml",{"version":1,"zoom":2},rules))
''')==["真","2.5","null"]
    initial=(root/"prefs.toml").read_bytes()
    assert run('''print(C["save_checked"]("prefs.toml",{"version":2,"zoom":3.1},rules))
print(C["save_checked"]("prefs.toml",{"version":1,"zoom":50},rules))
print(C["save_checked"]("prefs.toml",{"version":1,"zoom":"3"},rules))
print(C["save_checked_new"]("invalid.toml",{"version":1},rules))
print(C["save_checked"]("lossy.env",{"version":1,"zoom":2},rules))
''')==["null"]*5
    assert (root/"prefs.toml").read_bytes()==initial and not (root/"invalid.toml").exists() and not (root/"lossy.env").exists()
    (root/"corrupt.toml").write_bytes(b'version = [')
    assert run('print(C["load_checked"]("corrupt.toml",rules))')==["null"]
    assert (root/"corrupt.toml").read_bytes()==b'version = ['
    assert run('''print(C["検証保存"]("prefs.toml",{"version":1,"zoom":1.5},rules))
var cfg = C["load_checked"]("prefs.toml",rules)
print(cfg["zoom"])
''')==["真","1.5"]
    assert not list(root.glob(".hjp-*"))
print("PASS schema-checked read/write, unknown version, corruption and lossless atomic save")
