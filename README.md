# hajimu_config

## v0.2.0 の新機能

[差分・競合の確認、三者統合、項目除外と選択出力](examples/workflow.jp) を追加しました。
型付き取得、既定値、項目の制約と一括変更にも対応します。

新機能はこのディレクトリで `make` を実行し、`取り込む "./hajimu_config.hjp" として P` で試せます。

## 公式パッケージの導入

v0.2.0 の対象は macOS arm64、Linux x64（Ubuntu 24.04）、Windows x64（MSYS2 UCRT64）です。はじむ v1.6.0 を使用します。
新しいプロジェクトでは最初に `nihongo pkg init` を実行します。

```sh
nihongo pkg add hajimu_config
```

はじむからは `取り込む "hajimu_config" として P` で使用できます。
以下のビルド手順はソースから開発する場合のものです。

macOS、はじむ v1.6.0、C++17。パッケージ直下で `make`、動作確認は
`make test HAJIMU=../../../jp/nihongo`。
Python 3 はテストの起動・結果検証専用で、利用時は不要です。

失敗は null。直後に `エラー / last_error()` で説明、
`エラー情報 / error_info()` で詳細配列を取得できます。次の通常操作で消えます。

## ビルド依存

toml++ と nlohmann/json は同梱です。libyaml は次の構成を使います。

- macOS: Homebrew の libyaml（静的）。/opt/homebrew または /usr/local。
- Ubuntu 24.04: g++、make、libyaml-dev。実行時は libyaml-0-2。
- MSYS2 UCRT64: make、mingw-w64-ucrt-x86_64-gcc、mingw-w64-ucrt-x86_64-libyaml。
  `-lyaml` で動的リンクします。配布時は同じ UCRT64 パッケージの
  `/ucrt64/bin/libyaml.dll` をはじむ実行ファイルと同じディレクトリに置くか、
  信頼できる DLL 配置先を PATH に追加してください。

macOS と Windows の別配置は `make YAML_PREFIX=/path/to/prefix`。
Windows のテストは mingw-w64-ucrt-x86_64-python を使い、
`make test HAJIMU=C:/path/to/hajimu.exe` を UCRT64 シェルで実行します。

```text
取り込む "hajimu_config" として C
変数 cfg = C["読む"]("server.toml")
if is_null(cfg):
    throw C["エラー"]()
end
表示(cfg["server"]["port"])
表示(C["保存"]("server.yaml", cfg))
```

|日本語 / English|引数|結果|
|---|---|---|
|読む / load|path|拡張子から判定して読込|
|保存 / save|path, data|拡張子から判定して保存、真|
|形式読込 / read|path, format|形式指定で読込|
|形式保存 / write|path, format, data|形式指定で保存、真|
|新規保存 / save_new|path, data|拡張子から判定し、未作成の場合だけ保存|
|形式新規保存 / write_new|path, format, data|形式指定で新規保存|
|解析 / parse|format, text|文字列から辞書または配列|
|文字列化 / stringify|format, data|設定文字列|
|重ね合わせ / overlay|base, overrides|辞書を再帰的に統合した新しい辞書|
|型指定取得 / get_typed|data, path, type|指定した型の必須値|
|既定値取得 / get_or|data, path, type, fallback|指定した型の値、未定義なら同じ型の既定値|
|検証 / validate|data, rules|全規則を満たせば真。違反・規則不正は null|
|パス設定 / set_path|data, path, value|指定した値を設定した新しい辞書または配列|
|パス削除 / remove_path|data, path|指定した項目を削除した新しい辞書または配列|
|制約違反 / schema_errors|data, schema|違反をまとめた配列。適合時は空配列。規則不正は null|
|一括変更 / apply_changes|data, changes, schema|変更後の全制約に適合した新しい設定。失敗は null|
|差分 / diff|before, after|`apply_changes` に渡せる変更列|
|変更概要 / diff_summary|before, after|値を含めず操作・パス・変更前後の型を列挙|
|競合一覧 / merge_conflicts|base, current, proposed|自動統合できないパスの配列|
|三者統合 / merge_three_way|base, current, proposed|独立した変更を統合した新しい設定。競合は null|
|項目除外 / omit_keys|data, keys|指定したキーを全階層から除いた新しい設定|
|選択出力 / stringify_selected|format, data, paths|指定した値だけを元の階層で文字列化|

形式は toml、yaml / yml、ini、env / dotenv。ファイル名 .env と .env.local 等も判定。
UTF-8、最大8 MiB、NUL不可。重複キーはエラー。保存は同じディレクトリの
一時ファイルを同期して置換します。コメント、元の順序、ファイル権限は維持しません。

初期設定の作成には `C["新規保存"](".env", {"MODE":"local"})`、
複数文書には `C["write_new"]("初期.yaml", "yaml-all", docs)` を使えます。
成功は真、既存ファイルや作成失敗は null。新規保存は同期済み一時ファイルを
POSIX ではハードリンク、Windows では置換なしの MoveFileExW で公開するので、
同時作成でも後続の保存は先行ファイルを置換しません。

信頼できる親ディレクトリを使用してください。POSIX では新規ファイルは最大0600、
Windows では保存先ディレクトリの ACL でアクセスを制限してください。
通常保存でも保存先自身がシンボリックリンク・FIFO・ディレクトリなら拒否します。
読込時はリンクをたどり、開いた実体が通常ファイルであることとサイズを確認します。
YAMLで整数として読み込める範囲は ±9007199254740991 です。長いIDは
引用符で囲んで文字列として保存してください。

- TOML: 通常の toml は従来どおり日時を文字列として扱います。型保持は下記 toml-typed を指定。null、非有限値、安全な整数範囲を超える整数は非対応。
- YAML: 通常の yaml は単一文書専用で最上位は辞書か配列。複数文書には yaml-all を指定。キーは文字列。引用なしの真偽値、null、~、空値、JSON形式の数値を型変換します。引用文字列はそのまま。タグ、アンカー、別名、複合キーは未対応。深さ64（文書配列を含む）、ストリーム全体で値10万件まで。
- INI: 直下のキーと1段の [section] に対応。区切りは =、コメントは # または ;。
- .env: 英字または _ から始まる英数字と _ のキー。export 接頭辞、# コメントに対応。シェル実行・変数展開・環境変更はしません。
- INI / .env: 読込値はすべて文字列。引用なしの行内コメントは空白の後から。単引用符はリテラル、二重引用符はJSONエスケープ。物理行をまたぐ引用は不可。保存時は数値・真偽値も受け付けます。

`../../../jp/nihongo examples/quickstart.jp` はカレントの example.toml を置換します。

## 設定の重ね合わせと起動時の検証

```text
取り込む "hajimu_config" として C
変数 base = {"api":{"host":"localhost","port":8080,"peers":["a","b"]}}
変数 local = C["解析"]("yaml", "api: {port: 8443, peers: [local]}")
if is_null(local):
    throw C["エラー"]()
end
変数 cfg = C["重ね合わせ"](base, local)
if is_null(cfg):
    throw C["エラー"]()
end
変数 rules = [[["api","host"],"文字列"], [["api","port"],"整数"], [["api","peers",0],"string"]]
if is_null(C["検証"](cfg, rules)):
    throw C["エラー"]()
end
表示(C["型指定取得"](cfg, ["api","host"], "string"))
表示(C["get_typed"](cfg, ["api","peers",0], "文字列"))
表示(C["既定値取得"](cfg, ["api","timeout"], "整数", 30))
```

結果は `localhost`、`local`、`30`。入力は変更しません。両方が辞書の箇所だけ
再帰的に統合し、それ以外は右側で置換します。配列は連結せず、null はキーを
削除せず値として残します。`toml-typed` の日時も通常の辞書として扱います。

- 取得・検証の起点は辞書か配列です。パスは最大64段、`[]` は起点そのものです。
  文字列はキー（`"a.b"` も1キー）、0以上の整数は配列の添字で、0から数えます。
- 型名は `文字列 / string`、`数値 / number`、`整数 / integer`（±9007199254740991以内）、
  `真偽値 / bool`、`配列 / array`、`辞書 / dict`。暗黙の型変換はありません。
  例として、INI の `"80"` は文字列であり、整数の検証には通りません。
- `get_or` はキーの欠落・配列の範囲外だけを補います。明示的な null、途中の構造違い、
  不正な添字、型違いはエラーです。既定値も使用の有無にかかわらず型を検査します。
- `validate` は `[パス, 型名]` を1～1024件、順番に検査します。最初に失敗した
  規則の番号（1始まり）をエラーに含め、キーや値は表示しません。未指定のキーは許容します。
  値の範囲や配列全体の要素型を検査する場合は次の `schema_errors` を使います。

## 制約の確認と一括変更

パッケージ直下で `make` 後、`../../../jp/nihongo examples/advanced.jp` を実行します。
[応用例](examples/advanced.jp) は配信設定の違反を列挙し、宛先を入れ替えてからポートと
方式を一緒に修正します。出力は `2`、`8443`、`西`、`旧`。ファイルは作成しません。

```text
取り込む "./hajimu_config.hjp" として C
変数 draft = {"server":{"port":0,"debug":真}}
変数 port = {"path":["server","port"],"type":"整数","min":1,"max":65535}
変数 mode = {"path":["server","debug"],"type":"bool","required":偽,"enum":[偽]}
変数 issues = C["制約違反"](draft,[port,mode])
if is_null(issues):
    throw C["エラー"]()
end
表示(長さ(issues))
変数 edits = [["set",["server","port"],443],["remove",["server","debug"]]]
変数 ready = C["一括変更"](draft,edits,[port,mode])
if is_null(ready):
    throw C["エラー"]()
end
表示(ready["server"]["port"])
```

`schema` は規則辞書の配列（1～1024件）。`validate` 用の2要素配列とは異なります。
各規則の `path` と `type` は必須で、パスと型名は `get_typed` と共通です。
規則を指定していない項目は許容します。制約名の誤記、対象型と合わない制約、
逆転した範囲は規則自体のエラーです。

|制約|意味|
|---|---|
|`required`|真偽値。省略時は真。偽で許すのは欠落だけで、明示的な null や途中の型違いは違反|
|`min` / `max`|数値・整数の下限と上限。端点を含む|
|`min_length` / `max_length`|0以上の整数。文字列は Unicode コードポイント数、配列は要素数、辞書はキー数。端点を含む|
|`enum`|文字列・数値・整数・真偽値の同じ型の候補を1～256件。暗黙の型変換なし|
|`items`|配列の各要素に要求する型名。例: `"items":"文字列"`。空配列を拒む場合は `"min_length":1` も指定|

`schema_errors` は規則順に `{"rule":1,"code":"min","message":"下限未満です"}`
のような辞書を返します。規則番号は1始まりです。`code` は制約名または
`type`（型違い）、`structure`（途中の構造違い）です。`items` は最初の不一致だけを
0始まりの `index` 付きで報告します。設定のキーや値を報告に含めません。

- 更新・削除パスは1～64段で、親は存在している必要があります。辞書ではキーを
  追加・置換でき、配列では添字が長さと同じ場合だけ末尾に追加できます。
  存在しない項目の削除はエラーです。配列を削除すると後続の添字が詰まります。
- `apply_changes` は `["設定",path,value]` または `["削除",path]` を0～1024件、
  順番に適用します。`set` / `remove` も使えます。最後にだけ制約を検査し、
  失敗すると最初の変更番号または規則番号を `last_error` で確認できます。
  どの操作も入力を変更せず、途中の結果は返しません。保存は別途 `save` 等で行います。

## 設定変更のレビューと共有

パッケージ直下で `make` 後に `../../../jp/nihongo examples/workflow.jp` を実行します。
[実行例](examples/workflow.jp) は同じ設定を元に片方で台数、もう片方でポートを変え、
競合確認、統合、差分の検証・適用、共有用 YAML の出力と再解析を行います。
出力は変更数 `1`、ポート `8443`、台数 `3`。ファイルは作成しません。

```text
取り込む "./hajimu_config.hjp" として C
変数 old = {"api":{"port":80,"memo":"見本"}}
変数 nextCfg = C["パス設定"](old,["api","port"],443)
変数 overview = C["変更概要"](old,nextCfg)
if is_null(overview):
    throw C["エラー"]()
end
表示(overview[0]["op"])
表示(C["選択出力"]("yaml",nextCfg,[["api","port"]]))
```

### 差分と統合

- どの操作も入力は変更しません。比較・統合する設定の起点は同じ型の辞書同士または
  配列同士です。`diff` は辞書をキー、配列を添字で比較します。配列の削除は末尾から、
  追加は先頭側から順に実行できる変更列です。移動の検出や最短手順の保証はありません。
  `C["一括変更"](before, changes, rules)` に渡して最終状態を検査できます。
  逆向きの変更列は `C["差分"](after,before)` です。適用先は比較時と同じ設定にしてください。
- `diff_summary` の要素は `op`（add / remove / replace）、`path`、`before_type`、
  `after_type` です。型は dict / array / string / number / bool / null で、欠落は missing。
  `diff` は新しい値を含むので、レビュー記録には概要を使用してください。
  概要や競合一覧にもキー名・添字は含まれます。
- `base` は共通の元設定、`current` は現在の設定、`proposed` は変更案です。
  一方のみの変更や双方が同じ変更をした場合はその結果を採用し、辞書同士の独立した
  変更は再帰的に統合します。同じ項目への異なる変更、削除と変更の競合は自動解決しません。
  配列は一単位として扱い、双方が異なる変更を加えた場合は配列全体のパスを報告します。
  競合なしは `[]`、起点自体の競合は `[[]]`。統合に失敗しても部分結果は返しません。
- 差分・概要・競合一覧は各1024件、出力パス中のキー名は合計8 MiBまで。
  最終的な設定の保存や適用先との排他制御は呼び出し側で行います。

### 共有範囲の指定

- `omit_keys` は空でないキー名を1～1024件指定します。配列内の辞書にも適用し、
  ASCII 英字の大小を区別せず一致するキーと値全体を除きます。未指定のキーや
  文字列の一部は変更しないため、未知の項目を含む設定の共有には `stringify_selected` を使います。
- `stringify_selected` は辞書から許可したパスだけを取り出します。キー名は完全一致で、
  1～64段の文字列パスを1～1024件指定します。指定先が欠落、辞書、配列の場合や
  配列添字の指定はエラーです。新しい項目を自動的に含めることはありません。
  出力形式は `stringify` と同じ制限を受けます（起点が辞書のため yaml-all は不可）。
  許可した値自体の内容は検査しません。

## 日時と複数文書

拡張子 .toml / .yaml の自動判定は従来形式です。以下は読込・保存の両方で
同じ形式を指定してください。文字列の解析・文字列化にも使えます。

```text
取り込む "hajimu_config" として C
変数 cfg = C["形式読込"]("job.toml", "toml-typed")
if is_null(cfg):
    throw C["エラー"]()
end
cfg["start"] = {"$toml":"offset_datetime","value":"2026-12-30T09:00:00+09:00"}
表示(C["形式保存"]("next.toml", "toml-typed", cfg))
変数 docs = C["parse"]("yaml-all", "---\na: 1\n---\n[2, 3]")
表示(C["write"]("batch.yaml", "yaml-all", docs))
```

- `toml-typed`: 日時を上記2キーの辞書に変換。型名は date、time、local_datetime、
  offset_datetime。日付・時刻の妥当性と型の一致を保存前に検査します。日時のような
  通常文字列は変換しません。$toml は予約キーで、同名キーのある元ファイルは拒否します。
  表記は正規化されます（例: UTC は Z、小数秒は最大9桁）。
- `yaml-all`: 文書順の配列。各要素は辞書・配列・スカラー・null に対応。
  空ストリームは空配列、明示的な空文書は null です。各文書の先頭に --- を出力します。
  途中の文書にエラーがあれば全体を失敗とし、部分結果は返しません。

### スキーマを通した読込と書込

`load_checked(パス, schema) / 検証読込` は通常の読込と同時にスキーマを検証します。破損、未知の設定版、型や許容範囲の違いはnullになり、ファイル修正や自動初期化はしません。

`save_checked(パス, data, schema) / 検証保存` と `save_checked_new(パス, data, schema) / 検証新規保存` は、書込前に全規則を検証し、さらに指定形式で一旦文字列化・再解析して内容が変化しないことを確認した後で原子的に保存します。失敗しても従来の設定を維持します。新規保存版は既存名を拒否します。

```hajimu
取り込む "hajimu_config" として C
var rules = [{"path":["version"],"type":"integer","enum":[1]}, {"path":["zoom"],"type":"number","min":0.5,"max":4}]
表示(C["検証新規保存"]("prefs.toml",{"version":1,"zoom":1.25},rules))
表示(C["検証読込"]("prefs.toml",rules))
```

未知のキー自体を一律に禁止する機能ではありません。必要なキーには制約を設定してください。壊れた設定は呼び出し側がバックアップを確認し、復元と上書きを別操作として扱ってください。保存内容の同等性確認は競合する複数書込のCASではありません。

## 世代付き設定履歴（開発版）

専用の既存ディレクトリに、レイアウトや個人設定の検証済みスナップショットを
`revision-1.yaml` から順次新規保存します。旧ファイルは上書きしません。

- `設定履歴保存 / revision_commit(dir, expected, data, schema)`：
  先頭世代が expected の時にだけ新世代を保存し、その番号を返します。
  初回の expected は 0。同じ expected の二重保存は一方だけ成功します。
- `設定履歴読込 / revision_read(dir, generation, schema)`：
  世代と設定を `{"generation":番号,"data":設定}` として返します。
  0 は最新。過去の世代を読み直して、新世代として保存する明示的な復元が可能です。
  最新が破損していれば同じ履歴への追加保存も失敗します。無断で過去の設定に戻さず、
  必要なら有効な旧世代を別の空ディレクトリに保存してください。

1履歴8 MiB、最大4096世代。欠番、未知の項目、リンク、世代不一致、制約違反を拒否。
保存ファイルは同一ディレクトリで同期してから新規公開します。専用ディレクトリの管理者を
信頼するローカル機能で、外部の直接書換え・削除・ディレクトリ変更や電源断後の永続性まで
保証するものではありません。履歴の削除、ネットワーク共有、暗号化は行いません。
