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


def run(source):
    (work / "case.jp").write_text(source, encoding="utf-8")
    proc = subprocess.run([exe, "case.jp"], cwd=work, text=True,
                          capture_output=True, timeout=15)
    assert proc.returncode == 0, (proc.stdout, proc.stderr)
    return proc.stdout.splitlines()


with tempfile.TemporaryDirectory(dir=root) as folder:
    work = Path(folder)
    shutil.copy(root / (package + ".hjp"), work)
    assert run((root / "examples/quickstart.jp").read_text()) == ["localhost"]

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
