from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import os
from concurrent.futures import ThreadPoolExecutor

root = Path(__file__).resolve().parents[1]
exe = Path(sys.argv[1]).resolve().as_posix()
package = "hajimu_config"


def run(source, name="case.jp"):
    (work / name).write_text(source, encoding="utf-8")
    proc = subprocess.run([exe, name], cwd=work, text=True,
                          capture_output=True, timeout=15)
    assert proc.returncode == 0, (proc.stdout, proc.stderr)
    return proc.stdout.splitlines()


with tempfile.TemporaryDirectory(dir=root) as folder:
    work = Path(folder)
    shutil.copy(root / (package + ".hjp"), work)
    assert run((root / "examples/quickstart.jp").read_text()) == ["localhost"]
    assert run((root/"examples/advanced.jp").read_text(),"advanced.jp")==["2","8443","西","旧"]
    assert run((root/"examples/workflow.jp").read_text(),"workflow.jp")==["1","8443","3"]
    example = (root/"README.md").read_text().split("## 設定変更のレビューと共有",1)[1]
    out = run(example.split("```text\n",1)[1].split("```",1)[0])
    assert out[0]=="replace" and "443" in "\n".join(out) and "memo" not in "\n".join(out), out
    example = (root/"README.md").read_text().split("## 設定の重ね合わせと起動時の検証",1)[1]
    source = example.split("```text\n",1)[1].split("```",1)[0]
    assert run(source.replace('"hajimu_config"','"./hajimu_config.hjp"')) == ["localhost","local","30"]
    example = (root/"README.md").read_text().split("## 制約の確認と一括変更",1)[1]
    assert run(example.split("```text\n",1)[1].split("```",1)[0])==["2","443"]

    # 設定の階層、配列の置換、入力と取得結果の独立性。
    start = '''取り込む "./hajimu_config.hjp" として C
変数 base = {"api":{"tls":{"on":真,"port":80},"peers":["a","b"]},"unused":1,"x":2}
変数 changes = C["parse"]("yaml","{api: {tls: {port: 443}, peers: [c]}, unused: null, x: {a.b: 5}}")
変数 cfg = C["重ね合わせ"](base,changes)
'''
    out = run(start + '''表示(C["検証"](cfg,[[["api","tls"],"辞書"],[["api","tls","on"],"bool"],[["api","peers",0],"文字列"]]))
表示(C["validate"](cfg,[[[],"dict"],[["api","peers"],"array"]]))
表示(C["型指定取得"](cfg,["api","tls","port"],"整数"))
表示(C["get_typed"](cfg,["x","a.b"],"number"))
表示(C["get_or"](cfg,["api","peers",1],"string","none"))
表示(C["既定値取得"](cfg,["api","tls","on"],"真偽値",偽))
表示(C["get_or"](cfg,["missing",0,"k"],"数値",1.5))
表示(is_null(cfg["unused"]))
表示(C["overlay"](cfg,{"api":{"tls":{}}})["api"]["tls"]["port"])
表示(C["overlay"](cfg,{"api":0})["api"])
変数 peers = C["get_typed"](cfg,["api","peers"],"配列")
peers[0] = "changed"
表示(cfg["api"]["peers"][0])
cfg["api"]["tls"]["port"] = 1
表示(base["api"]["tls"]["port"])
表示(changes["api"]["tls"]["port"])
表示(C["get_typed"]([{"0":偽}],[0,"0"],"bool"))''')
    assert out == ["真","真","443","5","none","真","1.5","真","443","0","c","80","443","偽"], out

    # 型違い・明示的な null・不正なパスは既定値で隠さない。
    for call in ['overlay"]([], {})', '重ね合わせ"](cfg, 1)',
                 'get_typed"](cfg,["api",0],"string")', '型指定取得"](cfg,["missing"],"bool")',
                 'get_typed"](cfg,["api","peers","0"],"string")', 'get_typed"](1,[],"number")',
                 'get_typed"]([1.5],[0],"integer")', 'get_typed"]([真],[0],"number")',
                 'get_typed"](cfg,["x"],"unknown")', 'get_typed"](cfg,"x","dict")',
                 'get_or"](cfg,["unused"],"number",7)', '既定値取得"](cfg,["x"],"string","x")',
                 'get_or"](cfg,["api","tls","port","key"],"string","x")',
                 'get_or"](cfg,["x"],"dict","bad")', 'get_or"](cfg,["absent",-1],"bool",真)',
                 'get_or"]([1],[0.5],"integer",1)', 'validate"](cfg,[])', '検証"](cfg,[[["x"]]])',
                 'validate"](cfg,[[["api","peers",1],"string"]])']:
        out = run(start + f'''表示(is_null(C["{call}))
表示(C["エラー情報"]()[0])
表示(C["last_error"]())''')
        assert out[:2] == ["真",package] and out[2], (call,out)
    out = run(start + '''表示(is_null(C["検証"]({"a":1,"dummy_key":"dummy_value"},[[["a"],"整数"],[["dummy_key"],"整数"]])))
表示(C["エラー"]())
表示(C["get_or"](cfg,["missing"],"整数",0))
表示(C["last_error"]() == "")''')
    assert out[0]=="真" and out[1].startswith("検証規則2:") and "dummy" not in out[1], out
    assert out[2:]==["0","真"], out
    steps = ",".join(['"k"']*64)
    out = run(start + f'''表示(C["get_or"](cfg,[{steps}],"整数",9))
表示(is_null(C["get_or"](cfg,[{steps},"k"],"整数",9)))
表示(C["validate"]([9007199254740991],[[[0],"整数"]]))
表示(is_null(C["validate"]([9007199254740992],[[[0],"integer"]])))
変数 fallback = [1,2]
変数 items = C["get_or"](cfg,["missing"],"array",fallback)
items[0] = 3
表示(fallback[0])''')
    assert out==["9","真","真","真","1"], out

    # 範囲の両端、文字数、任意の欠落、配列の要素型、型を区別する列挙。
    setup = '''取り込む "./hajimu_config.hjp" として C
変数 d = {"api":{"rate":0.25,"region":"東京","peers":["a","b"],"unused":1}}
変数 rate = {"path":["api","rate"],"type":"number","min":0.25,"max":1.5}
変数 region = {"path":["api","region"],"type":"文字列","min_length":2,"max_length":2,"enum":["東京","大阪"]}
変数 peers = {"path":["api","peers"],"type":"array","min_length":1,"max_length":2,"items":"string"}
変数 extra = {"path":["api","trace"],"type":"bool","required":偽,"enum":[偽]}
変数 rules = [rate,region,peers,extra]
'''
    out = run(setup + '''表示(長さ(C["schema_errors"](d,rules)))
変数 updated = C["apply_changes"](d,[["set",["api","rate"],0],["set",["api","rate"],1.5],["remove",["api","unused"]],["削除",["api","peers",0]]],rules)
表示(updated["api"]["rate"])
表示(updated["api"]["peers"][0])
表示(C["get_or"](updated,["api","unused"],"integer",0))
表示(d["api"]["rate"])
表示(d["api"]["peers"][0])
変数 rows = C["set_path"]([{"x.y":1}],[0,"x.y"],2)
表示(rows[0]["x.y"])
表示(長さ(C["remove_path"](rows,[0])))
表示(長さ(C["schema_errors"](updated,[{"path":["api"],"type":"dict","min_length":3,"max_length":3}])))
表示(長さ(C["制約違反"](C["set_path"](d,["api","trace"],偽),rules)))''')
    assert out==["0","1.5","b","0","0.25","a","2","0","0","0"], out
    # 操作中と最終検証のどちらで失敗しても元の配列を変更しない。
    out = run(setup + '''変数 drop = ["remove",["api","peers",0]]
表示(is_null(C["apply_changes"](d,[drop,["remove",["api","dummy_key"]]],rules)))
表示(C["last_error"]())
表示(d["api"]["peers"][0])
表示(is_null(C["一括変更"](d,[drop,drop],rules)))
表示(C["last_error"]())
表示(長さ(d["api"]["peers"]))
変数 updated = C["一括変更"](d,[drop,drop,["設定",["api","peers",0],"c"]],rules)
表示(updated["api"]["peers"][0])
表示(d["api"]["peers"][0])''')
    assert out[0]=="真" and out[1].startswith("変更2:") and "dummy" not in out[1], out
    assert out[2:4]==["a","真"] and out[4].startswith("制約規則3:") and out[5:]==["2","c","a"], out

    # 値を挿入した後の深さも64段に制限する。
    nested = "["*63+"0"+"]"*63
    out=run(setup+f'''変数 deep = C["parse"]("yaml","{nested}")
表示(is_null(C["set_path"](d,["new"],deep)))
表示(is_null(C["set_path"](d,["api","new"],deep)))''')
    assert out==["偽","真"], out
    out = run(setup + '''変数 bad = {"api":{"rate":0.2,"region":"dummy_value","peers":[1,"b",真],"trace":真}}
変数 issues = C["schema_errors"](bad,rules)
表示(長さ(issues))
表示(issues[0]["code"])
表示(issues[1]["code"])
表示(issues[2]["code"])
表示(issues[3]["code"])
表示(issues[4]["code"])
表示(issues[4]["index"])
表示(issues[5]["code"])
表示(issues[5]["rule"])
表示(C["last_error"]()=="")
表示(C["stringify"]("yaml",issues))
表示(C["制約違反"]({},rules)[0]["code"])
表示(C["制約違反"]({"api":0},[extra])[0]["code"])
表示(C["制約違反"]({"api":{"trace":1}},[extra])[0]["code"])
表示(C["制約違反"]({"api":{"region":"西"}},[region])[0]["code"])
表示(C["制約違反"](C["parse"]("yaml","{api: {trace: null}}"),[extra])[0]["code"])''')
    assert out[:10]==["6","min","max_length","enum","max_length","items","0","enum","4","真"], out
    assert out[-5:]==["required","structure","type","min_length","type"], out
    assert "dummy_value" not in "\n".join(out) and "region" not in "\n".join(out)
    for call in ['set_path"](d,[],1)', 'set_path"](d,["x","y"],1)',
                 'パス設定"](d,["api","peers",3],1)', 'set_path"](d,["api","peers",-1],1)',
                 'remove_path"](d,["api","missing"])','パス削除"](d,["api","peers",2])',
                 'apply_changes"](d,[["set",["api","rate"],2]],rules)',
                 '一括変更"](d,[["set",["api","rate"],1],["remove",["absent"]]],rules)',
                 'apply_changes"](d,[["add",["api"],1]],rules)', 'schema_errors"](d,[])',
                 'schema_errors"](d,[rate,{"path":[],"type":"dict","minimum":1}])',
                 '制約違反"](d,[{"path":[],"type":"dict","min_length":-1}])',
                 'schema_errors"](d,[{"path":[1.2],"type":"number"}])',
                 'schema_errors"](d,[{"path":["x"],"type":"string","enum":[1]}])',
                 'schema_errors"](d,[{"path":["x"],"type":"integer","min":3,"max":2}])',
                 'schema_errors"](d,[{"path":["x"],"type":"number","required":1}])',
                 'schema_errors"](d,[{"path":["x"],"type":"array","items":"bad","required":偽}])']:
        out=run(setup+f'''表示(is_null(C["{call}))
表示(C["エラー"]())
表示(d["api"]["rate"])''')
        assert out[0]=="真" and out[1] and out[2]=="0.25", (call,out)

    # 変更列をそのまま一括変更に渡し、逆向きの差分でも復元できること。
    review = '''取り込む "./hajimu_config.hjp" として C
変数 a = C["parse"]("yaml","{x: [1, 2, 3, 4], meta: {a.b: null, old: dummy_before}, keep: true}")
変数 b = C["parse"]("yaml","{x: [1, 9], meta: {a.b: 2.5, new: dummy_after}, keep: true}")
変数 rootRule = [{"path":[],"type":"dict"}]
'''
    out=run(review+'''変数 delta = C["diff"](a,b)
表示(長さ(delta))
変数 updated = C["apply_changes"](a,delta,rootRule)
表示(長さ(C["差分"](updated,b)))
表示(長さ(C["diff"](C["apply_changes"](updated,C["diff"](b,a),rootRule),a)))
表示(a["x"][3])
変数 overview = C["diff_summary"](a,b)
表示(overview[0]["path"][1])
表示(overview[0]["before_type"])
表示(overview[0]["after_type"])
表示(overview[1]["op"])
表示(overview[2]["op"])
表示(C["stringify"]("yaml",overview))''')
    assert out[:9]==["6","0","0","4","a.b","null","number","remove","add"], out
    assert "dummy" not in "\n".join(out)
    out=run(review+'''変数 items = C["diff"]([1,2,3],[])
表示(items[0][1][0])
表示(items[2][1][0])
変数 restored = C["apply_changes"]([],C["diff"]([],[1,2,3]),[{"path":[],"type":"array"}])
表示(restored[2])
表示(長さ(C["diff"]({"x":真},{"x":1})))''')
    assert out==["2","0","3","1"], out

    # 同じ編集は衝突せず、削除と変更・配列の並行編集は衝突する。
    merge = review + '''変数 old = {"keep":0,"drop":1,"both":2,"arr":[1,2]}
変数 live = {"keep":7,"both":4,"arr":[1,2],"new":{"a":1}}
変数 plan = {"keep":0,"drop":1,"both":4,"arr":[1,3],"new":{"b":2}}
'''
    out=run(merge+'''表示(長さ(C["merge_conflicts"](old,live,plan)))
変数 m = C["merge_three_way"](old,live,plan)
表示(m["keep"])
表示(m["both"])
表示(m["arr"][1])
表示(m["new"]["a"])
表示(m["new"]["b"])
表示(C["get_or"](m,["drop"],"integer",0))
変数 c = C["競合一覧"](old,live,{"keep":9,"drop":2,"both":4,"arr":[1,2]})
表示(長さ(c))
表示(c[0][0])
表示(c[1][0])
表示(長さ(C["merge_conflicts"]([1],[2],[3])[0]))
表示(長さ(C["merge_conflicts"]({"x":1},{},C["parse"]("yaml","{x: null}"))))
表示(長さ(C["merge_conflicts"]({},{"x":1},{"x":2})))''')
    assert out==["0","7","4","3","1","2","0","2","drop","keep","0","1","1"], out
    out=run(review+'''変数 full = {"dev":{"name":"試験","Token":"dummy_one","extra":"dummy_two"},"items":[{"TOKEN":"dummy_three","x":1}],"秘密":{"n":2}}
変数 clean = C["omit_keys"](full,["token","秘密"])
表示(C["get_or"](clean,["items",0,"TOKEN"],"string","なし"))
表示(C["get_or"](clean,["dev","Token"],"string","なし"))
表示(C["get_or"](clean,["秘密","n"],"integer",0))
表示(full["秘密"]["n"])
表示(C["stringify_selected"]("toml",full,[["dev","name"]]))
表示(C["選択出力"]("env",{"MODE":"test","KEY":"dummy_four"},[["MODE"]]))''')
    assert out[:4]==["なし","なし","0","2"] and "試験" in "\n".join(out) and 'MODE="test"' in out, out
    assert "dummy" not in "\n".join(out) and "extra" not in "\n".join(out)
    for call in ['diff"](a,[])','変更概要"](1,2)','三者統合"]({"dummy":1},{"dummy":2},{"dummy":3})',
                 'merge_conflicts"](old,live,[])','merge_three_way"]([1],[2],[3])',
                 'omit_keys"](a,[])','項目除外"](a,["valid",""])','omit_keys"](a,[1])',
                 '選択出力"]("yaml",a,[["keep"],["absent"]])','stringify_selected"]("yaml",a,[["meta"]])',
                 'stringify_selected"]("yaml",a,[["x",0]])','stringify_selected"]("yaml",a,[])',
                 'stringify_selected"]("yaml",a,[[]])','stringify_selected"]("ini",[],[["x"]])']:
        out=run(merge+f'''表示(is_null(C["{call}))
表示(C["last_error"]())''')
        assert out[0]=="真" and out[1] and "dummy" not in out[1], (call,out)
    (work/"many.yaml").write_text("- 0\n"*1025)
    assert run(review+'表示(is_null(C["diff"]([],C["load"]("many.yaml"))))')==["真"]

    (work / "sample.yml").write_text("ユーザー:\n  - 名前: 花子\n    active: true\ntext: |\n  abc\n")
    (work / ".env.local").write_bytes(b"\xef\xbb\xbfexport ID='001' # id\r\nEMPTY=\r\n")
    (work / "a.ini").write_text("x=1\n[接続] ; test\nurl=https://a/#b ; comment\n")
    (work / "a.toml").write_text('[[item]]\nx = 0xFF\nday = 2026-12-30\n')
    out = run(r'''取り込む "./hajimu_config.hjp" として C
変数 y = C["load"]("sample.yml")
表示(y["ユーザー"][0]["名前"])
表示(y["ユーザー"][0]["active"])
表示(C["save"]("b.yaml", y))
表示(C["読む"]("b.yaml")["ユーザー"][0]["名前"])
変数 envdata = C["読む"](".env.local")
表示(envdata["ID"])
表示(envdata["EMPTY"] == "")
表示(C["形式保存"]("custom", "dotenv", envdata))
表示(C["read"]("custom", ".env")["ID"])
変数 i = C["読む"]("a.ini")
表示(i["接続"]["url"])
表示(C["保存"]("b.ini", i))
表示(C["load"]("b.ini")["x"] == "1")
変数 t = C["load"]("a.toml")
表示(t["item"][0]["day"])
表示(C["write"]("out", "toml", t))
表示(C["形式読込"]("out", "toml")["item"][0]["x"])
表示(C["解析"]("env", C["stringify"]("env", {"X": " # = "} ))["X"])
表示(C["parse"]("yaml", C["文字列化"]("yaml", [1,2]))[1])''')
    assert out == ["花子","真","真","花子","001","真","真","001","https://a/#b",
                   "真","真","2026-12-30","真","255"," # = ","2"], out

    (work/"dates.toml").write_text("""[run]
dates = [2024-02-29, 12:34:56.123456789, 2024-02-29T12:34:56, 2024-02-29T12:34:56+09:00, "2024-02-29"]
""")
    (work/"multi.yml").write_text("---\na: 1\n...\n---\n[2,3]\n---\n---\n終わり\n")
    out = run('''取り込む "./hajimu_config.hjp" として C
変数 typed = C["形式読込"]("dates.toml","toml-typed")
表示(C["write"]("copy.toml","toml-typed",typed))
変数 dates = C["read"]("copy.toml","toml-typed")["run"]["dates"]
表示(dates[0]["$toml"])
表示(dates[1]["$toml"])
表示(dates[1]["value"])
表示(dates[2]["$toml"])
表示(dates[3]["$toml"])
表示(dates[3]["value"])
表示(dates[4])
変数 docs = C["read"]("multi.yml","yaml-all")
表示(C["形式保存"]("copy.yml","yaml-all",docs))
変数 copied = C["解析"]("yaml-all",C["文字列化"]("yaml-all",C["read"]("copy.yml","yaml-all")))
表示(copied[0]["a"])
表示(copied[1][1])
表示(is_null(copied[2]))
表示(copied[3])
表示(C["stringify"]("yaml-all",C["parse"]("yaml-all","")) == "")''')
    assert out == ["真","date","time","12:34:56.123456789","local_datetime",
                   "offset_datetime","2024-02-29T12:34:56+09:00","2024-02-29",
                   "真","1","3","真","終わり","真"], out
    cases = ['parse("toml", "a=[")', 'parse("toml","x=9007199254740992")',
             'load("multi.yml")', 'parse("yaml-all","a: 1\n---\nb: [")',
             'parse("yaml","id: 18446744073709551616")','parse("yaml-all","---\n1e999")',
             'parse("yaml-all","---\nx: &a 2")', 'stringify("yaml-all",{})',
             'write("a.ini","toml-typed",{"x":{"$toml":"date","value":"2023-02-29"}})',
             'stringify("toml-typed",{"x":{"$toml":"time","value":"2024-02-29"}})',
             'stringify("toml-typed",{"x":{"$toml":"date","value":"2024-02-29\nx=2"}})',
             'parse("yaml","{x: 1, x: 2}")', 'parse("yaml","a: &b [*b]")',
             'parse("yaml","x: [")', 'parse("env","1BAD=secret")',
             'parse("ini","[broken")', 'parse("ini","x=1\nx=2")',
             'load("missing.ini")', 'save("a.ini", {"x":[1]})',
             'save("missing/a.yaml", {})', 'save("bad.xyz", {})',
             'stringify("env",{"x y":1})']
    for case in cases:
        name, args = case.replace("\n", "\\n").split("(", 1)
        out = run(f'''取り込む "./hajimu_config.hjp" として C
表示(is_null(C["{name}"]({args}))
表示(C["エラー情報"]()[0])
表示(C["last_error"]())''')
        assert out[:2] == ["真",package] and out[2] and "secret" not in out[2], (case,out)
    assert (work/"a.ini").read_text().startswith("x=1\n")
    out = run('''取り込む "./hajimu_config.hjp" として C
表示(C["parse"]("yaml","id: '18446744073709551616'")["id"])
表示(C["parse"]("yaml","id: 001")["id"])''')
    assert out==["18446744073709551616","001"], out
    (work/"limit.ini").write_bytes(b";" + b"x" * (8*1024*1024-1))
    assert run('取り込む "./hajimu_config.hjp" として C\n表示(is_null(C["load"]("limit.ini")))') == ["偽"]
    with (work/"limit.ini").open("ab") as f:
        f.write(b"x")
    assert run('取り込む "./hajimu_config.hjp" として C\n表示(is_null(C["load"]("limit.ini")))') == ["真"]
    if os.name == "nt":
        # No elevation or Developer Mode required.
        (work/"linked.ini").mkdir()
        (work/"pipe.ini").mkdir()
    else:
        (work/"linked.ini").symlink_to("a.ini")
        os.mkfifo(work/"pipe.ini")
    before = (work/"a.ini").read_bytes()
    out = run('''取り込む "./hajimu_config.hjp" として C
表示(C["新規保存"](".env",{"ID":"001"}))
表示(is_null(C["save_new"](".env",{"ID":"002"})))
表示(C["load"](".env")["ID"])
表示(C["write_new"]("stream","yaml-all",[{"a":1},2]))
表示(is_null(C["形式新規保存"]("stream","yaml-all",[])))
表示(C["read"]("stream","yaml-all")[1])
表示(is_null(C["save"]("linked.ini",{})))
表示(is_null(C["load"]("pipe.ini")))
表示(is_null(C["save"]("pipe.ini",{})))
表示(is_null(C["save_new"]("bad.env",{"A-B":1})))
表示(is_null(C["save_new"]("bad.env",{"9NAME":1})))''')
    assert out == ["真","真","001","真","真","2"]+["真"]*5, out
    assert (work/"a.ini").read_bytes()==before and not (work/"bad.env").exists()
    if os.name != "nt":
        assert (work/"linked.ini").is_symlink() and (work/"pipe.ini").is_fifo()
        assert not ((work/".env").stat().st_mode & 0o077)
    out = run('''取り込む "./hajimu_config.hjp" として C
表示(C["save"]("設定.ini",{"値":"日本語"}))
表示(C["load"]("設定.ini")["値"])
表示(C["save"]("設定.ini",{"値":"変更"}))
表示(C["load"]("設定.ini")["値"])''')
    assert out == ["真","日本語","真","変更"], out

    def create_once(i):
        path = work / f"create{i}.jp"
        path.write_text(f'''取り込む "./hajimu_config.hjp" として C
表示(is_null(C["save_new"]("once.env",{{"ID":{i}}})))''')
        return subprocess.check_output([exe,path.name],cwd=work,text=True,timeout=15).strip()

    with ThreadPoolExecutor(max_workers=6) as pool:
        created = list(pool.map(create_once, range(6)))
    assert created.count("偽")==1 and created.count("真")==5, created
    assert (work/"once.env").read_text()==f'ID={created.index("偽")}\n'
    assert not list(work.glob(".hjp-*"))
print("config OK")
