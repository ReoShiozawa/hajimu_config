import pathlib, subprocess, sys, tempfile
runtime=pathlib.Path(sys.argv[1]).resolve()
plugin=pathlib.Path(__file__).resolve().parents[1]/"hajimu_config.hjp"
with tempfile.TemporaryDirectory() as tmp:
    root=pathlib.Path(tmp)
    history=root/"history"
    history.mkdir()
    header=f'''取り込む "{plugin}" として C
var rules = [{{"path":["zoom"],"type":"number","min":0.5,"max":4}},{{"path":["name"],"type":"string"}}]
'''
    def prepare(name,src):
        f=root/(name+".jp")
        f.write_text(header+src,encoding="utf8")
        return f
    def run(src):
        p=subprocess.run([runtime,prepare("case",src)],cwd=root,capture_output=True,text=True,check=True,timeout=20)
        assert not p.stderr,p
        return p.stdout.splitlines()
    assert run('''print(C["revision_commit"]("history",0,{"zoom":2,"name":"日本語"},rules))
print(C["revision_commit"]("history",0,{"zoom":3,"name":"stale"},rules))
print(C["revision_commit"]("history",1,{"zoom":50,"name":"invalid"},rules))
var r=C["revision_read"]("history",0,rules)
print(r["generation"])
print(r["data"]["name"])
''')==["1","null","null","1","日本語"]
    one=(history/"revision-1.yaml").read_bytes()
    jobs=[subprocess.Popen([runtime,prepare("compete"+str(i),f'print(C["revision_commit"]("history",1,{{"zoom":{i+1},"name":"candidate"}},rules))\n')],cwd=root,text=True,stdout=subprocess.PIPE,stderr=subprocess.PIPE) for i in range(2)]
    outcomes=[]
    for p in jobs:
        out,err=p.communicate(timeout=20)
        assert p.returncode==0 and not err,(out,err)
        outcomes.append(out.strip())
    assert sorted(outcomes)==["2","null"],outcomes
    assert run('''var old=C["revision_read"]("history",1,rules)
print(C["revision_commit"]("history",2,old["data"],rules))
var r=C["revision_read"]("history",0,rules)
print(r["generation"])
print(r["data"]["name"])
''')==["3","3","日本語"]
    assert (history/"revision-1.yaml").read_bytes()==one
    three=history/"revision-3.yaml"
    three.write_text("generation: 99\ndata: {zoom: 2, name: bad}\n")
    assert run('''print(C["revision_read"]("history",0,rules))
print(C["revision_commit"]("history",3,{"zoom":2,"name":"no"},rules))
var r=C["revision_read"]("history",1,rules)
print(r["data"]["name"])
''')==["null","null","日本語"]
    recovered=root/"recovered"
    recovered.mkdir()
    assert run('''var r=C["revision_read"]("history",1,rules)
print(C["revision_commit"]("recovered",0,r["data"],rules))
var saved=C["revision_read"]("recovered",0,rules)
print(saved["data"]["name"])
''')==["1","日本語"]
    (recovered/"unknown.txt").write_text("unexpected")
    assert run('print(C["revision_read"]("recovered",0,rules))')==["null"]
    if sys.platform!="win32":
        (root/"link").symlink_to(recovered,target_is_directory=True)
        assert run('print(C["revision_read"]("link",0,rules))')==["null"]
    (history/"revision-2.yaml").unlink()
    assert run('print(C["revision_read"]("history",1,rules))')==["null"]
    assert not list(history.glob(".hjp-*"))
print("PASS versioned settings CAS, schema rejection, concurrent writer, explicit restore and corruption refusal")
