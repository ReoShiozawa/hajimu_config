# hajimu_config

## 公式パッケージの導入

v0.1.1 の対象は macOS arm64、Linux x64（Ubuntu 24.04）、Windows x64（MSYS2 UCRT64）です。はじむ v1.6.0 を使用します。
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
