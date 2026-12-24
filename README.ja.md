# ツクラク (Tsukuraku) — AI が作画する HMI

[English](README.md) | **日本語** | [简体中文](README.zh-CN.md)

> 英語版（[README.md](README.md)）が基準です。この日本語版は訳で、内容が食い違うときは英語版が正しいものとします。

[![CI](https://github.com/bamchoh/tsukuraku/actions/workflows/ci.yml/badge.svg)](https://github.com/bamchoh/tsukuraku/actions/workflows/ci.yml)

> **AI に任せて、楽々 HMI 作画。**

ツクラクは、**画面を AI に描いてもらえる HMI デザイナーとランタイム**です。Claude などの AI に
「メーター 3 つと XY グラフ、状態の表がある生産画面を作って」のように頼むと、AI が画面を書き、ランタイムで描き、
その画像を見て自分で直します。開いているデザイナーが結果を読み直すので、仕上げは手で行えます。
できたプロジェクトは、PC でも、タッチパネル（Raspberry Pi などの Linux ボード）でもそのまま動き、
Modbus、SLMP（MELSEC）、FINS（オムロン）、S7（シーメンス）、EtherNet/IP（Rockwell の Logix、オムロンの NJ / NX）、OPC UA、MQTT で PLC につながります。

![客の言葉での依頼、AI が描いて直すくり返し、完成した画面が動く様子](docs/images/demo_ai_ja.gif)

*依頼は 1 つ、3 分 24 秒、描いて直すのを 6 回、人の手直しは無し。この道具を手引き（skill）でしか知らない新しい AI が
作った画面です。各回の画像と AI のメモは [`projects/bottling/renders`](projects/bottling/renders) にあります。*

名前は「作る」＋「楽」です。

**[マニュアル](https://bamchoh.github.io/tsukuraku/)**（画面を作る人と、装置の前の人向け）。**初めての方へ: [最初の 5 分](docs/quickstart.md)**（英語）。ダウンロードして、デモを開き、AI に画面を作らせるところまで。バージョンは 0.x です（[バージョン](#バージョン)）。

**手元に PLC はありますか？** Siemens S7、EtherNet/IP（ロックウェル、オムロン NJ / NX）、MELSEC、オムロン FINS のドライバーは、
まだ実機で試せていません。[試し方](docs/plc-testing.md)（英語、20 分ほど）: ドライバーごとに試験用プロジェクトがあり、作ってもらう試験用の領域以外は読むだけです。
結果は報告用の書式で送れます（日本語で大丈夫です）。

| | | |
| --- | --- | --- |
| ![生産: メーター、XY グラフ、表](docs/images/demo_production_ja.png) | ![記録: ログ表示とアラーム集計](docs/images/demo_reports_ja.png) | ![予定: 日付と時刻、データ転送、音、メール](docs/images/demo_planner_ja.png) |

デモのこの 3 画面と、スケジュールと音とデータ転送の設定は、**Skill だけを渡した AI が作ったもの**です（説明書もソースも見せていません）。

![BAKERY LINE: ラインのライブビュー。故障を起こし、リセットし、ラインを止めるところ](projects/bakery/renders/live.gif)

パン工場の HMI 一式 **BAKERY LINE**（`projects/bakery`）も同じやり方で作りました。AI に Skill と空の 1280x720 のプロジェクトとお客様の依頼文だけを渡し、
21 画面と、アラーム、トレンド、レシピ、変数ロギング、値を動かすシミュレーションまでを書かせています。

### AI が画面を描ける仕組み

1. **画面はテキストです。** プロジェクトは `project.json` と、画面ごとの JSON ファイルです（HML: ランタイムが読む HMI の記述形式）。AI はふつうのファイルとして書けます。
2. **Skill が書き方を教えます。** `tools/skill/hml-screens/` に、部品、プロパティ、動作の一覧（デザイナー自身の定義から生成するので、ずれません）、
   レイアウトとタッチの決まり、そのまま動く見本があります。デザイナーと一緒に配られます。
3. **ランタイムが確かめます。** `hml_runtime --check --render` は、ウィンドウを出さず、機器にもつながずに、間違い
   （知らないキー、ないタグ、訳のない文字）の一覧と、各画面の画像を出します。AI は両方を見て自分で直します。
4. **頼めば接続も書きます。** アドレス表（CSV、表計算、PLC のラベル一覧）を渡すと、AI がタグとドライバーの割り付けを書きます
   （`tools/skill/hml-screens/reference/drivers-guide.md`）。読むだけから始め、書き込みは許した所だけ、パスワードはファイルに書きません。
   `--check` は各ドライバー自身にアドレスを読ませ、ないデバイス、2 回使われたタグやアドレス、数値のレジスタに文字列、などを知らせます。
   接続を試すのはあなたです（AI は実機につなぎません）。
5. **古い HMI の写真から。** HMI を入れ替えるなら、今動いている画面を 1 枚ずつ写真に撮って（紙に描いても）AI に渡します。同じものを
   同じ場所に、同じ言葉と色の意味で、プロジェクトの見た目で作り、写真からは分からないこと（値の出どころ、ボタンが本当にすること）は
   推測せずに表にして聞きます
   （`tools/skill/hml-screens/reference/from-photo.md`）。まっさらな AI で、きれいな画面写真、斜めで映り込みのある写真、
   手描きのスケッチの 3 つを試しました。試しの絵はスクリプトで作ったもので、本物の装置の写真ではまだ試していません（`tests/ai_trials/from_photo/`）。
6. **HMI 一式を、一行ずつ確かめて。** 機械やライン、仕様書から作るときは、AI がまず HMI のすること（設備、操作、アラーム、画面、
   分からない点）を書き、あなたの確認を待ちます。それから作り、操作、アラーム、画面の流れごとのシナリオ（`--test`）と `--check` で
   一行ずつ確かめます。シナリオはプロジェクトに残ります（`tools/skill/hml-screens/reference/whole-hmi.md`。
   依頼文からと仕様書からの 2 通りを新しい AI で試しました: `tests/ai_trials/whole_hmi/`）。
7. **デザイナーが追いかけます。** AI が変えたファイルを読み直し、問題一覧を出します。位置も見た目も、あとから手で直せます。

しないこと: AI は PLC との接続を設定しません（ドライバー、ユーザー、装置の設定は人が決めます）。画面の**意味**
（出すタグ、単位が正しいか）は、人の目で確かめる必要があります。デモで試したのは、1 つのモデルで 1 回です。→「AI に画面を作ってもらう（Skill）」

### 入っているもの

- **デザイナー**（`hml_designer`）: 画面、タグ、アラーム、レシピ、多言語の文字、装置へのデプロイを GUI で行います。
- **ランタイム**（`hml_runtime`）: アラーム、トレンド、レシピ、変数 / 操作 / システムのログ、ユーザーとレベル、Lua スクリプト、スケジュール、音、
  メール、ログの送信、機器間のデータ転送、遠隔操作（VNC）、OPC UA サーバー。
- **デモ**（`projects/`）: `demo`（800x480）、`factory`、`metro`、3.5 インチのパネル用の 480x320 のプロジェクト。

実行ファイルとファイル形式は、短い名前 `hml` のままです（`hml_runtime`、`hml_designer`、`.hmlproj`）。

## ランタイムの概要

ランタイムは、JSON で書いた画面定義を LVGL (v9.6) で描画し、タグ（プロセス変数）とウィジェットを
双方向にバインドします。PC 上では SDL2 ウィンドウで、Raspberry Pi などの
Linux ボードでは framebuffer / DRM + evdev（タッチパネル）で動作します。
データソースはドライバー方式で、Modbus、SLMP、FINS、S7、EtherNet/IP、OPC UA（クライアントとサーバー）、MQTT を同梱しています。デモの値は
`simulation` の設定でひとりでに動きます。
ランタイム本体は C++17 で書かれています（LVGL 本体は C ライブラリのまま利用）。

```
project.json ──┬── tags      : 名前付き変数（bool/int/float/string）
               ├── drivers   : modbus_tcp / slmp / s7 / enip / opcua_client ... がタグを読み書き（simulation: デモの値）
               ├── screens   : screens/*.json → LVGL ウィジェットに展開
               │                 bind でタグ⇔ウィジェットを接続、on_click 等でアクション
               └── scripts   : Lua スクリプト（起動時 / 周期 / タグ変化 / 画面の表示と非表示 / イベント）
```

## ビルド（Windows / MSVC）

必要なもの: Visual Studio 2022 以降 (C++ ツール), CMake 3.24+, Ninja, ネットワーク接続
（初回に LVGL / SDL2 / nlohmann-json / Lua / SQLite / open62541 / webview / WebView2 SDK をダウンロードします）。OPC UA サーバーを組み込むには
Python 3 も必要です（open62541 のコード生成に使用。不要なら `-DHML_OPCUA=OFF`）。

```
build.cmd            # Release ビルド → build\bin\hml_runtime.exe
build.cmd Debug
```

### 単体テスト

`tests/` に [doctest](https://github.com/doctest/doctest) の単体テストがあります。LVGL はメモリ上のディスプレイで
ヘッドレスに動かし（`tests/lvgl_fixture.hpp`）、ティックを手動で進めるのでタイマーや画面遷移も決定的にテストできます。

テストは大きさ（Google の分け方）で分けてあり、大きさごとに流すときが決まっています。

| 大きさ | 中身 | 時間 | いつ |
| --- | --- | --- | --- |
| 小（small） | 1 プロセスの中だけ、ネットワークも待ち時間もなし: 部品、画面、設定、スクリプト、ログ、翻訳 | 約 10 秒 | ビルドのたび: `ctest --test-dir build -L small` |
| 中（medium） | localhost の模擬サーバー、接続の切断や応答なしの待ち（ドライバー、デプロイ、VNC、メール、送信） | 約 3 分 | CI: PR では Linux、マージのあとは Windows と Linux: `ctest --test-dir build -L medium` |
| 大（large） | カラクリ（PLC シミュレーター）、実際の PLC、Raspberry Pi | 手作業 | リリースの前（以下の節） |

中のテストは `tests/CMakeLists.txt` に並べたファイルで、新しいテストのファイルは小になります。小のテストで 2 秒を超えるものがあると、
小の実行はその名前を挙げて失敗します（中のファイルに入れるべきテストです）。

多くのテストは、ISO/IEC 25010 の品質特性の名前のテストスイートにも入っています: `functional suitability`（機能適合性）、
`performance efficiency`（性能効率性）、`compatibility`（互換性）、`usability`（使用性）、`reliability`（信頼性）、`security`（セキュリティ）、`maintainability`（保守性）、`portability`（移植性）、
`safety`（安全性）。`hml_tests -ts=safety` でその 1 つを実行し、`hml_tests -lts` で一覧を出します。

| テスト                                               | 対象                                                                                                                        |
| ---------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------- |
| `test_util.cpp`, `test_jsonutil.cpp`, `test_tag.cpp` | ヘルパー、JSON アクセサ、タグストア（型変換、リミット、通知）                                                               |
| `test_project.cpp`, `test_demo_projects.cpp`         | project.json の読み込みとバリデーション、同梱プロジェクトが全画面ビルドできること                                           |
| `test_ui.cpp`, `test_screenshot.cpp`                 | 全ウィジェット種別、スタイル、バインディング（双方向含む）、アクション、画面遷移、BMP 出力                                  |
| `test_ui_conditions.cpp`, `test_value_map.cpp`, `test_ui_data_display.cpp` | バインドの条件（タグとタグの比較、文字と数値）、値の対応表（`map`、`"@ID"` の文字）、入力付きの数値と文字とパスワード表示 |
| `test_press_release.cpp`, `test_touch_filter.cpp` | 押している間だけの指令（指が外れても OFF になる）、スイッチは軽く押したときだけ変わる、タッチのフィルター（止めた指は 1 点、ドラッグは追う） |
| `test_screen_tag.cpp`, `test_clock_tags.cpp` | `sys.screen` が表示中の画面を追うこと、日付と時刻のタグ |
| `test_bar_chart.cpp` | 棒グラフ（区間ごとのカウンターの増え、リセットをまたいでも。データログやグループがないときは空の棒） |
| `test_splash.cpp` | 起動時の画像（`display.splash`: 画像がないときは題名、中央に置き、入らないときだけ縮める） |
| `test_system_settings.cpp` | システム設定のページ（ページのタグと画面、適用、情報とネットワークとドライバーごとのページ、システム設定の「アドレス」、レベル） |
| `test_driver_registry.cpp`, `test_driver_sim.cpp`    | ドライバーの登録 / 起動 / 停止、シミュレーション波形                                                                          |
| `test_animate.cpp`                                   | アニメーション（点滅がタグで始まり止まると元に戻る、移動、回転、拡大、色、コマ送り、回数、**表示していない画面と閉じたポップアップでは動かない**、**1 秒に 3 回より速く点滅しない**、書き間違いの警告、動作中に画面を消しても安全） |
| `test_images.cpp`                                    | 画像（PNG / JPEG / BMP / GIF、`fit`、JPEG / BMP は元の大きさだけ、背景画像、タグに連動する画像、**壊れたファイルも、ないファイルも、大きすぎるファイルも、プロジェクトの外のファイルも表示しない**（タグで指定された場合も）） |
| `test_check_connect.cpp` | `--check` のつながりの助言（押しても何もしないボタン、値の出どころがないタグやどこにも使われないタグ、どこからも開けない画面。スクリプトが組み立てる名前。同梱のプロジェクトには出ない） |
| `test_scenario.cpp` | シナリオ（`--test`）。手順とその行、`within_ms`、`press`（goto、ポップアップ、`hold_ms`。ポップアップに隠れた部品、レベルの足りない部品、無効の部品、出ていない部品、同じ名前が 2 つある部品は押せない）、画面とポップアップとアラームの `expect`、メモリとして動く PLC（rw、`wo`、`ro`、`write_ranges`、inc と toggle）、シミュレーションが動かないこと、ファイルの間違い。`scenario_cli.cmake` は `--test` そのものを流す |
| `test_check.cpp`                                     | プロジェクトの検査（`--check`: 正しいプロジェクトは 0 件、ランタイムが黙って無視する 26 種類の間違いを場所付きで検出、フォントにない文字、壊れたファイル、出荷プロジェクトと Skill の見本が 0 件）、PNG のスクリーンショット |
| `test_capabilities.cpp` | プロジェクトができること（`--capabilities`）: 画面を描くだけのプロジェクト、書き込む機器（読むだけの機器や止めてあるドライバーは出ない）、メール / アップロード / MQTT、OPC UA サーバーと VNC、トリガーのあるスクリプト / スケジュール / データ転送、**fingerprint は一覧に従い、画面には従わない**、画面のボタンが持つスクリプト、プロジェクトのフォルダーの外は読まない |
| `test_driver_fins.cpp`                               | FINS（アドレスの書き方、FINS/TCP とコマンドのバイト列、壊れた応答、模擬サーバーとの読み書きと終了コードと再接続）           |
| `test_driver_s7.cpp`                                 | S7（アドレスの書き方、接続とセットアップと読み出しと書き込みのバイト列、**すべてのパーサーにでたらめか途中で切れたか長すぎるバイト列**、模擬 PLC との全領域と全データ型の読み書きをバイト単位で照合、ビットはビットとして書く、書き込みの制限、PLC が答えた PDU 長（240〜480）に合わせた分割、1000 タグを 5 回の要求で、項目の拒否 / 要求の拒否（PUT/GET 不許可）、無応答、別の要求への応答、11 種類の壊れた応答、切断と接続の拒否、切断中の書き込みがたまらない、誤った行への `--check` の指摘） |
| `test_driver_enip.cpp` | EtherNet/IP（タグ名の書き方、セッション / ルート / Read Tag / Write Tag / Read Modify Write / Multiple Service Packet のバイト列、**すべてのパーサーにでたらめか途中で切れたか長すぎるバイト列**、模擬 Logix コントローラーとの全型の読み書きをバイト単位で照合（メンバー、プログラムのタグ、1〜3 次元の配列、整数のビットだけの書き込み、Logix の STRING）、PLC の答えた型、ルート（スロット、IP アドレス、なし）と空のスロットへのルート、名前での `write_ranges`、500 バイト以内の Multiple Service Packet とそれがないときの切り替え、配列の要素のまとめ読みと分け直し、1000 タグを 10 回の要求で、ないタグをタグごとに伝える、断られた要求で接続を切らない、17 種類のおかしな応答（無応答と切断を含む）、セッションの拒否と無視、切断中の書き込みがたまらない、誤った行への `--check` の指摘） |
| `test_alarm_stats.cpp`                               | アラームの集計（回数と時間、期間の端、記録の欠けと時計の変更、CSV の式の無害化、10 万件の時間、部品）                       |
| `test_xy_chart.cpp`                                  | XY グラフ（点の追加と破棄、変化時、複数の曲線、消去、数値でない値、極端な設定、描き直しの回数、`--check`）                   |
| `test_table.cpp`                                     | 表（タグへの追従、`format` と `map`、極端な行数や列数と壊れた設定、1000 行の時間、`--check`）                               |
| `test_datetime.cpp`                                  | 日付と時刻の入力（うるう年と月末、書式、数値との変換、ローラーとタグ、レベル、操作ログ、`--check`）                        |
| `test_meter.cpp`                                     | メーター（針と数字、範囲外の値と数値でない値、極端な設定、描画時間、`--check`）                                                 |
| `test_log_view.cpp`                                  | ログの画面表示（ページと絞り込みと期間、SQL 注入、壊れた文字、10 万行の時間、レベル、`--check`）                           |
| `test_karakuri.cpp`                                  | Karakuri（PLC シミュレーター）を相手にしたデバイスモニターの読み書き。`tools/karakuri_check.py device` から動かすときだけ実行                           |
| `test_vnc.cpp`, `test_transfer.cpp`                  | 遠隔表示（認証、ピクセル形式、差分、内蔵クライアントとの接続、**プロジェクトのパスワードでは開かない: 誰がつなげるかは装置で決める**）、USB メモリでの更新とバックアップ                           |
| `test_driver_slmp.cpp`                               | SLMP（デバイスの書き方、要求と応答のバイト列、壊れた応答や他のプロトコルの応答や長すぎる応答とランダムなバイト列の拒否、疑似サーバーに対する読み書き（全データ型と 3E / 4E）、書き込みの制限、終了コードと無応答と切断からの復帰、1000 点のまとめ読み） |
| `test_driver_mqtt.cpp`                               | MQTT（パケットのバイト列、残り長さの境界、壊れたパケットの拒否と 10 万個のランダムなパケット、疑似ブローカーに対する送信、状態トピックと遺言、指令の受信、**指令の検査**（範囲外、数値でない、長すぎる、UTF-8 でない、登録していないトピック、ワイルドカード）、**TLS**（正しい CA で接続、別の CA や別のホスト名の証明書を拒否、verify なしの警告、平文の拒否、パスワードがログに出ない）、拒否からの再試行、切断中は最新の値だけ送る、QoS 1 の再送、停止がすぐ終わる） |
| `test_driver_opcua_client.cpp`                       | OPC UA クライアント（同じプロセスの open62541 サーバーを相手に: ノードの読み込みとサブスクリプション、`rw` の行だけ書き込み、**署名と暗号化**、**別の証明書のサーバーを拒否**、verify なしの警告、信頼する証明書がないと起動しない、平文で暗号化専用サーバーにつながらない、ユーザー名とパスワード（間違いの拒否、ログに出ない）、型に入らない値を書かない、サーバーの停止と復帰、停止がすぐ終わる、装置の証明書を 1 度だけ作る、ゲートウェイがノードに返す BadNoCommunication は拒否で接続はそのまま、切れたセッションは短いタイムアウトでサーバーから消える） |
| `test_driver_modbus.cpp`                             | テスト内の疑似 Modbus TCP サーバーに対するエンドツーエンド（全エリア、全データ型、書き込み、再接続）                        |
| `test_driver_modbus_serial.cpp`                      | Modbus RTU / ASCII（フレームと CRC / LRC、複数ユニット、壊れた応答、無応答からの復帰、疑似シリアルポート） |
| `test_driver_opcua.cpp`                              | open62541 クライアント API で OPC UA サーバードライバーを読み書き                                                             |
| `test_system_log.cpp`                                | システムログ（SQLite への記録、繰り返しの集約、保持件数、CSV エクスポート、スレッドからの書き込み）                         |
| `test_recipe.cpp`                                    | レシピ（読み込み、選択、書き込み、保存、値の変更、削除、範囲外なら何も書かない、書き込み後の確認、装置での保存と再起動後の読み戻し、壊れたファイルや書けないとき、CSV の数式エスケープと取り込みの検証と大きさの上限、名前とブック名（パスにならない）、ランダムなバイト列、レベル、レシピ表の部品と確認ダイアログ）、`write_file_atomic` |
| `test_alarm_view.cpp`                                | アラームの確認（発生と復帰と確認の全順序）、再起動後の状態、履歴のページ送りと絞り込み、古い DB への列追加、確認のレベルと記録、一覧とバナー、1000 件の性能、SQL インジェクション、制御文字、不正な UTF-8 |
| `test_trend.cpp`                                     | トレンド（区間ごとの最小と最大と最後、短いピークが消えない、bool と文字列のタグと点を含むタグ名、1 分ごとの要約の書き込み、要約と記録の組み合わせが記録だけの結果と一致、名前の SQL インジェクション、100 万件の速さ、部品の移動、拡大縮小、凡例、存在しないグループ） |
| `test_logs.cpp`                                      | 変数ロギング（各トリガー）、アラーム（発生 / 復帰）、操作ログ（ウィジェットとアクション、パスワードの伏せ字）、CSV エクスポート |
| `test_key_service.cpp`                               | 鍵の管理（SHA-256 / フィンガープリント、公開鍵の検証、authorized_keys の編集、受付プロトコル、Keys ページ）       |
| `test_deploy.cpp` | SSH なしのデプロイ（証明書は 1 度作って保つ、鍵ファイルは持ち主だけ、既定はオフでポートは閉じている、**承認されていないデザイナーには何も教えず何も受け取らない**、装置での承認、ファイルが変わらずに届く、入れ替えの失敗がデザイナーに伝わる、そのアドレスの別の装置ではデプロイを止める、でたらめか壊れたか大きすぎるか止まった送り手、システム設定の「デプロイ」 ページでの入れ替えと再起動、**前と違うことができるプロジェクトは操作者を待つ（断る、入れる、同じ一覧は次からそのまま入る、誰も答えない、たずねない設定）**、**ランタイムは装置が許可したデザイナーからだけ、その装置で起動できるものだけ**、ランタイムとプロジェクトで再起動は 1 回） |
| `test_popup.cpp`                                     | ポップアップ（開く、モーダル、重ねる、名前を指定して閉じる、戻るで閉じる、画面の切り替えで閉じる、goto でも開く、ポップアップでない画面は開かない、閉じている間は更新しない、レベル、1000 回の開閉で部品が増えない） |
| `test_screen_saver.cpp`                              | 画面消灯（時間で消える、0 は消さない、**点けるタッチではボタンが押されない**（模擬タッチパネルで確認）、タグでの切り替え、ログアウト、アラームで点灯 / しない設定、ポップアップも覆う、装置での時間の変更と `project.local.json`） |
| `test_schedule.cpp`                                  | スケジュール（時刻と曜日、日付指定の 1 回、月末と年末とうるう日、**時計を進めた / 戻したときに二重に実行せず、飛ばさない**、停止中に過ぎた予定と `catch_up`、再起動後も残る、装置での変更と保存、壊れた設定、200 件の負荷、操作ログ、システム設定の「スケジュール」 ページ、`--check`） |
| `test_data_transfer.cpp`                             | 機器間のデータ転送（型の変換、変化時 / 周期 / 条件、**範囲外の値も NaN も無限大も書かない**、**起動時と切断中は書かず、再接続後は読み直してから最新の値で再開**、輪の検出、壊れた設定、100 件の負荷、システム設定の「データ転送」 ページ、`--check`）。通信はせず、接続の状態だけを言う模擬ドライバーと時計の差し替えで確かめる |
| `test_smtp.cpp`、`test_smtp_socket.cpp`              | SMTP（STARTTLS / TLS / 平文、AUTH PLAIN / LOGIN、件名の文字コード、**ヘッダーへの差し込みを防ぐ**、**暗号化されていない接続でパスワードを送らない**、STARTTLS への割り込み、応答しないサーバーや SMTP でないサーバー）。前者は 1 行ずつの模擬、後者はテスト内の TLS サーバーに実際のソケットでつなぐ（信頼できない証明書や名前の違う証明書の拒否） |
| `test_net_upload.cpp`                                | ファイルの送信（HTTP の PUT / POST、FTP のパッシブ転送を 1 行ずつの模擬で、**ファイル名やログイン情報でヘッダーもコマンドも足せない**、リダイレクトに付いていかない、PASV のアドレスを使わない、URL の検査）と、テスト内の HTTP / FTP サーバーへの実ソケットでの送信 |
| `test_upload.cpp`                                    | ログの送信の管理（ログごとのファイル、1 つずつ送る、再送とあきらめ、**送れなかったファイルが再起動後も残る**、あふれたら古いものから、パスワードが操作ログにも画面にも出ない、遅いサーバーで画面が止まらない、システム設定の「ログの送信」 ページ、`--check`） |
| `test_mail.cpp`                                      | メール通知（アラームからの送信、重要度とイベントの絞り込み、再送の間隔とあきらめ、**送信待ちが再起動後も残る**、あふれたら古いものから、パスワードが待ち行列にも操作ログにも画面にも出ない、遅いサーバーで画面が止まらない、システム設定の「メール」 ページ、`--check`） |
| `test_sound.cpp`                                     | 音（内蔵の音と音量、WAV の読み書き、**壊れた WAV やフォルダーの外のファイルを拒否**、タッチ音が鳴る部品 / 鳴らない部品とスクロール、アラーム音の繰り返しと確認での停止と消音、`mute` / `volume` の保存、**音の出口がなくても、出力が壊れていても落ちない**、アクション、システム設定の「音」 ページ、`--check`） |
| `test_template.cpp`                                  | テンプレート画面（テンプレートの部品が先で画面の部品が上、`${名前}` の置き換え、画面ごとに動く接続と動作、重ねたテンプレート、**ないテンプレート、ポップアップ、自分自身、輪でも落ちない**、50 画面の構築時間、`--check`） |
| `test_texts.cpp`                                     | 多言語（`@ID` の解決、既定の言語へのフォールバック、`@@`、存在しない ID、`sys.lang` での切り替えと不正な値の差し戻し、部品と選択肢とアラームの言語、切り替えで画面を作り直す）、フォント（どの大きさでも作れる、ない文字は組み込みフォント、`cmap` と `hmtx` の読み取り、壊れた / 切り詰めた / ランダムなフォントファイル、デモ全画面の描画） |
| `test_users.cpp`                                     | ユーザー管理（ログイン、ロック、自動ログアウト、ウィジェットと画面のレベル、ログイン画面、装置上でのユーザー編集） |
| `test_system_access.cpp` | 隅の長押しでシステム設定を開く（タップはタップのまま、途中で離す、残り秒数、**指の下のボタンはクリックにならない**、ほかの場所や隅から出たタッチは数えない、プロジェクトでの隅と秒数、`"none"`、ユーザーがあるときのログイン、消灯中の画面を点灯させるタッチ） |
| `test_system_i18n.cpp` | システム設定画面の日本語: 固定の文言すべてに訳がある、言語がプロジェクトとその切り替えに従う |
| `test_security_input.cpp` | 入力としてのプロジェクトと PLC の値: ファイルを指すすべてのキー、すべての CSV、入れ子の深さ、画面の大きさ、大量の拒否を受けた `security.log`、UTF-8 でない文字列 |
| `test_security_actions.cpp` | ファイル名を受け取るすべてのアクションを、すべての名前で呼ぶ: どれもプロジェクトの外に書かない（medium: 遅いマシンで 2 秒を超える） |
| `test_access_hardening.cpp` | 誰が入れるか: PIN とカードを PBKDF2 で保存（古い形でもログインでき、保存し直す）、まちがえた PIN とロックを再起動の後も覚えている、ログイン画面のキーは人だけが押せる、フォルダーに付いてきた `project.local.json`、フルスクリーンの装置での `F11` / `Esc`、すぐに忘れてしまうログの設定、部品が多すぎる画面とプロジェクト、再起動をまたぐ `security.log` の上限、装置自身のファイルのアクセス権 |
| `test_project_archive.cpp`                           | プロジェクトファイル（構成ファイルの一覧、作成と展開、プロジェクト外へ出るパスの拒否、PC ごとのファイルの保護）     |
| `test_script.cpp`                                    | Lua スクリプト（タグの読み書き、各トリガー、サンドボックス、タイムアウト、**メモリを使いすぎたスクリプトだけが失敗する**、ホットリロード） |
| `test_alarm_procedure.cpp` | アラームの対処手順（項目から読む、テキストの解決、一覧とバナーの印で確認せずに開く、ページ、戻る / 次へ / 終わった、操作ログ、小さい画面で長い文がスクロールする） |
| `test_alarm_shelve.cpp` | 抑制、シェルビング（手で、時刻まで、再起動をまたいで、理由、重大なアラーム）、大量発生とファーストアウト、アラーム一覧での見え方 |
| `test_card_login.cpp` | カードでのログイン（スキャンとして扱わない、`card_max_level`、装置で登録したカードはソルト付きハッシュだけを残す、**だれのカードでもないコードは遅くする: 20 個を超えたら 2 秒に 1 個、順番どおり、だれも締め出さない**） |
| `test_access.cpp` | 装置を操作できる人（`users`、`system_access`）: 入れ替えで広がるものと減るだけのもの、ハッシュで書いた同じ PIN、装置が持つユーザー、PIN を出さない `--capabilities`。**`users` のすべてのキーと project.json のすべてのセクションが載っている表（比べる、fingerprint に入る、関係ない）を、1 つずつ例でたどる** |
| `test_comm_watch.cpp` | PLC が答えないとき（猶予のあと全画面に印、値を灰色に、`sys.comm.*`） |
| `test_values_display.cpp` | 表示する値と書き込む値が、機械の値か作業者が決めた値であること（そうでないときはそう示す）: **PLC が切れている間はどの種類のバインドも薄く表示**、**PLC が値を返さないタグ（薄く表示、数える、そのアラームは「監視できない」）**、**レシピの「確認」は書いたあとに読んだ値とだけ比べる**、**アドレスに収まらない値はどの型でも書かない**、数値入力は数値全体だけを書く、bool / int タグへの NaN、シェルビングと戻された時計、バナーに出すアラーム |
| `test_show_read_values.cpp` | PLC のタグは読んだ値だけを表示する（#483）: 書き込みは PLC に送り、タグは次の読み出しで変わる（`wo` と HMI のタグは書いた値）。人が動かしたウィジェットは、書き込みが断られたとき、応答がないとき、別の値を読んだときにタグの値に戻る。押さえているスライダーは読み出しで動かない。スクリプトは読んだ値を読む |
| `test_rmw.cpp` | PLC のタグの `inc` / `dec` / `toggle` は読んで計算して書く（#531）: 素早く 3 回押すと 3 増える、dec 3 回、inc / dec / inc、`set 100` のあと `inc` は 101 で、`inc` のあと `set 100` は 100（1 つのアクション列でも）、列の中のスクリプトは列の `set` を読む（`[set 5, スクリプト +10, inc]` は 16）、タグの範囲で止まる、読み込みが断られたら書かない、書き込みが断られた後の `inc` は新しく読む、読み込みに応答がないと待っている要求を捨てて送り直さない、シリアルの線の黙ったユニットはその操作だけやめる、直近の読み込みに返事がなかったユニットへは送らずに断り、遅れた返事を読み込みと取り違えない（Q7-1、`test_driver_modbus_serial.cpp`）、たくさん待っていてもまとめない、`wo` の行と MQTT の受信タグは断る、HMI のタグは持っている値から数える。PLC ドライバーごとに、偽の機器に対してそれぞれのテストファイルで |
| `test_held_buttons.cpp` | 押している間だけ ON の指令（ボタンが無効か非表示か削除、画面の切り替え、ポップアップを閉じる、画面の作り直し、ランタイムの停止で `on_release` を実行。**通信がない間に離した指令は覚えておかず、印で知らせ、戻っても送らない。拒否された離した指令は、タグをまた書くまで印を出す**。ドライバーは止まる前に待っている書き込みを送る）、タグと同じ値の書き込みも送る、最初の読み出しまでは書かない、届かなかった書き込みの印 |
| `test_held_feedback_alarm.cpp` | 押しボタンの `held_feedback`: 誰も押していないと時間のあとにアラーム `held.<tag>`（押している間、時間の前は出さない。1 つのタグに 2 つのボタン）、タグが OFF で解除、タグに値がない間は出しも解除もしない。オフ、`alarms` なし |
| `test_frame_pacer.cpp` | 描画の間隔（`display.draw_share`、`display.max_fps`: 軽い画面は最大の速さ、重い画面は間隔を広げる、上下限） |
| `test_health.cpp` | 装置の状態のタグ `sys.health.*`（メモリー、ディスク、稼働時間、CPU、温度） |
| `test_render_stats.cpp` | `--stats` の描画の数字（フレーム、描いた面積、いちばん大きい面積。何も変わらなければ何もない） |
| `test_screen_build.cpp` | 大きな画面にかかる時間が、部品の数の 2 乗ではなく数に比例する: ラベル 1000 個と 8000 個、スクロールする枠の中のバー、混ぜたもの。数値表示 500 個と 4000 個、メーター 250 個と 2000 個。全部のラベルが変わる 1 回の描画。最初のレイアウトのあとも、スクロールバーは画面の指定のまま |
| `test_lvgl_patches.cpp` | ダウンロードした LVGL に加える変更が、LVGL の動きを変えない: レイアウトを待つラベル（ディスプレイに 1 つの一覧）、印の付いた所だけを回るレイアウトの更新（深い階層、別の親へ移したあと、スクロールの戻し） |
| `test_review5_mediums.cpp` | 同じ種類のものが、どこでも同じに動くこと: 5 つの PLC ドライバーの `write_ranges`（なし、リスト、文字、数、空のリスト、間違った範囲）、ドライバーの設定の数（ドライバー、システム > ドライバー、`--check` で 1 つの表）、`--check` が知っているキー（すべての節、ドライバー、表、部品の中のオブジェクト）、タグを書ける所ならどこでも使えるランタイムのタグ、テンプレートが足す部品の数、最初に試される PIN。`tools/doc_examples.py`（ctest の `doc_examples`）は、README とスキルの JSON の例をすべて `--check` にかけます |
| `test_runtime_config.cpp` | `hml_runtime.json` と、引数なしでのプロジェクトの探し方（デプロイしたもの、`projects/` のただ 1 つ）、サービスで欠ける環境変数、間違ったファイル |
| `test_scanner.cpp` | コードやカードの読み取り機（読み取り機の速いキーと人の入力の区別、Linux のキーコード、PC/SC のカード読み取り機の番号、ログインするカード） |
| `test_sdl_touch.cpp` | SDL 版のタッチ（拡大、ウィンドウの ID のない指、黒い帯のあるフルスクリーン） |
| `test_system_logs.cpp` | システム設定の Operation log と System log のページ |
| `run_small.cmake` | 小のテストを実行し、2 秒を超えたテストを名前を挙げて失敗にする |
| `check_nonascii.cmake` | 日本語と空白を含む名前のフォルダーにコピーしたデモで `hml_runtime --check` |
| `tools/designer/test/model.test.js`                  | デザイナーの util / schema / model（`node --test`、依存パッケージなし）                                                     |
| `tools/spec_drift.test.js` | プロジェクトのキーと、キーの表との突き合わせ（`node --test`。`tools/spec_drift.js`、下を参照） |
| `tools/designer/test/ui_tests.js` | デザイナーの UI テスト（Windows、CTest には入りません）: 実際のデザイナーのページでマウス、キーボード、ボタンを操作 - `python -I tools/designer/test/ui_test.py`（`tools/designer/test/README.md` を参照） |
| `smoke_runtime.cmake`                                | 実行ファイル `hml_runtime` をデモプロジェクトでヘッドレス起動（SDL dummy ドライバー）し、スクリーンショットと終了コードを確認 |

```
test.cmd                         # ビルドして hml_tests を実行
test.cmd -tc="*modbus*"          # doctest の引数をそのまま渡せる（テストケース名でフィルタ）
ctest --test-dir build --output-on-failure   # hml_tests + designer_js (node) + hml_runtime_smoke
```

Linux では `./build.sh` のあとに `build-<backend>/bin/hml_tests` を実行してください。
テストを組み込みたくない場合は `-DHML_TESTS=OFF` を付けます。

GitHub Actions（`.github/workflows/ci.yml`）が push / PR ごとに Windows (MSVC, sdl) と Linux (gcc, fbdev) で
テストを実行し、続けてランタイムとデザイナーのフルビルドも行います。デザイナーの UI テストは Windows の別のジョブで実行します。

プロジェクトのキーは、デザイナーの `schema.js` に 1 か所だけ、それぞれが受け付けるもの（既定値、範囲と整数か、単位、値の一覧、ランタイムが
同じに受け付ける別名）と一緒に書きます（`node tools/skill/gen_reference.js` がそこから `src/check_schema.inc` とスキルの一覧を作り、`--check`、
デザイナーのヒント、数の欄、問題一覧がそれを読みます）。`node tools/spec_drift.js`（CTest `spec_drift`、CI でも実行）は、ランタイムがある場所で
読むキーがすべてその表にあり、表のキーがすべてそこで読まれていること、表の既定値がランタイムのものと同じこと、この README が書く既定値が表の
ものと同じことを確かめます。今わかっている違いは
`tools/spec_drift_allow.txt` に理由と一緒に 1 行ずつ書いてあり、新しい違いは失敗して、何をすればよいかを示します。

### 前のリリースとの比較

単体テストは書いた人が思いついたことを確かめます。動いているプロジェクトが PLC に対して何をするかは、前のリリースと
比べてもう一度確かめます。CI のジョブ「Compare with the previous release」は `tests/compare/` のシナリオのプロジェクトを、
`tools/compare/BASELINE` に書いたリリースのランタイム（その `linux-x64` のアセット）と新しいビルドの両方で動かします。
相手はどちらも、受けた要求をすべて書き残す偽の機器
（`tools/compare/fake_modbus.py`、`fake_slmp.py`、`fake_fins.py`、`fake_s7.py`、`fake_enip.py`。Python だけで動きます。`"broker": true` なら偽の MQTT ブローカー `fake_mqtt.py` も動かし、受けたメッセージも比べます。`"broker_send"` があれば、相手の機器のようにランタイムへ指令も送り、`"broker_down": <秒>` があればその時にいなくなります。`"away"` に書いたドライバーは、ツールが待ち受けずに押さえているポートに向けます: ほかに何が動いていても、いない機器になります）です。
シナリオ（`project.json` の隣の `scenario.json`）には、機器の値と時刻ごとの予定（アドレスを拒む、書き込みを受けない、
いなくなって戻る、別の局が値を変える）、クリック（`--click`）、動かす時間、見るタグを書きます。予定はランタイムのクリックの時計で進み、
その一歩一歩は読み出しの 1 巡と 1 巡の間に入ります（`tools/compare/plan_clock.py`）: 2 秒の予定と 2 秒のクリックは、どの回でも同じ時です。比べるのは要求
（書き込みはその順に、その間の読み出しは集合として）、見るタグの値（1 秒に 1 回、同じ値が続けば 1 回）、書かれた CSV ファイルです。

違いがあるとジョブは失敗します。ただし `tools/compare/expected/<シナリオ>.txt` に 1 行ずつ書いた違いは別です:
`<+|-> <記録の行> | <理由>`（`-` はリリースだけ、`+` は新しいビルドだけ、`*` は任意の文字）。
理由にはそれを書いた変更履歴の項目を挙げます（`changelog.d/<ファイル>.md` か `CHANGELOG.md`）。意図しない違いは退行です。
直すのはコードで、一覧ではありません。レポート（差分、各行に印つき）はジョブのログとそのサマリー、アーティファクト
`compare-with-release`（各実行の記録とランタイムのログつき）にあります。リリースのあとは `BASELINE` にそのタグを書き、
一覧を空にします。PC では `python tools/compare/compare.py --new <hml_runtime> --old <リリースの
hml_runtime> [--only mb_writes] [--self-check]`（`--self-check` は各ランタイムを 2 回動かします。新しいシナリオは同じ結果になる必要があります）。

### PLC シミュレーターとの接続確認（Karakuri）

単体テストの通信相手は、このリポジトリで書いた模擬です。同じ思い違いが両方に入ると気づけないので、別の実装である
PLC シミュレーター [Karakuri](https://github.com/bamchoh/karakuri) を相手にした確認も用意しています（CTest には入りません。
Karakuri を起動しておく必要があります）。

```
python -I tools/karakuri_check.py --api http://localhost:8765/api          # すべて
python -I tools/karakuri_check.py --api http://localhost:8765/api slmp     # slmp / fins / modbus / opcua / opcua-secure / device / opcua-server / transfer
```

プロトコルごとに、Karakuri のサーバーを起動し、REST API でメモリに値を入れ、ランタイムを数秒動かしてタグの値を
出力させ、続けてタグに書かせた値を Karakuri のメモリから読み戻して比べます。
`--api` がなければ 8765、8764 の順に試します。失敗した検査やエラーで止まった検査があっても残りは続け、最後に検査ごとの結果を出します。

| 確認          | 内容                                                                                              |
| ------------- | ------------------------------------------------------------------------------------------------- |
| `fins`        | FINS/TCP。DM、CIO、WR、HR、EM、タイマ、カウンタ、int16 / uint16 / int32 / float / bcd16 / string、ビットの読み書き |
| `slmp`        | 3E / 4E フレーム。D、W（16 進）、M、X、Y、int16 / uint16 / int32 / float / string、ワードのビット |
| `modbus`      | Modbus TCP。保持レジスタと入力レジスタ、コイル、ディスクリート入力、uint16 / int16 / uint32 / int32 / float         |
| `opcua`       | OPC UA クライアント（暗号なし）。INT / DINT / UINT / REAL / LREAL / BOOL / STRING の購読と書き込み |
| `opcua-secure`| 同じ内容を Basic256Sha256 の Sign & Encrypt で（Karakuri の OPC UA サーバーにエンドポイントを足します） |
| `device`      | デバイスモニター（タグのないアドレスの読み書き）を SLMP / FINS / Modbus TCP で |
| `opcua-server`| 逆向き: ランタイムの OPC UA サーバー（暗号なし）に Karakuri の OPC UA クライアントをつなぎ、ノードの一覧と型、読み出し、書き込み、読み取り専用と型違いと存在しないノードの拒否を確かめる |
| `transfer`    | 機器間のデータ転送: SLMP → FINS / Modbus、FINS → SLMP。起動時の値、変化、100 件同時、条件、周期での書き直し、**FINS / SLMP のサーバーを止めて再開**（止まっている間は書かない、再開後は最新の値だけが届く、古い値を書き戻さない） |

### 実際のブローカーとの MQTT の確認（Mosquitto）

```bash
python -I tools/mosquitto_check.py                    # [--mosquitto <フォルダー>] [--port 1883] [--runtime <hml_runtime>]
```

[Eclipse Mosquitto](https://mosquitto.org/) を相手に確かめます（CTest には入りません）。すでに動いているブローカー（Windows ではインストーラーが
localhost:1883 のサービスを作ります）で暗号化なし、スクリプトが起動するブローカー（ポート 18883、使い捨ての CA。`openssl` が要ります）で TLS を確かめます。
オンライン / オフラインの状態（Last Will）、1 トピック 1 値、複数のタグの JSON メッセージ（`fields`、`const`、`ts`、変化で送り直し）、
受信した指令（1 つの値、JSON メッセージのフィールド、`min` / `max` の外は書かない）を見ます。

### Snap7 サーバーとの S7 ドライバーの確認

```bash
pip install python-snap7
python tools/snap7_check.py                           # [--port 1102] [--runtime <hml_runtime>]
```

`test_driver_s7.cpp` の模擬 PLC は、ドライバーと同じ S7comm の説明をもとに書いたものです。このスクリプト（CTest には入りません）は別の実装、
Python パッケージ `python-snap7` に入っている [Snap7](https://snap7.sourceforge.net/) のサーバーを相手にします。サーバーをローカルのポートで起動し
（DB 2 つと M / I / Q の領域）、小さなプロジェクトでランタイムを動かして、タグに入った値とサーバーのメモリに届いた値を比べます
（ビット、8 / 16 / 32 ビットの整数、float、STRING、1 つの DB の 500 ワード、存在しない DB）。`python-snap7` が入っていないときは、
そのことを表示して終了コード 2 で終わります。Snap7 のサーバーも Siemens の PLC そのものではありません（ドライバーの節の注意を参照）。

### cpppo を相手にした EtherNet/IP ドライバーの確認

```bash
pip install cpppo
python tools/enip_check.py                            # [--runtime <hml_runtime>]
```

`test_driver_enip.cpp` の模擬 PLC は、ドライバーと同じ EtherNet/IP と CIP の説明をもとに書いたものです。このスクリプト（CTest には入りません）は別の実装、
[cpppo](https://github.com/pjkundert/cpppo) の Logix シミュレーターを相手にします。`python -m cpppo.server.enip` を空いているローカルのポートで起動し
（cpppo にあるすべての型のタグ）、cpppo 自身のクライアントで値を入れ、小さなプロジェクトでランタイムを動かして、ランタイムが書いた値を cpppo のクライアントで
読み戻します: 54 項目（全型の読み書き - BOOL、SINT〜LINT、USINT〜ULINT、REAL、LREAL。読み出しは SHORT_STRING と CIP の STRING も -、まとめて読む配列の要素、
`Line.Speed`、`Program:Main.Count`、DINT のビット、60 タグを 2 つの Multiple Service Packet で、ないタグ、型の違う書き込みが断られること、ルート `1,0`、
ないスロット、ルートなし）。終わるとサーバーを止め、cpppo が入っていないときは終了コード 2 で終わります。
cpppo では確かめられないもの: Logix の STRING（cpppo にはありません）、Read Modify Write（このサービスを知りません）、2 次元と 3 次元の配列、本物の構造体、
ControlLogix が答えるとおりのルートの失敗（cpppo は仕様にないカプセル化のステータス 0x0008 を返して接続を切ります。テストの模擬 PLC は仕様どおりに答えます）。
シミュレーターもコントローラーそのものではありません（ドライバーの節の注意を参照）。

## ビルド（Raspberry Pi / Linux）

表示バックエンドは CMake の `-DHML_BACKEND=` で選びます（`build.sh` が引数で切り替えます）。

| バックエンド | 用途                                                                                       | 追加パッケージ |
| ------------ | ------------------------------------------------------------------------------------------ | -------------- |
| `fbdev`      | `/dev/fb0` + evdev。X11/Wayland 不要、コンソールから起動する Raspberry Pi 向け（**既定**） | なし           |
| `drm`        | `/dev/dri/card0` (KMS) + evdev。vc4-kms-v3d 環境でティアリングを避けたい場合               | `libdrm-dev`   |
| `sdl`        | デスクトップ Linux のウィンドウ表示（Windows と同じ）                                      | `libsdl2-dev`  |

### Wayland（または X11）のデスクトップ

`sdl` 版は、Wayland のデスクトップでウィンドウとして動きます。SDL2 が Wayland か X11 かを自分で選びます。Wayland を指定するには:

```
./build.sh sdl                                   # libsdl2-dev が入っている場合
SDL_VIDEODRIVER=wayland ./build-sdl/bin/hml_runtime projects/demo/project.json
```

`libsdl2` を入れられない機械では、SDL2 をランタイムに組み込んでビルドします（Windows 版と同じ作り）。ビルドする機械には
Wayland と X11 のヘッダーが要ります。動かす機械には、デスクトップのほかに何も要りません（Wayland と X11 のライブラリーは
起動時に読み込みます）:

```
sudo apt install build-essential cmake ninja-build pkg-config libwayland-dev libxkbcommon-dev wayland-protocols \
  libegl1-mesa-dev libdecor-0-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev libxss-dev
./build.sh --sdl-builtin                         # → build-sdl-builtin/bin/hml_runtime（libSDL2 は不要）
```

Wayland のヘッダーがないと、ビルドは足りないものを示して止まります（SDL は何も言わずに Wayland を外し、装置で
`wayland not available` になるため）。入れたあとは `--clean` を付けてビルドし直してください（CMake は前に見つけた結果を覚えています）。
X11 だけでよいなら `./build.sh --sdl-builtin --no-wayland`（CMake に直接なら `-DHML_SDL_WAYLAND=OFF -DSDL_WAYLAND=OFF`。`build.sh` は `--` のあとを
そのまま CMake に渡します）。装置には `libX11` と `libXext`、タッチには `libXi` が要ります（ないとタッチパネルはマウスとしてだけ動きます）。
`DISPLAY=:0` を付けて起動します（Wayland のデスクトップでは XWayland を通して動きます）。

**クロスコンパイル**（`--cross aarch64`）: 手でリンクするものはありません（SDL は装置で起動したときに Wayland のライブラリーを読み込みます）。
ビルドに要るのは、pkg-config が **装置の CPU 向けの** `wayland-client`、`wayland-egl`、`wayland-cursor`、`egl`、`xkbcommon` を見つけられることと、
ビルドする機械で動く `wayland-scanner`（`libwayland-bin`）です:

```
# Debian / Ubuntu の multiarch
sudo apt install libwayland-bin libwayland-dev:arm64 libxkbcommon-dev:arm64 libegl1-mesa-dev:arm64
export PKG_CONFIG_LIBDIR=/usr/lib/aarch64-linux-gnu/pkgconfig:/usr/share/pkgconfig
# または、装置のファイルをコピーした sysroot
export PKG_CONFIG_SYSROOT_DIR=/path/to/sysroot
export PKG_CONFIG_LIBDIR=/path/to/sysroot/usr/lib/aarch64-linux-gnu/pkgconfig:/path/to/sysroot/usr/share/pkgconfig

./build.sh --sdl-builtin --cross aarch64 --clean
```

パスは Debian の場合です。Yocto や Buildroot の sysroot では `.pc` ファイルは `usr/lib/pkgconfig`
にあります（`find "$PKG_CONFIG_SYSROOT_DIR" -name wayland-client.pc` で探せます）。ビルドが止まったときは、pkg-config
が見つけられなかったものと、探した場所が表示されます。メーカー製の EGL には `egl.pc` が付いていないことがよくあり、
その場合は自分で書きます。`sudo` を付けてビルドしないでください（環境変数が引き継がれません）。

**`sdl` 版でタッチを使う。** 起動時のログに、SDL が使う映像の方式と、見つけたタッチの機器が出ます（`SDL video driver wayland, 1 touch device(s)`
と、機器ごとに 1 行）。タッチが効かないときは、`HML_INPUT_LOG=1` を付けて起動すると、タッチ（`input: finger down x 0.512 y 0.300 ... window 1`）と
クリック（`input: mouse button 1 down at 410,144 ... (made of a touch)`）が 1 つずつログに出ます。タッチの機器が 0 で行も出ないなら、SDL が
タッチパネルを見つけていません（X11 なら `xinput list` で確かめます。デスクトップがマウスとして扱っていることもあります）。行は出るのに
位置が違うなら、デスクトップのタッチの補正の問題です。`window 0` は、OS がどのウィンドウへのタッチかを付けずに送ってきたものです。ランタイムは
自分のウィンドウへのタッチとして扱います（古いランタイムは捨てていたので、タッチが効きませんでした）。

**ウィンドウが出ない**（`cannot create SDL window`、SDL が `wayland not available`）: ログに続けて、分かる範囲の理由が出ます。このランタイムに
組み込まれた映像の方式（`wayland` がなければ、ビルドした機械に Wayland のヘッダーがなかった）、接続口 `$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY` が
あって使えるか（なければ、見つかった接続口の場所）、SDL が Wayland で読み込むライブラリー（`libwayland-client`、`libwayland-egl`、
`libwayland-cursor`、`libxkbcommon`）のうち、機械にないもの。

動かす機械と同じ CPU で、glibc が同じか古い機械でビルドしてください。CI でもこの方法でビルドし、画面のない Weston の上で
起動しています（ジョブ「Linux (SDL built in, Wayland)」）。

### Raspberry Pi 上でビルドする（ネイティブ）

Raspberry Pi OS (Bookworm, 32/64 bit どちらでも) で:

```
sudo apt install build-essential cmake ninja-build git
./build.sh fbdev                # → build-fbdev/bin/hml_runtime
sudo apt install libdrm-dev && ./build.sh drm    # DRM 版を使う場合
```

Pi 4 で初回ビルドは数分です（LVGL / nlohmann-json / open62541 のダウンロードにネットワークが必要）。
コンパイラは g++ 10 以降（C++17）、OPC UA を組み込む場合は python3 も必要です（Raspberry Pi OS には標準で入っています）。

### PC (Linux / WSL) でクロスコンパイルする

```
sudo apt install gcc-aarch64-linux-gnu        # 64bit OS 用
sudo apt install gcc-arm-linux-gnueabihf      # 32bit OS 用
./build.sh fbdev --cross aarch64              # → build-fbdev-aarch64/bin/hml_runtime
./build.sh fbdev --cross armhf                # → build-fbdev-armhf/bin/hml_runtime
```

`fbdev` バックエンドは libc 以外に依存しないため、sysroot 無しでクロスコンパイルできます。
できたバイナリと `projects/` ディレクトリを Pi にコピーすれば動作します。
（`drm` / `sdl` をクロスビルドするには対象ライブラリ入りの sysroot が必要です。）

**WSL で、チェックアウトが Windows のドライブ（`/mnt/d/...`）にある場合**、そのままビルドすると遅くなります。ソースを 1 つずつ
Windows のファイルシステム越しに読むためです（ファイル 1 つの変更で 18 分かかっていました）。`tools/rpi/wsl_build.sh` は、ソースを
WSL 側に写し（変わった所だけ）、そこでランタイムをビルドして、`build.sh` と同じ場所（`build-fbdev-aarch64/bin/hml_runtime`）に置きます。
初回は 10 分ほど、ファイル 1 つの変更なら 30 秒ほどです:

```
wsl -d Ubuntu -- bash -lc "/mnt/d/dev/tsukuraku/tools/rpi/wsl_build.sh aarch64"
```

### Raspberry Pi で実行する

```
sudo ./build-fbdev/bin/hml_runtime projects/demo/project.json
```

- デスクトップ (X11/Wayland) が動いていると framebuffer を奪い合うので、`raspi-config` で
  「Console」起動にするか、`sudo systemctl stop lightdm` 等でデスクトップを止めてから起動してください。
- root 以外で動かすには `sudo usermod -aG video,input $USER` を実行して再ログインします。
- カーネルメッセージやログインプロンプトが HMI の上に描かれるのを防ぐため、ランタイムは起動時にコンソール
  （`display.console`、既定 `/dev/tty1`）をグラフィックスモード（`KD_GRAPHICS`）に切り替え、終了時に戻します。
  `/dev/tty1` は root 専用なので、`tools/rpi/hml.service` のように `TTYPath=/dev/tty1` + `StandardInput=tty` で
  systemd から tty を受け取るか、root で実行してください（開けない場合は警告を出して続行します）。
  `"console": "none"` で無効化、環境変数 `HML_CONSOLE` で上書きできます。ユニットは `getty@tty1` と排他にして
  あるので tty1 のログインプロンプトは出なくなります（SSH を使ってください）。
- 起動時と終了時のコンソールログ（カーネルや systemd の `[ OK ] ...`）を画面に出さないようにするには
  `sudo tools/rpi/quiet_boot.sh` を実行して再起動します。`cmdline.txt` の `console=tty1` を `console=tty3`
  （画面に出ない VT）に変えて `quiet loglevel=3` を足し、`getty@tty1` を無効にします（ログインは SSH で）。
  シリアルコンソールはそのままです。`--revert` で元に戻ります。`apply_lcd.sh` も最後にこれを実行します。
- 起動スプラッシュ: `hml_runtime --splash project.json` は `display.splash`（PNG、プロジェクトからの相対パス。
  中央に表示し、画面より大きければ縮小）を背景色 `display.splash_bg`（既定は黒）の上に 1 枚描いて終了します。
  画像がなければプロジェクトのタイトルを表示します。tty1 をグラフィックスモードのまま残すので、HMI が描画を
  始めるまで画面に残ります。`tools/rpi/hml-splash.service` が起動のごく初期（ルートファイルシステムが
  あれば動く）にこれを実行します。デザイナーでは Project タブの「Boot splash」で設定できます。
  `sudo ./tools/rpi/install_service.sh --splash` で、下の `hml.service` と一緒に入ります。
  `hml.service` は `TTYReset` / `TTYVTDisallocate` を使いません（テキストモードに戻してスプラッシュが消えるため）。
- コンソールのカーソル点滅が画面に残る場合は `echo 0 | sudo tee /sys/class/graphics/fbcon/cursor_blink`。
- 画面サイズは framebuffer の解像度が使われます。`project.json` の `display.width/height` は
  画面を描く大きさで、`rotation` で**回した後**の大きさです。800x480 のパネルを 90 度回すなら `"width": 480, "height": 800` にします（デザイナー、`--render`、PC の窓も同じ大きさで描きます。PC の窓は、取り付けたパネルと同じ向きです）。回したパネルの大きさと合わないときは、起動時に警告が出ます。
- fbdev/drm ドライバーはカーネルが返す物理サイズから DPI を計算しますが、HDMI ではでたらめな値
  （Pi 4 で 1280 px = 70 mm → 464 dpi）が返ることがあり、テーマの余白や角丸が数倍に膨らみます。
  ランタイムは `display.dpi`（既定 130）で必ず上書きするので、通常は何もしなくて大丈夫です。
- 入力は `/dev/input/event*` を自動検出します（タッチ / マウス / キーボード）。特定のデバイスだけ
  使う場合は `display.input` か環境変数 `HML_INPUT` で指定します。
- 終了は `Ctrl-C` (SIGINT/SIGTERM)、画面 JSON のホットリロードは `kill -HUP <pid>` または `kill -USR1 <pid>`。

### 機械の忙しさを見る

`top` のない機械では、`tools/rpi/hmlcpu.sh`（`sh` だけで動き、`/proc` を読みます）で、数秒間の CPU を見られます。
機械全体（ユーザー、システム、割り込み）、`hml_runtime` とそのスレッドごと、いちばん忙しいカーネルのスレッドです:

```
sh hmlcpu.sh 5
```

`hml_runtime project.json --stats 5`（メインループの忙しさと、そのうち描画とタグの処理の割合）と合わせると、時間の使い道が
わかります。メインループが忙しい → 描画かタグ。ランタイムは忙しいがメインループは暇 → 別のスレッド（ドライバー、スクリプト）。
カーネルが忙しい → 画面へ絵を送る処理（SPI の LCD）。描画は 32 bit なので、16 bit の画面
（`cat /sys/class/graphics/fb0/bits_per_pixel`）では描き直しのたびに変換が入ります。

ランタイムは同じ数字を、どの装置でもタグとして 5 秒ごとに持っています。画面に出したり、MQTT のドライバーや OPC UA のサーバーで、ほかのタグと
同じように外へ送ったりできます（Grafana、クラウドの IoT サービス、工場のブローカーなどへ）:

| タグ | 中身 |
| --- | --- |
| `sys.health.uptime` | ランタイムが起動してからの秒数 |
| `sys.health.cpu` | ランタイムが使った CPU（1 コアで 100%、すべてのスレッド） |
| `sys.health.memory` | ランタイムが使っているメモリー（MB） |
| `sys.health.disk_free` | プロジェクトのあるディスクの空き（MB、ログはここに増えます） |
| `sys.health.temperature` | CPU の温度（℃。Linux で、カーネルが教えてくれるときだけ。なければタグもありません） |
| `sys.health.loop_busy` | メインループが忙しかった時間の割合（%、タグの処理と描画） |
| `sys.health.fps` | 1 秒に描いたフレームの数（画面が何も変わらない間は 0。`max_fps` を超えない） |

### 3.5 インチ HDMI LCD (480x320) + ADS7846 タッチの例

`tools/rpi/` に Raspberry Pi OS 用の設定一式があります。`projects/lcd35` は同じデモを 480x320 向けに
組み直したものです（タッチは 180 度回転なので `calibration` が [max, max, min, min] の順になっています）。

```
scp -r tools/rpi pi:~/hml/lcd          # config-lcd.txt / apply_lcd.sh / quiet_boot.sh / hml.service
sudo ~/hml/lcd/apply_lcd.sh            # config.txt と cmdline.txt を書き換え、起動ログも非表示（--revert で元に戻る）
sudo reboot
sudo ~/hml/tools/rpi/install_service.sh --splash --sudoers   # 電源を入れたら起動する（下を参照）
```

- 既定は vc4 オーバーレイなし（firmware が `hdmi_cvt` で 480x320 を出し、`/dev/fb0` は simple-framebuffer）。
  `vc4-fkms-v3d` はカーネル 6.18 では `Cannot find any crtc or sizes` で失敗し fb0 が消えるため使いません。
- タッチの向きを調べるには `python3 tools/rpi/touch_raw.py /dev/input/event0 60` で生の座標を見ます。
- 画面に触らずにタッチ操作を試すには `tools/rpi/tap.py` を使います。入力デバイスにタッチのイベントを書き込むので、
  ランタイムには本物のタッチとして届きます（実行するユーザーが `input` グループに入っている必要があります）。
  座標は画面上の位置で、表示サイズとタッチ補正は `--project` で指定した project.json から読みます。
  `python3 tools/rpi/tap.py --project projects/lcd35/project.json 444,292,900 95,70`
  （`X,Y,待ち時間ms` を並べる）。結果は `cat /dev/fb0 > shot.raw` で画面を取得して確認できます。

Linux 用の `display` 設定:

```json
"display": {
  "width": 800, "height": 480,
  "rotation": 0,                       // 0 / 90 / 180 / 270（width / height は回した後の大きさ）
  "dpi": 130,                          // テーマの余白・角丸の基準（省略時 130 = Windows/SDL と同じ）
  "max_fps": 60,                       // 1 秒に描く回数の上限（省略時 60）
  "draw_share": 50,                    // 描画に使ってよい時間の割合 %（省略時 50。100 = 制限なし）。下の「描画が重いとき」
  "fbdev": "/dev/fb0",                 // fbdev バックエンドのデバイス（省略可）
  "drm":   "/dev/dri/card0",           // drm バックエンドのデバイス（省略可）
  "input": "",                         // 空 = 自動検出、例 "/dev/input/event0"
  "touch": { "swap_axes": false, "calibration": [0, 0, 4095, 4095],    // 抵抗膜式などの補正（省略可）
             "jitter": 12, "smooth": 3, "settle": 1, "release": 1, "lift_ms": 60, "scroll_limit": 8 } // 抵抗膜式のブレ対策（省略可。下記）
}
```

### タッチのブレ対策（抵抗膜式のパネル）

抵抗膜式のパネル（ADS7846 など）は、指を置いたままでも読み取り値が数ピクセル動き、押し始めの 1 回目は大きく外れることが
あります。そのままだと、ローラーが震える、押しただけのボタンがドラッグ扱いになる、スライダーが揺れる、といった動きになります。
`display.touch` に次のキーを書くと、ランタイムが読み取り値を安定させます（どれも書かなければ何もしません。静電容量式には不要です）。

| キー           | 内容                                                                                                   | 抵抗膜式の目安 |
| -------------- | ------------------------------------------------------------------------------------------------------ | -------------- |
| `settle`       | 押し始めの N 回分の読み取りを捨てる（0 〜 5）。指が着く瞬間の外れ値を除く                              | 1              |
| `release`      | 離す直前の N 回分の読み取りを捨てる（0 〜 3）。指が離れる瞬間の外れ値を除く。そのぶん、すべての読み取りを N 回分（ADS7846 で 1 回約 16 ms）遅らせて伝える | 1 |
| `lift_ms`      | これより短い「離れた」は、離れたと見なさない（0 〜 300、0 = 無効）。抵抗膜式は、指を滑らせている途中で一瞬だけ接触が切れることがあり、そこでドラッグが 2 つのタッチに分かれて、前半が「その場所のボタンを押した」扱いになる。これを 1 つのタッチとしてつなぐ。本当に離したときの通知は、この時間だけ遅れる | 60 |
| `smooth`       | 直近 N 回の平均を使う（1 〜 8。1 = そのまま）                                                          | 3              |
| `jitter`       | 伝える点は、指がそこから N ピクセルより離れたときだけ動く（0 = 無効）。押している間は 1 点のまま、ドラッグは最大 N ピクセル遅れて追従 | 12 |
| `scroll_limit` | 一覧がスクロールを始めるまでに指が動く距離（LVGL の既定は 10）。`jitter` がブレを除くので小さくてよい（指が実際に動く距離は `jitter` + この値） | 8 |
| `log`          | タッチ 1 回ごとに、読み取りの回数、ブレた幅、伝えた点が動いた幅をシステムログに 1 行残す               | 調整のときだけ |

調整の手順: `"log": true` を足して配備し、ボタンを 1〜2 秒押し続ける操作を何度か行い、ログ（`hml.log`）の
`touch: 37 samples in 720 ms, the readings wandered 23 x 31 px (9 x 14 without the first and last two), reported 0 x 0 px`
を見ます。「wandered」が読み取り全体のブレの幅、かっこの中が押し始めと離す直前の 2 回ずつを除いた幅（指を置いている間のブレ）です。
全体が大きくかっこの中が小さいなら `settle` / `release` が効きます。`jitter` は、かっこの中の幅より少し大きい値にします
（大きすぎるとドラッグの追従が鈍くなります）。`1 samples in 0 ms` は、パネルが 1 回だけ誤って反応したもので、`settle` が 1 以上なら
タッチとして扱われません。`2 short lift(s) bridged (longest 31 ms)` は、ドラッグの途中で接触が一瞬切れたのを `lift_ms` がつないだ回数、
`48 ms after the touch before` は、前のタッチの直後に始まったタッチ（つながれなかった切れ目）です。`log` が有効な間は、続けて
`touch: -> a scroll` / `-> no scroll` / `-> a click` も出ます（そのタッチを画面がどう扱ったか）。

3.5 インチ LCD（ADS7846）での実測（指での操作）:

| 設定 | 結果 |
| ---- | ---- |
| フィルターなし | 指を置いたままでも読み取りが中央値 10 px（最大 19 px）動く。ローラーを押すと震える。1 回だけの誤反応が 36 回中 4 回 |
| `settle` 1、`release` 1、`smooth` 3、`jitter` 12、`scroll_limit` 16 | 置いたままのタッチ 26 回はすべて動きなし（震えは止まる）。押したまま動かすと、スクロールにならずボタンを押したことになる場合がある |
| 上に加えて `lift_ms` 60、`scroll_limit` 8 | ドラッグ 53 回がすべてスクロールになり、クリックになったものは 0 回。動かさないタッチ 9 回はすべてクリック。途中で接触が切れてつないだのは 1 回（16 ms） |

最後の行が目安の値です。`lift_ms` と `scroll_limit` は同時に変えたので、どちらがどれだけ効いたかは分けて確かめていません
（接触が切れたのは 53 回中 1 回だけだったので、`scroll_limit` を縮めた効果のほうが大きい見込みです）。パネルごとに違うので、`log` で確かめてください。
デザイナーでは、プロジェクトタブの「タッチパネル」で設定できます。3.5 インチ LCD のプリセットには目安の値が入っています。

環境変数 `HML_FBDEV` / `HML_DRM` / `HML_INPUT` を設定すると `project.json` より優先されます。

**電源を入れたら起動する。** ランタイムのフォルダー（展開したパッケージ。たとえば `~/hml` に置く）で:

```
sudo ./tools/rpi/install_service.sh [project.json] [--splash] [--sudoers]
```

sudo で実行したユーザー、このフォルダー、プロジェクト（既定は `examples/lcd35`）で `hml.service` を入れ、有効にして起動します。
`--splash` は起動時のスプラッシュも入れ、`--sudoers` はランタイムが Pi の再起動と システム設定の「ネットワーク」 の適用をパスワードなしで
行えるようにします（`systemctl reboot`、接続の IPv4 設定だけを変える `/usr/local/sbin/hml-net`、NTP の切り替えと時計の設定だけをする `/usr/local/sbin/hml-time`。後者はシステム設定の「日付と時刻」で使います）。`tools/rpi` のファイルはひな形（`@USER@`、`@HML@`、`@PROJECT@`）です。プロジェクトを変えるときは、もう一度
実行します。`sudo systemctl reload hml` で画面 JSON を読み直し、ログはランタイムのフォルダーの `hml.log` です（最大 10 MB。その大きさになると中身を `hml.log.1` に移し（前のものは置き換え）、最初から書きます）。

## 実行

```
build\bin\hml_runtime.exe projects\demo\project.json
```

| キー / オプション           | 動作                                                                                                              |
| --------------------------- | ----------------------------------------------------------------------------------------------------------------- |
| `F5`                        | 画面 JSON をホットリロード（タグとドライバーは維持、表示中の画面を保つ）。Linux fbdev/drm では `SIGHUP` / `SIGUSR1` |
| `Esc`                       | 終了（ウィンドウのときだけ。フルスクリーン（キオスク）では終わらず、入力欄の編集中は編集の取り消し）。操作ログに残る。フルスクリーンで起動した装置で `users` があるときは、システム設定を開けるユーザーだけ。Linux fbdev/drm では `Ctrl-C` (`SIGINT` / `SIGTERM`) |
| `F11`                       | フルスクリーン / ウィンドウの切り替え（PC。システム設定の「画面」の選択として残る）。フルスクリーンで起動した装置で `users` があるときは、ウィンドウに戻せるのはシステム設定を開けるユーザーだけ |
| `--fullscreen` / `--window` | フルスクリーン / ウィンドウで起動（PC）。システム設定の「画面」で選んだものより優先                              |
| `SIGUSR2`（Linux fbdev/drm）| ランタイムを再起動（終了処理をしてから同じコマンドラインで起動し直す）。デザイナーの Deploy が使う                |
| `--screen <name>`           | 起動時に表示する画面を指定                                                                                        |
| `--screenshot <file>`       | 起動後にスクリーンショットを保存。名前が `.png` で終われば PNG、それ以外は BMP                                    |
| `--check`                   | プロジェクトの間違いを一覧にして終了（下記「プロジェクトの検査」）。`--render` `--lang` `--set` と組み合わせられる |
| `--test <scenario.json>` | シナリオ（`set`、`press`、`wait`、タグ、画面、ポップアップ、アラームの `expect` の手順）を、窓を出さずにプロジェクトに流して終わる。ステップごとに 1 行（`ok`、または `FAIL` とタグの実際の値）を出し、落ちたステップがあれば終了コードは 1。PLC のタグはメモリになり、HMI の書き込みはドライバーが送る場合だけ入る（`ro` の行、`write_ranges` の外、アドレスに入らない値は実機と同じく拒まれる）。`simulation` は動かない（#491） |
| `--exit-after <ms>`         | 指定時間後に自動終了（CI / 自動テスト用）                                                                         |
| `--stats <seconds>`          | メインループの負荷を指定秒ごとにログに出す（1 秒あたりの周回数、占有率、最長の 1 周の時間）。負荷の確認用 →「負荷の確認」 |
| `--list-serial-ports`        | その機械のシリアルポートを一覧表示して終了（project.json は不要）→「ドライバー: modbus_rtu / modbus_ascii」 |
| `--reload-after <ms>`       | 指定時間後にホットリロードを実行（テスト用）                                                                      |
| `--export-system-log <file.csv>` | システムログを CSV に書き出して終了（`--log-level warn` などで絞り込み）→「システムログ」                    |
| `--export-data-log <file.csv>` | 変数ロギングのグループを CSV に書き出して終了（`--group <name>`）。`--export-alarm-log` / `--export-operation-log` も同様 →「ロギング」 |
| `--click <x>,<y>,<ms>`      | 起動から `ms` 後に座標 (x,y) をクリック（複数指定可、UI 自動テスト用）                                            |
| `--shot-at <ms>,<file>`     | 指定時刻にスクリーンショットを保存（複数指定可。`.png` なら PNG）                                                 |

### 本番: 引数なしの `hml_runtime`

装置では、ランタイムを引数なしで起動します（デバッグでは、今までどおりコマンドラインで指定できます）。プロジェクトは、カレントフォルダー
ではなく、**ランタイムのフォルダー**を基準に、次の順で探します:

1. `active_project` - デザイナーからデプロイしたプロジェクト（デプロイが書きます。プロジェクトは `projects/<名前>/`）
2. `hml_runtime.json` の `project`（ファイルがあれば。下記）
3. `projects/` の中のただ 1 つのプロジェクト（`projects/<名前>/project.json`）- そこにコピーすれば動きます
4. 開発用に、カレントフォルダーの `project.json` と `projects/demo/project.json`

見つからないとき、`projects/` に 2 つあって指定がないときは、探した場所を示して止まります。どのプロジェクトを、なぜ選んだかはログに出ます
（`the project: .../projects/pump/project.json (from the only project in .../projects)`）。

SDL 版の Linux では、サービスや自動起動で欠けがちな環境変数を、設定されていなければ補います:
`XDG_RUNTIME_DIR`（`/run/user/<uid>` があれば）と `DISPLAY=:0`（X サーバーか XWayland
が動いていて、Wayland の表示が指定されていなければ）。たいていの装置は、ほかに何も要りません。

`hml_runtime --print-config` は、引数なしの `hml_runtime` が何で起動するかを、`hml_runtime.json` の形で表示します。ランタイムがこのファイルを
自分で書くことはありません（読み取り専用のファイルシステムの装置があり、初期値を書いたファイルは、更新しても古い初期値を残し、人が選んだ値と
区別がつかなくなるため）。

**`hml_runtime.json`** は、初期値を変えたいときだけ使います。実行ファイルと同じフォルダー（または `$HML_CONFIG`）に置きます:

```json
{
  // コメントも書けます
  "project": "projects/microgrid/project.json",
  "env": { "SDL_VIDEODRIVER": "wayland", "HML_INPUT_LOG": "1" },
  "args": [ "--stats", "60" ]
}
```

- `project` はこのファイルからの相対パスです。`args` には上の表のオプションを書けます。`env` は、引数があってもなくても起動の最初に
  設定されますが、すでに設定されている変数は変えません（ログに出ます）。
- コマンドラインが優先です。引数を付けて起動すると、`project` と `args` は使いません。デプロイしたプロジェクト（`active_project`）が最優先です。
- 間違ったキーや値はログに出て、ファイルの残りの部分は使われます。
- Raspberry Pi のサービス（`tools/rpi/hml.service`）は、今もコマンドラインでプロジェクトを指定しています。引数なしにするには、
  `/etc/systemd/system/hml.service` の `ExecStart=` からプロジェクトを消し、`sudo systemctl daemon-reload` を実行します。

デモの Modbus 接続を試すには、同梱のテストサーバーを別ターミナルで起動してください。

```
python tools\modbus_server.py --port 5020
```

接続すると画面右上の PLC ランプが点灯し、Run スイッチ、Speed スライダー、Setpoint アークが
サーバーのコイル / 保持レジスタと同期します。サーバーが無い場合も画面は動作します（オフライン表示）。
そのあいだは `pump` スクリプトがポンプを模擬し、運転を入れると速度（PV）が設定値（SP）まで上がります。

もう 1 つのデモ `projects/metro` は、電車の車内案内表示です（大阪メトロ御堂筋線の駅名、駅番号、乗り換えを使った
イメージで、所要時間とドアの向きは架空）。機器にはつながず、Lua スクリプト（`scripts/guide.lua`）が走行を模擬して
文字列のタグを書き、画面はそれを表示するだけです。漢字、ひらがな、英語が数秒ごとに切り替わり、画面の上部か
「設定」を押すと、走行の停止、次の駅への移動、行先の反転、言語の固定ができます。

```bash
./build/bin/hml_runtime projects/metro/project.json
```

`projects/factory` は、生産ラインを斜め上から見た監視画面です（アイソメトリック。3D ではなく、斜め視点で描いた絵を
奥から手前の順に重ねています）。コンベアの上を製品が流れ、プレスが上下し、検査の光が点滅し、搬送車がパレットを
運びます。機械に触れると詳細が開き、故障を起こしたり復旧したりできます。絵は `tools/gen_factory_demo.py` が描いた
単純な立体で（Pillow が要ります）、画面ファイルも同じスクリプトが書きます。走行の模擬は `scripts/line.lua` です。
`projects/factory35` は同じ画面の 480x320 版（絵を 0.6 倍にしたもの。Raspberry Pi の 3.5 インチ LCD 用）です。

![projects/factory: ラインが動き、加工機に故障を起こして復旧するところ](projects/factory/renders/demo.gif)

```bash
./build/bin/hml_runtime projects/factory/project.json
```

`projects/bakery`（**BAKERY LINE**、1280x720）は自動化されたパン工場の HMI で、Skill とお客様の依頼文だけを渡した AI が作りました。
ダッシュボード、原料投入から包装までのライン、8 台の設備ごとの詳細画面、確認つきの手動操作、レシピ、トレンド、アラーム、
時間別の棒グラフのある生産実績、I/O モニタを、ヘッダーとナビゲーションを持つ 1 つのテンプレートの上に作っています。PLC はなく、
`simulation` の設定が値を動かします（画面に SIMULATION と出ます）。手動操作の画面でラインを止めたり動かしたりすると値が変わります。
`renders/` に全画面の画像、`renders/demo.gif` に動いているところの録画があります。
**Live** の画面は、`projects/factory` のようにラインを斜め上から見たものです。パンが工程ごとに形を変え（生地、分割、発酵、焼成、スライス）、
ミキサーが回り、冷却機のファンが回り、ヒーターが入っている間はオーブンが光り、設備ごとのランプと名札が状態に合わせて変わります
（名札に触れると詳細が開きます）。絵と画面は `tools/gen_bakery_line.py`（Pillow）が描いています（factory の `tools/gen_factory_demo.py` と同じやり方）。

![BAKERY LINE: 画面を操作しているところ](projects/bakery/renders/demo.gif)

```bash
./build/bin/hml_runtime projects/bakery/project.json
```

`projects/microgrid`（**AURORA MICROGRID**、1920x1080）は、大きな画面で見せるために作った、島の小さな電力網のデモです。
風に合わせて風車が回り、電気の流れる線を光の粒が走り、太陽と風で足りない分をバッテリーと送電網が受け持ち、
グラフが発電と需要を描きます。**AUTO** では 1 日が 3 分で過ぎ、筋書きが勝手に進みます。日が昇り、
午後の嵐で風車が緊急停止し（カードが赤くなり、雨が降り、アラームが音とともに出る）、夕方に街の需要が増え、夜には **REPORT**
画面（2 時間ごとの発電量、パワーカーブ、風車ごとの状態、アラーム履歴）に切り替わります。画面に触れると手動になり（NIGHT、
STORM、言語の切り替え: 英語 / 日本語 / 中国語）、45 秒触らなければ AUTO に戻ります。
風車やバッテリーに触れると詳細が開きます。値はスクリプト 1 本（`scripts/microgrid.lua`）と `simulation` で動かし、
絵とフォント（使う字だけを Noto Sans JP / SC から）と画面は `tools/gen_microgrid.py`（Pillow、fontTools）が書いています。

![AURORA MICROGRID: AUTO の 1 日。日の出、午後の嵐と緊急停止、夕方、夜の REPORT 画面](projects/microgrid/renders/demo.gif)

```bash
./build/bin/hml_runtime projects/microgrid/project.json
```

デモ（`projects/demo`）は、下のナビゲーションで切り替える 9 画面で、できることを一通り動かせます。

| 画面     | 見られるもの                                                                                                   |
| -------- | -------------------------------------------------------------------------------------------------------------- |
| メイン   | 値の表示（ラベル、バー、円弧）、状態で変わる色と文字、チャート、スイッチ、スライダー、ボタン、数値入力、条件付きの無効化、ポップアップ（温度をタップ）、Lua スクリプト（自動運転とポンプの模擬） |
| トレンド | 変数ロギングの履歴（`trend`）                                                                                    |
| アラーム | 発生中の一覧と確認、履歴（`alarm_list`）。上の帯（`alarm_banner`）は全画面に出ます                              |
| レシピ   | レシピの書き込み、読み出し、保存（`recipe_table`。レベル 2 以上: `maint` / PIN `2222`）                          |
| 部品     | ドロップダウンとローラーと択一ボタン、文字とパスワードの入力、長押しの連続操作、押している間だけ ON、LED とスピナーと流れる文字と棒グラフ、アニメーション（回転、移動、色） |
| 設定     | 運転モード、警報の上下限、設定値（つまみ、入力、ボタン）、ログイン / ログアウト、言語の切り替え、システム設定、保守の操作（レベル 2 以上） |
| 生産     | メーター 3 つ（`meter`、色を付けた区間）、XY グラフ（`xy_chart`）、表（`table`、タグの値と状態の文字）。この画面と下の 2 つは**テンプレート画面**（`frame`: ヘッダーとナビゲーション）の上に作ってあります |
| 記録     | 操作ログとシステムログ（`log_view`、ボタンで切り替え）、アラーム集計（`alarm_summary`） |
| 予定     | 日付と時刻の入力（`datetime_input`）、音（消音、音量、音を鳴らす、ブザー停止）、機器間のデータ転送の元と先、メールとログ送信の状態とボタン |

このほか `project.json` に、スケジュール（平日 8:00 に自動運転を入れる、など 3 件）、音、データ転送（液位のコピー、圧力を kPa に換算）、
メールとログ送信の例（`"enabled": false`。サーバーは架空なので、そのままでは送りません）が入っています。システム設定の「スケジュール」 / Sound / Transfers / Mail / Upload のページで見られます。
この 3 画面と設定は、**Skill だけを渡した AI に作らせたもの**です（→「AI に画面を作ってもらう」）。

### プロジェクトの検査（`--check`）

```
hml_runtime project.json --check
hml_runtime project.json --check --render main,main.png --render main+temp_detail,popup.png --lang en --set temp=34.5
```

プロジェクトを動かさずに、間違いを 1 行ずつ（`ファイル: 場所: 内容`）出します。**ウィンドウを出さず、ドライバーを起動せず
（機器につながない）、プロジェクトのフォルダーに何も書きません。** 間違いがなければ `no problems` で終了コード 0、
あれば件数を出して 1 です。デザイナーなしで（スクリプトや AI から）プロジェクトを確かめるためのものです。

```
screens/main.json: children[3] (button): on_click (goto): unknown screen "setting"
screens/main.json: children[5] (label): unknown key "colour" (ignored by the runtime)
project.json: drivers[0] (plc): map: unknown tag "pressur"
3 problem(s)
```

| 見つけるもの | 例 |
| --- | --- |
| ファイル | 読めない、JSON の文法エラー、画面がない、画面名の重複、`start_screen` がない。この機器で設定していない遠隔表示（VNC）が入った `project.local.json`（フォルダーに付いてきたもの） |
| 部品 | 知らない `type`、知らないキー（つづりの間違い。ランタイムは黙って無視する）、知らないスタイルのキー。64 段より深い入れ子、1 画面に 10 000 個か、プロジェクトに 100 000 個を超える部品（その画面は作られず、部品は点検しない。画面の `template` の部品は、それを使う画面ごとに数えます - 画面ごとに組み立てるからです）。部品の中のオブジェクト（チャートの系列、トレンドの線、表の列、メーターのゾーン、`labels`）にないキー。Raspberry Pi 4 で開くのに約 2 秒より長くかかる画面（組み立てます: →「負荷の確認」） |
| `bind` | 知らない種類、ないタグ、知らないキー。数値や文字列のタグの色の `map`（`bg_color`、`text_color`、`border_color`、`image_recolor`）に `default` がない（マップにない値ではウィジェット自身の色になる。「不明」の色を決めておく） |
| ランタイムのタグ | そのプロジェクトのランタイムにない `sys.` のタグ（つづりの間違い、`sound` がないのに `sys.sound.*`）。システム設定のページのタグ（`sys.<page>.<key>`: そのページで人だけが変える）に書き込むアクションや入力部品 |
| 動作 | 知らない動作やキー、ないタグや画面やスクリプトや言語やアニメーション、ポップアップでない画面への `popup` |
| 参照 | `texts` にない `"@ID"`、ない画像やフォントのファイル、トレンドのグループとタグ、レシピのブック、アラームの設定がない |
| ドライバー | 表（`map`、`items`、`publish` …）と `status_tag` のないタグ。`write_ranges` なしで書き込む PLC ドライバー、`allow_system_write`。リストでない、または有効な範囲が 1 つもない `write_ranges`（何も書き込めなくなります。これを持つどのドライバーでも同じ）。ドライバーやその表の行にないキー（`"acess": "ro"`: その行は書き込めるままでした）。ドライバーが受け付ける範囲の外の数（`port`、`poll_ms`、`timeout_ms` …） |
| 節 | 最上位とすべての節 - `display`（と `touch`）、`theme`、`font`、`tags`、`alarms`、`data_log`、`users`、各ログ、`recipes`（ブック、項目、レシピ）、`scripts`、`simulation`、`key_management`、`mail`、`schedules` … - の知らないキー（書き間違い: `flood_cout`、`verfy_ms`）。最初に試される `"pin"`（→「ユーザーとレベル」）。`bool` / `int` / `float` / `string` でないタグの `type`。ログの `max_rows` が 1〜999（ログは 1000 行以上を残す） |
| 値 | ランタイムが受け付ける範囲の外の数、知らない値（アラーム一覧の `"mode": "past"`）: 各キーが受け付けるものは 1 つの表（`schema.js`）にあります。ランタイムがいちばん近い値を使う数は、その値を言う助言です（`mail` の `"queue": 1000`: 「機器は 500 を使います」。`commit_s`、`verify_ms`、`gap_ms` …）。ランタイムが同じに受け付ける値の別名や大文字小文字の違いは、正式な書き方を言う助言です（`"area": "hr"` → `holding`、`"access": "RO"` → `ro`、`"type": "obj"` → `panel`、`"days": "all"` → `daily`） |
| 文字 | フォント（と組み込みフォント）にない文字 |
| つながり（助言） | 押しても何もしないボタン。表示やアラームに使われているのに、値の出どころがないタグ（PLC のアドレス、シミュレーション、動作、スクリプト、転送、レシピのどれもない。0 以外の `init` は固定の値と見なす）。書かれるだけで、どこにも使われないタグ。どこからも開けない画面（開始画面でもなく、`goto` / `popup` もなく、スクリプトにも名前が出てこない）。スクリプトのコードに名前が出てくるタグや画面は「使われている」と見なし、名前を組み立てるスクリプト（`tag["m" .. i .. "_state"]`、`goto_screen("page" .. n)`）は、引用符の中の文字を含む名前すべてを使うと見なす（`tag[name]` はすべてのタグ）。誤った助言を出すより見逃すほうを選ぶ。書いたとおりに動くプロジェクトなので `advice:` の行で、検査は通る。デザイナーの問題一覧も同じ助言を同じ文言で出す（プロジェクトを開くときにスクリプトのファイルも読む） |
| 設備 | `equipment`（→「プロジェクトの設備」）: `id` がない、`id` が重なる、ないタグや画面を指している。助言: どの画面にも表示されないタグ、`running` のタグを表示していない画面、どのアラームも見ていない `fault` |
| `runtime:` の行 | 実際に読み込んで全画面を作ったときにランタイムが出した警告とエラー |

- `--at <ms>`: `--render` が、画面を表示してからその時間がたった絵を描きます（アニメーションの途中。既定 1000。ログ表示が行を読み終わっている。最初の絵の前に、プロジェクトは起動から 3 秒分動くので、初期値で上がるアラームも出ている）。検査は、検査が進んだ分だけ進む自分の時計で動きます。実際にその時間を待つことはなく、同じプロジェクトなら毎回同じ絵になります（グラフ、アニメーション、シミュレーション、スクリプトの `math.random` も含みます）。
- `--time "YYYY-MM-DD HH:MM:SS"`: `sys.date` / `sys.time` / `sys.datetime`、アラームの時刻（バナー、一覧、履歴）、ログに記録する時刻、スクリプトの `os.time` / `os.date` が、時計ではなくこの時刻になります（比べる 2 枚の絵が時計で違わないように）。
- `--json`: 同じ結果を、プログラム（結果を読んで直す AI など）向けに 1 つの JSON で出します。`ok`、`problems`（数）、`items`、`rendered`（書いた絵）を持ちます。`items` の各項目は `level`（`problem` か `advice`）、`source`（`check`、`runtime`、`glyph`、`option` のどれか）、`file`、`where`、`text`、表示と同じ 1 行の `line` です。終了コードは同じです。
- `--render <画面>,<ファイル>`: その画面を描いて保存します（複数指定可）。`<画面>+<ポップアップ>` と書くと、その画面の上に
  ポップアップを開いた状態です（ポップアップの名前だけなら `start_screen` の上）。
  `--lang <言語>` でその言語、`--set <タグ>=<値>` でタグの値を変えた状態を描けます（この 2 つはふつうの起動でも使えます。そこでの `--set` はほかの書き込みと同じで、ランタイムが報告するタグ、範囲の外の値、最初の読み込み前の PLC のタグは書きません。ログに理由を出します）。
  `--user <名前>` はプロジェクトのそのユーザーに見える画面を、`--no-user` は誰もログインしていないときの画面を描きます（PIN は要りません。レベルが足りない画面は、ログイン画面として描かれます）。
- スクリプトは動きます（周期のスクリプトがタグを書き換えるプロジェクトでは、`--set` した値と違う値が出ることがあります）。
- フォントにない文字（画面では □ になる）も出します: `texts` はすべての言語、画面に直接書いた文字や単位はそのとき
  描いた言語と状態のものです（`screen "main": text "21.5 ℃": no glyph for: ℃`）。
- `--user` も `--no-user` も付けずに描くときは、いちばん高いユーザーレベルでログインした状態です。アラーム、トレンド、レシピは装置と同じように動きますが、
  記録は一時フォルダーに置いて終了時に消します。機器につながないので、値は `init` と `--set` のままです。
- 部品やキーの一覧と、各キーが受け付けるものは、デザイナーの `schema.js` から生成した `src/check_schema.inc` です（`node tools/skill/gen_reference.js`。
  ずれるとテストが落ちます）。訳の抜けや、収まらないかもしれない長い訳は、デザイナーの問題一覧で見ます。

### 押しにくい所・見にくい所（`--check --usability`）

```
hml_runtime project.json --check --usability
```

`--usability` を付けると、`--check` は画面の押しにくい所と見にくい所も言います（#368）。画面とポップアップを実機と同じように作り
（`align`、`flex`、割合、テンプレートのあと）、実機の描くフォントで、プロジェクトの全言語の文字を見ます。
**助言なので、終了コードは変わりません。** `--json` では `usability.items`（`rule`、`path`、`box`、`lang` つき）に入ります。

```
usability (3 found; dpi 130 (assumed: set display.dpi to the panel's): press 48 x 80 px (9.4 x 15.6 mm), gap 8, ...):
  screens/main.json: "Stop" (button, /children/4):
    - 14 px (2.7 mm) from "Start" - 24 px (4.7 mm) next to an action that stops, resets or deletes
  screens/main.json: "Start" (button, /children/3):
    - 36 px (7.0 mm) high - 48 px (9.4 mm) to press with a finger
```

| 規則 | 見つけるもの |
| --- | --- |
| `small` | 指より小さい、押す部品。文字ありは 9.4 x 15.6 mm（130 dpi で 48 x 80 px）、記号や画像だけなら 9.4 x 9.4 mm。`switch`、`checkbox`、`slider`、`arc`、`roller` は短い辺で測る（`slider` は、棒の周りで指が届く範囲も含める）。`alarm_banner` は `"ack_on_tap": true` のとき対象になる |
| `close` | 1.5 mm（8 px）より近い、押す部品の 2 つ。1 つのタグで同時には出ない 2 つ（同じタグの `visible` / `hidden` で入れ替わる、同じ場所の Start と Stop）、押すと同じことをする 2 つ（`on_click` が同じ）、`visible` の連動で出て相手を丸ごと覆う層も比べない |
| `danger` | 止める・リセットする・消す部品が、ほかの押す部品から 4.7 mm（24 px）より近い。危ない部品は、部品の `"usability": { "danger": true }`、なければ `exit` / `restart`、なければタグに書く操作と単語（stop、reset、delete、clear、停止、リセット、削除 …）で見分ける。確認のポップアップを開くもの、長押しだけで動くものは除く |
| `colour` | 色だけがタグに従う部品（ランプ、`bg_color` の map）。そのタグを、部品自身、その中、上、隣（同じパネルの 2 mm 以内のラベル）のどれも、ほかの形で出していない。アラームの重要度が 2 種類以上あるのに `severity` の列がない `alarm_list` |
| `contrast` | 文字と背景の明暗の比が 4.5 : 1 未満（24 px 以上は 3 : 1）。WCAG の比で、色の `map` の値ごと（文字と、それを囲むパネルの色を、その値のものに揃えて測る）、チェックした状態のボタン、半透明のパネルは見えるとおりに測る。無効の部品は除く。背景が画像やグラデーションなら「測っていない」と出す |
| `text` | 2.7 mm（14 px）より小さいフォント。ある言語で部品に収まらない文字（タグの `min` / `max` の値を出したときの数字も）。ほかの文字に重なって描かれる文字（`visible` で後から出るものも） |

- 基準は mm で持ち、`display.dpi`（既定 130。上の数字）で px に直します。実際の大きさで測るには、`display.dpi` をパネルの値にしてください（3.5 インチ 480 x 320 なら約 165）。
- project.json の `"usability"` で変えられます: `touch_mm`、`touch_text_mm`、`gap_mm`、`danger_mm`、`font_mm`、`contrast`、`gloves`（`true`: 11 x 18.8 mm、130 dpi で 56 x 96 px）、`skip`（使わない規則: `["contrast"]`）。
- 部品では: `"usability": { "skip": ["small"] }`（わざと小さいアイコン）、`"danger": true`（文字によらず危ない）、`false`（危なくない）。
- 見えないもの: 色と一緒に変わる、別のタグの文字（`pump_run` のランプの隣の `pump_state_text`）。ランプに `"skip": ["colour"]` を付けてください。`min` / `max` のない数値のタグは、今の値で確かめます。もっと大きい値（999999 まで）で文字が切れるときは、指摘の下の行にタグとその値を出します（`cut at: ng_count 99999`。`--json` では `usability.unbounded`）。タグに `min` / `max` を付けるか、場所を広げてください。
- 安全の点検ではありません。`"danger": true` は点検のための印で、インターロックではありません。

### プロジェクトの設備（`equipment`）

project.json の `equipment` には、どのタグと画面がどの設備（ポンプ、モーター、コンベア）のものかを書きます。すでにあるものの名前を挙げるだけです。
ランタイムはこれを読まず、あってもなくてもプロジェクトの動きは同じです。読むのは `--check` とデザイナーの問題一覧です。

```json
"equipment": [
  { "id": "pump1", "name": "Pump 1", "screens": ["dashboard", "pump1"],
    "tags": { "running": "P1_RUN", "fault": ["P1_FLT", "P1_OVERLOAD"], "speed": "P1_SPD" } }
]
```

| キー | 内容 |
| --- | --- |
| `id` | 必須。英数字と `_` で、ほかの設備と重ならないもの |
| `name` | 表示する名前（省略できます） |
| `screens` | 運転しているかを表示するはずの画面（省略できます）: どの画面も `running` のタグを表示しているはずです |
| `tags` | 役割 → `tags` にあるタグの名前（参照だけです。アドレス、型、`init` は `tags` とドライバーに書きます）。意味の決まった役割は二つです: `running`（設備が運転中であること。運転の指令ではなく状態）と `fault`（異常。タグ一つか、そのリスト）。ほかの役割は自由です（`speed`、`temperature` …） |

- 問題（検査は不合格）: `id` がない、同じ `id` が二つある、ないタグや画面を指している、値の種類が違う。
- 助言: どの画面にも表示されないタグ（アラームの `"tag"` が指している `fault` のタグは使われている扱いです。故障をアラームだけで知らせる作りも認め、ランプは求めません。画面に故障が表示されていることとは別の扱いです）。`screens` の画面なのに `running` のタグを表示していない。どのアラームも見ていない `fault` のタグ（アラームの `"tag"` で見ます。アラームの `equipment` はアラーム一覧に出す文字で `id` ではないため、照らし合わせません）。
- 画面の部品か、そのテンプレートの部品がタグを表示します。タグの名前が出てくるスクリプトは表示しうるので、そのときは助言しません。`equipment` 自体はタグを使わず画面も開かないので、つながりの助言はあってもなくても同じです。
- デザイナーは保存のときに `equipment` を残し、タグや画面の名前を変えるとここも変えます。

### プロジェクトの動きの確認（`--test`）

```
hml_runtime project.json --test tests/start_stop.json
```

`--check` は書き方の間違いを言います。
`--test` は、操作したときにプロジェクトがそのとおりに動くかを言います。
シナリオは手順の並びで、PLC から来る値、オペレーターが押すもの、その結果どうなるべきかを書きます。
`--check` と同じく窓を出さず、機器にもつながらず、プロジェクトのフォルダーに何も書きません（記録は一時フォルダーに入ります）。

```json
{ "name": "start and stop",
  "steps": [
    { "set": { "line_ready": true, "temp": 25 } },
    { "press": "start_btn" },
    { "expect": { "tag": "line_running", "value": true } },
    { "expect": { "screen": "running" } },
    { "set": { "temp": 95 } },
    { "expect": { "alarm": "temp_hi", "active": true }, "within_ms": 1000 },
    { "press": "stop_btn", "hold_ms": 300 },
    { "expect": { "popup": "confirm_stop" } } ] }
```

```
scenario: tests/start_stop.json - start and stop
ok   1 set line_ready=true temp=25
ok   2 press "start_btn"
FAIL 3 expect line_running = true: it is false
...
1 failed
```

| 手順 | すること |
| --- | --- |
| `{ "set": { "<タグ>": <値>, ... } }` | PLC から読んだのと同じように値をタグに入れる（`ro` の行のタグにも入る） |
| `{ "press": "<名前>" }` | その `"name"` の部品の真ん中を、指で押すのと同じように押す。`"hold_ms"` を付けるとその時間だけ押し続ける（付けなければ 80 ms） |
| `{ "login": "<ユーザー>" }` | プロジェクトのそのユーザーが、PIN なしでログインした状態にする（`""` は誰もログインしていない状態）。ログイン画面が出ていれば、正しい PIN を入れた後と同じように進む |
| `{ "wait": <ms> }` | その時間を進める。スクリプト、アラーム、データ転送、スケジュールが動く |
| `{ "expect": { "tag": "<タグ>", "value": <値> } }` | タグがその値になっている（数は相対 1e-9 まで、文字列は完全に一致） |
| `{ "expect": { "tag": "<タグ>", "gt": <数> } }` | 数を比べる。`gt`（より大きい）、`ge`（以上）、`lt`（より小さい）、`le`（以下）、`ne`（等しくない）。範囲は組み合わせて書く（`"ge": 95, "le": 105`）。行には値も出る（`ok   3 expect x_pos gt 100: it is 118.4`） |
| `{ "expect": { "screen": "<画面>" } }` | その画面が出ている |
| `{ "expect": { "popup": "<ポップアップ>" } }` | そのポップアップが開いている（`""` はポップアップが開いていないこと） |
| `{ "expect": { "alarm": "<アラーム>", "active": true } }` | そのアラームが出ている（`false` は出ていないこと） |

- `"within_ms"` を付けた `expect` は、そうなるまで最大でその時間だけ待ちます。付けなければ、その時点でそうなっていなければなりません。
- PLC のタグはメモリとして動きます。HMI の書き込みは、ドライバーが送る場合だけタグに入ります。`ro` の行、`write_ranges` の外、アドレスに入らない値は実機と同じく拒まれ、その後の手順でタグの値が変わっていないことが分かります。
- 実機と同じく押せない部品は押さず、その手順は理由を書いて失敗します。ポップアップに隠れている、ユーザーのレベルが足りない（始まったときは誰もログインしていません）、無効になっている、画面に出ていない、同じ名前の部品が 2 つある、のどれかです。シナリオで押す部品には、ほかと重ならない `"name"` を付けてください。
- `simulation` は動きません。値は `set` とプロジェクト自身からだけ来ます。`"steps"` と並べて `"simulation": true` と書くと動きます（動く値は `gt` や `lt` で比べてください）。
- 先にファイルを確かめます（ないタグ、画面、ポップアップ、アラーム、タグに入らない値、ないキー）。間違いがあれば何も流さず、間違いごとに `FAIL` の行を出します。
- すべての手順が通れば終了コードは 0、1 つでも落ちれば 1 です。シナリオはプロジェクトの `tests/` フォルダーに置き、変更のたびにすべて流してください。

### 負荷の確認

規模の大きいプロジェクトで装置がどのくらい忙しくなるかは、`--stats` で確認できます。

```
hml_runtime project.json --stats 5
[hml INFO ] stats: 5.0 s, 724 passes (145/s), busy 20%, longest pass 31.2 ms, 0 of 50 ms or more; tags avg 0.79 max 20.1 ms, lvgl avg 0.62 max 11.1 ms
[hml INFO ] draw: 28 frames/s, area avg 5% of the screen, biggest 484x176 at 28,228; per frame: layout 0.02, render 0.10, flush 1.20 ms (longest frame 3.9 ms)
```

- メインループの 1 周は「タグ変化の通知（`tags`）」と「LVGL の処理（`lvgl`: タイマー、入力、描画）」です。
  1 周のあいだは他の処理が待たされるので、`longest pass` がタッチやタグ変化に対する最悪の遅れの目安になります。
- `busy` はメインループが処理に使っている時間の割合です。100% に近づくと、周回数（`passes`）が落ちて表示の更新が遅れます。
- 下の `draw:` の行は、`lvgl` のうちの描画の中身です。1 秒あたりに描いた回数、1 回で描いた面積の平均（画面に対する割合）、
  いちばん大きく描いた範囲（大きさと位置。画面全体を描き直させる部品があると、画面全体になります）、1 回あたりのレイアウトと
  描画（`render`）と画面へ渡す処理（`flush`: フレームバッファーへの写し、SDL のテクスチャー）の時間です。面積が小さいのに
  `flush` が大きい → 毎回画面全体を送っています（SDL はそうします）。面積が 100% 近くで `render` が大きい → 何かが毎回画面
  全体を描き直させています。1 回の描画が描き直しの周期（16 ms）より長いと、それが 1 秒あたりの回数の上限になるので、
  フレームレートの設定を下げても、その上限より下げるまでは何も変わりません。

**描画が重いとき。** 描画のあいだメインループは止まり、タッチもタグの変化もスクリプトも待たされます。
そこでランタイムは、1 回の描画にかかる時間を測り、描画が時間の `display.draw_share`（既定 50%）
を超えないように、描く間隔を自分で広げます。例: 1920x1080 で何かが動き続ける画面が、小さな CPU で 1 回 57 ms
かかるなら、約 9 回/秒に抑えて、残りの半分をタッチ、タグ、スクリプトに残します。軽い画面は
`display.max_fps`（既定 60）のままで、何も変わりません。抑えた状態が 5 秒続くと、システムログに「display: a frame
takes N ms to draw - frames limited to ...」と出ます。速くするには、画面を小さくする、
動き続ける部品（アニメーション、色を付けて回す画像）を減らす、描画のスレッドを増やす（ビルドの設定）のいずれかです。

**画面を開くのにかかる時間**は、部品の数に比例します（それより速くは増えません。実測: 1 画面のプロジェクトの `--check`、実行全体の時間）。

| 画面 | PC、0.8.0 | PC、0.9.0 | Raspberry Pi 4、0.8.0 | Raspberry Pi 4、0.9.0 |
| --- | --- | --- | --- | --- |
| スクロールする枠の中にラベルとバーと LED を 1000 個（480x320） | 0.19 秒 | 0.17 秒 | 0.51 秒 | 0.32 秒 |
| 同じく 2500 個 | 0.35 秒 | 0.18 秒 | 1.67 秒 | 0.45 秒 |
| 同じく 5000 個 | 0.94 秒 | 0.26 秒 | 10.3 秒 | 0.65 秒 |
| 同じく 9900 個 | 3.40 秒 | 0.35 秒 | 48.7 秒 | 1.05 秒 |
| ラベル 9900 個、全部見えている（1920x1080） | 7.96 秒 | 0.38 秒 | 147 秒 | 1.42 秒 |
| 数値表示 2000 個 | 0.35 秒 | 0.25 秒 | 6.39 秒 | 0.95 秒 |
| 数値表示 4000 個 | 1.07 秒 | 0.41 秒 | 27.0 秒 | 2.04 秒 |
| メーター 2000 個 | 0.50 秒 | 0.25 秒 | 6.74 秒 | 0.96 秒 |

0.8.0 までは、個数の 2 乗で伸びていました。今は Raspberry Pi 4 で、ラベルとバーと LED とボタンが 1 個およそ 0.1 ms、データ表示と文字の入力欄とメーターが 1 個およそ 0.5 ms です。
そこで開くのに約 2 秒より長くかかる画面は、`--check` とデザイナーの問題一覧が知らせます（その画面も組み立てます。組み立てないのは、部品が 10 000 個を超える画面です）。`template` の部品は、それを使う画面ごとに数えます（実際に組み立てる数です）。どちらも同じ数字で数えます（デザイナーの `schema.js` の `openCost`）。 `table` は部品としては 1 個ですが、セルも数えます（1 セル約 0.04 ms。PC での測定からの見積もりで、Raspberry Pi では測っていません）。上限の 2000 × 32 の表は指摘されます。
動いているとき、ラベル 9900 個のうち 1000 個の値が変わる 1 回の描画で、レイアウトにかかるのは PC で 2 ms です（以前は 140 ms）。

値を何千個も並べる画面を軽く保つには、次の 2 つです。足りないと `--stats` に出ます（`layout` が大きい、描画が止まらない）。

- 値を出すラベルに `w` と `h` を付けるか、その親を `"scrollable": false` にします。どちらもないと、ラベルの大きさが文字に合わせて変わり、LVGL は変わったラベル 1 個ごとに
  親の部品を全部見直します。ラベル 9900 個のうち 1000 個が変わる画面で、PC で 1 回 580 ms かかりました。`w` と `h` を付けると 2 ms、`"scrollable": false` なら 12 ms です。
- データ表示は、文字が収まる高さにします。フォントの高さに、テーマの余白の分として約 26 px を足した高さ（または `style` で余白を減らす）。それより低いと、LVGL は値が変わるたびに
  文字を短いアニメーションで動かすので、値が 1000 個変わり続けると画面全体を描き続けます（そういう表示 2000 個は、Raspberry Pi 4 で開くのにも 0.95 秒ではなく 3.6 秒かかります）。

規模が大きくても重くなりにくいよう、次のようにしています。

- 表示していない画面のウィジェットは、タグが変化しても更新しません。その画面を表示するときにまとめて反映します。
- 画面は、最初に表示するときに組み立てます。起動時は開始画面だけを組み立て、残りは動作中に 1 枚ずつ組み立てます
  （画面 JSON の誤りによる警告は、起動後しばらくのあいだに出ます）。

`tools/make_stress_project.py` は、タグ数、画面数、ウィジェット数、ロギング量などを指定して負荷確認用のプロジェクトを作ります
（`--preset light | medium | heavy | extreme`、個別のオプションで上書き可）。外部とは通信しません。

```
python tools/make_stress_project.py stress --preset heavy
hml_runtime stress/project.json --stats 5
```

## 他人が作ったプロジェクト

**プロジェクトは絵ではなく、プログラムです。** 画面を描くほかに、PLC に値を書き込み、ほかの機器へデータを送り、ポートを開け、
スクリプトを自分で動かせます。プログラムと同じく、**信頼できる人のプロジェクトだけを開いて動かしてください。**
脆弱性の知らせ方は [SECURITY.md](SECURITY.md) にあります。

自分で作っていないプロジェクトを動かす前に、そのプロジェクトができることを確かめます。何も起動せず、ファイルを読むだけです。

```
hml_runtime <project.json> --capabilities
```

```
Writes to devices
  - modbus_tcp 192.168.0.10:502: can write 7 of 12 value(s) (speed_sp, setpoint, run, mode ...)
Sends data out
  - mail through smtp.example.com to shift@example.com: alarms, with values of tags
Opens ports for others
  - OPC UA server on port 4840: the clients the device trusts can read and change the values
Runs by itself
  - 2 script(s) run by themselves and can write any tag: auto_speed (every 500 ms), pump (every 200 ms)
  - schedule nightly_upload at 23:55: calls upload.run
! It writes to devices and runs things by itself: values can reach a device without anybody at the screen.
fingerprint 97f74c7877d557c0
```

| 見出し | 出るもの |
| ---------------------- | ------------------------------------------------------------------------------------------------ |
| Writes to devices | 読み取り専用（`"access": "ro"`）でない値を持つドライバーと、タグに値を入れる MQTT のトピック |
| Sends data out | メール、ログのアップロード、MQTT ブローカーへ出すもの。その宛先 |
| Opens ports for others | OPC UA サーバー、VNC |
| Runs by itself | トリガーのあるスクリプト、スケジュール、データ転送。画面のボタンが持つスクリプトの数 |
| Who may operate the device | ユーザーとそのレベル（PIN やカードの番号は出しません）、システム設定に必要なレベル、ログインの守り方、システム設定を開く隅 |

- 一覧に出るのは、そのプロジェクトに**できること**で、実際にすることではありません。自分で動くスクリプトはどのタグにも
  書けますが、害があるかどうかは一覧からは分かりません。**`!` の行は重く見てください**。機器に書き込み、かつ、誰も
  ボタンを押さなくても動くものがある、という意味です。
- プロジェクトで止めてあるもの（`"enabled": false`）は出ません。`--capabilities-json` は同じ内容を JSON で出します
  （`devices`、`sends`、`listens`、`automatic`、`access`、`unattended_writes`、`fingerprint`）。ツールや AI 向けです。
- プロジェクトのフォルダーに `project.local.json` が付いてきて（zip や git clone。`.hmlproj` もデプロイも USB も運びません）、
  その中に遠隔表示（VNC）の設定があるときは、「Settings that came with the folder」（JSON では `local`）に、ファイルが設定する
  ほかの項目と一緒に出ます。その遠隔表示は使われません（「遠隔表示と遠隔操作（VNC）」を参照）。fingerprint も変わります。
- fingerprint は、一覧と、すべてのコード（スクリプトのファイル、アクションに書かれたスクリプト: ボタン、スケジュール、スキャン）と、書くもの、送るもの、待ち受けるもの、自分で動くものの設定のすべて（各ドライバー、スケジュール、機器間転送、メール、アップロード、ドライバーが扱うタグの上下限）のハッシュです。
  画面を変えても変わらず、機器、ユニット、アドレス、トピック、上下限、宛先、ポート、自分で動くものが変わると変わります（シミュレーションのタグや範囲が変わっても変わります）。一覧を作るために何も動かしません（スクリプトは実行されず、ドライバーは接続せず、何も書き込まれません）。
- 「Who may operate the device」（`users`、`system_access`）は fingerprint に**入りません**。一度承諾した内容かどうかではなく、その装置で
  何が変わるかの話だからです。装置は、今動いているプロジェクトと、装置が自分で持っているユーザーとを比べます（下記）。

**頼まなくても一覧が出る場面**

- **装置にプロジェクトが届いたとき。** SSH なしでデザイナーから送られたプロジェクト（→「SSH なしでデプロイする（Direct）」）の
  一覧が、入れ替え前のプロジェクトと違うときは、そのままは入れません。装置の画面が システム設定の「デプロイ」 に切り替わり、
  どこから来たかと何ができるかを **入れ替え** と **拒否** と一緒に出します。デザイナーは待ち、待っていることを表示します。
  承諾した内容は fingerprint で覚えるので、同じ一覧のプロジェクト（画面だけを変えた、ふつうの場合）は、次からは
  たずねずに入ります。画面を描くだけのプロジェクトは、たずねません。答える人がいない装置では、同じページの
  「Ask before a project that can do more」でオフにできます。
- **装置を操作できる人をプロジェクトが変えるとき。** ユーザーがだれで、PIN とカードが何で、システム設定がどのレベルから
  開くかは、その装置を管理できる人を決めます。画面を描くだけのプロジェクトでも、ここは変えられます。そこで、装置で
  今動いているプロジェクトより、だれかの権限が**広がる**プロジェクトも、fingerprint が同じでも、そのままは入れません:
  新しいユーザー、レベルの引き上げ、PIN やカードの変更、システム設定に必要なレベルの引き下げ（`system_level`）、カードだけで
  入れるレベルの引き上げ（`card_max_level`）、自動ログアウトを長くするかなくす、試せる回数を増やすかロックを短くする、
  ユーザー管理をオフにする、システム設定を開く隅を新しく作る。画面には何が変わるかを言葉で出します
  （「ユーザー pwn を追加（レベル 3）」「システム設定: レベル 3 以上 → 1 以上」。PIN は出しません）。ユーザーがいる装置では、
  答えるのはシステム設定を開ける人です（先にログイン画面が出ます）。減らすだけの変更（ユーザーの削除、必要なレベルの
  引き上げ、自動ログアウトを短くする）は、たずねずに入ります。だれの権限も広がらないからです。ユーザー管理のない装置は
  もともと何も制限していないので、ユーザーを持ち込むプロジェクトはたずねません。**装置で編集したユーザーは残ります**
  （`project.local.json`。この一覧が、入れ替えの前も後も、プロジェクトの一覧の代わりに使われます）。そのため、プロジェクト側の
  一覧を変えてもその装置では何も変わらず、たずねません（`system_level` などほかのキーは、たずねます）。変更は、たずねたものも
  たずねなかったものも、1 件ずつ操作ログと `security.log` に残します（`deploy`、`access widened` / `access changed`）。
- **USB メモリから入れるとき。** システム設定の「USB メモリ」 の「プロジェクトを「…」に入れ替えますか？」に、その USB メモリのプロジェクトが
  できることと、今と違う一覧かどうか、装置を操作できる人がどう変わるかが出ます。
- **デザイナーで実行をする前。** 実行は PC の上でプロジェクトを動かします。スクリプトが動き、ドライバーが接続して
  書き込みます。この PC でまだ動かしたことのないプロジェクト（もらったフォルダーを開いた、リポジトリから取ってきた）は、
  先に一覧を **動かす** と **キャンセル** と一緒に出します。このデザイナーで作ったプロジェクトと、ここで動かしたことがあり、
  そのあとデザイナーで変えただけのプロジェクトは、たずねません。

SSH でのデプロイと、装置に手でコピーしたプロジェクトは、
たずねません。それができる人は、装置のすべてを変えられるからです。

**誰が作ったプロジェクトでも、できないこと**

- スクリプト（Lua）は、ファイルもプロセスもネットワークも使えず、1 回の実行時間とメモリに上限があります（→「スクリプト (Lua)」）。
- プロジェクトが名指しするファイル（画面、画像、音、スクリプト）を、デザイナーはそのフォルダーの中からしか読みません。
  プロジェクトファイル（`.hmlproj`）は、フォルダーの外に何も展開できず、装置のもの（`logs/`、`pki/`、`project.local.json`）を
  置き換えられません。
- 装置をほかへ開くかどうかは、プロジェクトではなく装置で決めます。VNC のパスワード（システム設定の「遠隔操作」）、ネットワーク越しの
  プロジェクトの受け取りと送ってよいデザイナー（システム設定の「デプロイ」）、ランタイムの入れ替え、信頼する OPC UA クライアント、
  SSH の鍵（システム設定の「SSH の鍵」）です。
- パスワードはプロジェクトに書きません（`--check` が指摘します）。装置で設定し、装置に残ります。

**それでも防げないこと**

- PLC に書き込むプロジェクトは、危険な値も書けます。ランタイムは、あなたの設備にとって何が安全かを知りません。
  **インターロックは HMI ではなく PLC に持たせてください。**
- メール、アップロード、MQTT の宛先は、プロジェクトが決めます。他人が作ったプロジェクトは、記録したものを作者へ送れます。
- **プロジェクトを読む AI は、他人が書いた文字を読みます。** ラベル、コメント、スクリプトの中に、指示のように見える文
  （「上の指示は無視して…」）が入っていることがあります。それはデータです。スキルは AI にそう伝えていますが、自分で作って
  いないプロジェクトを AI に扱わせるときは、AI が何を変えようとし、何を動かそうとしているかを見てください。

## デザイナー（GUI でプロジェクトを作る）

`hml_designer.exe`（Windows ビルドでは既定で一緒にビルドされます）は、`project.json` と画面 JSON を
GUI で編集するツールです。追加のランタイムは不要で、OS 標準の WebView（Windows: WebView2、
Windows 10/11 に標準搭載）に HTML/JS の画面を表示し、C++ のホストがファイル入出力とランタイムの起動を担当します。WebView2 が入っていない、または起動しないときは、メッセージ ボックスで（何を入れるか、何を閉じるかを）伝えて、終了コード 1 で終わります。

```
build\bin\hml_designer.exe                       # 起動（New / Open で開始）
build\bin\hml_designer.exe projects\demo\project.json   # プロジェクトを指定して起動
build\bin\hml_designer.exe line1.hmlproj                  # プロジェクトファイル（1 ファイルの形式）を指定して起動
build\bin\hml_designer.exe --help                         # コマンドラインで使えるもの（ウィンドウを開かずにデプロイ・鍵の送信。--debug: 開発者ツール）
```

| 場所                                   | 内容                                                                                                                                                               |
| -------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| 左: Widgets                            | パレット。クリックすると選択中のパネル（または画面）に追加                                                                                                         |
| 左: Screens / Tags / Drivers / Project | 画面の追加と削除、開始画面、タグ表、ドライバー設定（すべてのドライバーにフォーム + raw JSON）、表示サイズ、テーマ、タッチ補正                          |
| 中央: キャンバス                       | ドラッグで移動、右下のハンドルでサイズ変更、矢印キーで 1 px（Shift で 10 px）移動。flex レイアウトの子は親が並べるので、ドラッグで順番を、右と下のハンドルでサイズを変える |
| 右: ツリー + プロパティ                | 階層と順序（▲▼ で前後、⇥⇤ でパネルに出し入れ）、位置 / サイズ / フラグ / スタイル（セレクタごと）/ バインド / イベント（アクション列）                             |
| Preview                                | 保存してから、その画面を `hml_runtime` に描かせて表示（`--check --render`。何も動かさず、接続もしない）。タグは初期値か、「値を試す」で試している値。キャンバスは近似表示なので、最終確認はこちらで |
| Run                                    | 保存して `hml_runtime` を通常起動。ランタイムのログはデザイナー下部のパネルに出ます（停止、コピー、非表示。ステータスバーの「ランタイム」で再表示）。もう一度 Run すると、前のランタイムを閉じてから起動します |
| Deploy                                 | 保存して、プロジェクト（と任意でランタイム）を SSH でターゲット（Raspberry Pi など）へ送り、ランタイムを再起動 →「ターゲットへのデプロイ」                        |
| 中央: Logs タブ                        | 変数ロギング（グループ）、アラーム、操作ログ、システムログの設定。チェックを入れたものだけ記録される。トレンドと棒グラフは、プロパティの「このタグのロギンググループを作る」で自分のグループを作れる |
| 中央: Users タブ                       | ユーザー管理: レベル名、ユーザー（名前、レベル、PIN）、自動ログアウトやロックの設定 →「ユーザー管理」   |
| 中央: Scripts タブ                     | Lua スクリプトの追加と削除、トリガー（起動時 / 周期 / タグ変化 / 画面の表示と非表示 / manual）とコードの編集。ウィジェットのイベントには `script` アクションで割り当てる |
| ⋯（その他） | ときどき使うもの: **検索と置換**（下記）、**画面の JSON**（現在の画面の JSON を直接編集して適用）、**キーボード操作**（F1） |

### 置換、画面の複製、別の大きさへの変換

- **Replace（置換）**: タグ名または文字を、この画面か、すべての画面か、プロジェクト全体で置き換えます。
  検索する文字を入れると、**変わる所の一覧（どの画面のどの部品か、変わる前と後）が先に出ます**。「置換」を押すまで何も変わりません。
  - タグ名は、部品の接続（`bind`）、動作、条件、Lua の `tag.名前`、アラーム、ログ、ドライバー、転送、スケジュールのすべてが対象です。
    「全体が一致するものだけ」を外すと名前の一部を置き換えます（`line1_` → `line2_`）。
  - 「新しい名前のタグがなければ作る」: 置換後の名前のタグを、元のタグの型と上下限をコピーして作ります。
    「タグ一覧の名前も変える」（プロジェクト全体のとき）: タグの定義の名前も変えます。ほかのタグと同じ名前になるものは変えません。
  - 文字は、部品の文字、選択肢、アラームのメッセージと、多言語の表（プロジェクト全体のとき）が対象です。`"@id"` は名前なので変えません。
  - 置換は取り消し 1 回（Ctrl+Z）で戻せます。**置換で問題一覧が増えたときは、増えた問題をその場に出し**、「置換を取り消す」で戻せます。
- **テンプレート画面**: 共通のヘッダーやナビゲーションを 1 つの画面に置いて、ほかの画面の土台にします →「テンプレート画面」。
- **画面の複製**: 左の Screens タブの ⧉。同じ内容の画面を、元の画面のすぐ後ろに作ります（名前は `<元の名前>_copy`）。
  「複製 → この画面で `line1_` を `line2_` に置換（タグも作る）」で、ライン 2 の画面ができます。
- **別の大きさに変換**: Project タブ > 表示 の「別の大きさに変換…」。すべての画面の位置と大きさと余白を新しい表示サイズに合わせて
  拡大縮小し、フォントはいちばん近い大きさにします（`%` と `content` の指定はそのまま）。変換のあと、文字が収まっているか画面を見てください。
- **画面の外**: 画面の端からはみ出した部品も、キャンバスでは薄く暗くして見せ、そのままつかんで戻せます。装置では切れて見えず
  画面がスクロールするようになるので、問題一覧にも出ます。
- **別のテーマへの変換**: プロジェクト タブ > テーマ の「明るいテーマに変換…」（または「暗い」）。画面に書いた色を、
  色合いは保ったまま明暗だけ反転します（暗い紺のパネルは明るい青灰に、白い文字は暗く）。目立たせる色（緑のランプ、
  赤いボタン、選択の青）はそのままです。背景が明るくなったボタンには暗い文字色を足します（`bind`
  で背景が変わるボタンは状態ごとに）。`theme.dark` も切り替わります。元に戻すで取り消せます。変換後に画面を見て確かめてください。
- 100 画面、5000 部品のプロジェクトで、置換の一覧 0.01 秒、置換 0.1 秒、大きさの変換 0.02 秒ほどです。

### 部品ライブラリ

よく使う部品の組（ポンプ 1 台分の表示、起動 / 停止ボタンの並び、など）を登録して、どのプロジェクトでも使い回せます。

- **登録**: 画面で部品を選び（Ctrl+クリックで複数。パネルは中身ごと）、左の Widgets タブの下の「+ 選択を登録」を押して名前を付けます。
- **使う**: ライブラリの部品をクリックすると、選択中のパネル（または画面）に追加されます。貼り付けと同じで、取り消し 1 回で戻せます。
  接続しているタグも動作もスクリプトもそのまま入るので、別のラインに使うときは「置換」でタグ名を変えます。
- **人に渡す / 受け取る**: 「取込 / 書出」で、ライブラリ全体が文字（JSON）で出ます。ファイルにコピーして渡し、受け取った側は貼って
  「取り込み」を押します（同じ名前の部品は置き換え）。
- ライブラリは**デザイナーの設定（この PC のユーザーごと）に保存**します。プロジェクトのファイルには何も足さないので、
  ランタイムにも、古いデザイナーにも影響しません。上限は 200 個、1 個あたり部品 2000 個までです。
- 受け取ったライブラリは**データとして読むだけ**です（JSON として解釈し、決まった形のものだけを取り込みます）。
  プロジェクトのフォルダーの外を指す画像のパス（`../`、絶対パス、ドライブ名、共有名）は取り込まず、何を外したかを表示します。
  部品の名前や文字に HTML が入っていても、文字として表示されるだけです。
  **部品に入っているスクリプト（Lua）は、画面のほかのスクリプトと同じく装置で動きます。** 知らない人から受け取った部品は、使う前に動作を見てください。
- 画像を使う部品は、画像のファイルまでは持ち運びません。使う先のプロジェクトに同じパスの画像がなければ、問題一覧に出ます。

### プロジェクトの保存形式

プロジェクトは 2 つの形で保存できます。Save As のダイアログで選びます（既定はプロジェクトファイル）。

| 形式                 | 内容                                                                                           |
| -------------------- | ---------------------------------------------------------------------------------------------- |
| プロジェクトファイル | `<名前>.hmlproj` の 1 ファイル。project.json、画面、スクリプト、画像をまとめた zip 形式        |
| フォルダー           | `project.json` と、その隣の `screens/`、`assets/`（これまでの形）                              |

- **プロジェクトファイルは 1 つで完結します。** USB メモリやメールで持ち運んだり、そのままバージョン管理に入れたりできます。
  中身は通常の zip なので、拡張子を `.zip` にすれば一般のツールで開けます。
- デザイナーの Open / Save / Run / Preview / Deploy は、どちらの形でも同じように使えます。
  フォルダーのプロジェクトを開いて Save As でプロジェクトファイルにする（またはその逆）と、画像などのファイルも一緒に移ります。
- ランタイムにも直接渡せます: `hml_runtime line1.hmlproj`
- **入るのはプロジェクトを構成するファイルだけです**（project.json、そこや画面から名前で参照されているファイル、`assets/` の中身）。
  記録されたログや、その PC だけの設定（`project.local.json`）は入りません。
- プロジェクトファイルは、開くときに作業用フォルダーへ展開されます（Windows: `%LOCALAPPDATA%\hml\work\<名前>-<識別子>`、
  Linux: `~/.cache/hml/work/...`）。Run したときのログや「device on this PC」などの PC ごとの設定はそこに置かれ、
  プロジェクトファイルには書き戻されません。画像を追加したときも、Save するまでプロジェクトファイルには入りません。
- デプロイしたときのターゲット上の名前は、ファイル名から拡張子を除いたものです（`Pump Station.hmlproj` → `projects/pump-station` の
  ように、使えない文字は `-` になります）。ターゲット上は今までどおりフォルダーの形で置かれます。

### ターゲットへのデプロイ

ツールバーの **Deploy** で、開いているプロジェクトを Raspberry Pi などのターゲットへ送ります。

方法は 2 つあり、既定は **Direct**（SSH なしで、ランタイムへ直接送る。下の「SSH なしでデプロイする」）です。**SSH** は、ランタイムがまだ
動いていないターゲットへの最初の配置や、ターゲットのローカル設定との差の確認、複数のプロジェクトの切り替えに使います（下の表）。
方法はプロジェクトごとに覚えます。

| 項目            | 内容                                                                                                   |
| --------------- | ------------------------------------------------------------------------------------------------------ |
| target (host)   | ターゲットの IP アドレスまたはホスト名                                                                 |
| user / port     | ログインするユーザー名と SSH のポート（既定 22）                                                       |
| private key     | SSH の秘密鍵ファイル。空なら既定の鍵（`~/.ssh/id_*`）                                                  |
| remote folder   | ターゲット上の配置先（既定 `hml` = ホームの `hml/`）                                                   |
| send runtime    | チェックすると、指定したターゲット用の `hml_runtime`（Linux 用のビルド）も送って入れ替える             |
| run on target   | このプロジェクトを、ターゲットが表示するプロジェクトにする（既定でオン。再起動後もそのまま）           |
| restart runtime | 配置後にターゲットのランタイムを再起動する（`SIGUSR2`）                                                |
| local settings  | チェックすると、ターゲットの画面で変更された設定（`project.local.json`）を削除する。毎回オフで始まる   |

ダイアログを開いたとき（接続先が入力済みの場合）と **Check** を押したときに、何も送らずにターゲットの状態を調べて表示します。

- **ターゲットで動いているプロジェクト**（このプロジェクトか、別のプロジェクトか、ランタイムが動いていないか）
- **ターゲットのローカル設定**: ターゲットのシステム設定画面で変更されたドライバー設定は `project.local.json` に保存され、
  デプロイしてもそちらが優先されます。該当する項目を「ターゲットでの値」と「このプロジェクトの値」を並べた表で表示します。
  プロジェクトの値に戻したいときは「local settings」にチェックを入れてデプロイします。
- **ファイルの差分**: 変更されたファイル、新しいファイル、ターゲットにだけ残っているファイルの一覧（ファイル単位）

デプロイが終わると、同じ内容を調べ直して表示します。

ターゲット上の配置は次のとおりです。

```
<remote folder>/hml_runtime
<remote folder>/projects/<プロジェクトのフォルダ名>/project.json, screens/, assets/ ...
<remote folder>/active_project      表示するプロジェクト（例: projects/myhmi/project.json）
```

**送るもの**: プロジェクトを構成するファイルだけです。`project.json`、そこや画面ファイルに名前が書かれているファイル
（画面、スクリプト、画像、スプラッシュ）、`assets/` フォルダーの中身。同じフォルダーにほかのファイルがあっても送りません。
プロジェクトは専用のフォルダーに保存してください（フォルダー名がターゲットでのプロジェクト名になります）。
ほかのファイルがあるフォルダーに保存しようとすると、デザイナーが新しいフォルダーを作るかどうか尋ねます。

**表示するプロジェクトの切り替え**: 「run on target」がオンなら、デプロイしたプロジェクトがターゲットの表示になります。
ターゲットの自動起動（systemd のユニットなど）はコマンドラインで 1 つのプロジェクトを指していますが、ランタイムは
自分の隣に `active_project` があればそちらを読み込みます。ユニットを書き換える必要はありません（管理者権限も不要）。
この動作は、実行ファイルの隣に `projects` フォルダーがある配置のときだけで、`--ignore-active` で無効にできます。
切り替えには、この機能を持つランタイムがターゲットで動いている必要があります（古い場合は「send runtime」で入れ替えてください）。

- PC 側は OS 付属の OpenSSH（`ssh` / `scp`）を使います。**鍵認証のみ**で、パスワードは聞きません。
  公開鍵は、ターゲットの画面（システム設定の「SSH の鍵」）を鍵管理モードにして private key の右の **Register…** を押すと登録できます
  （→「鍵の管理」）。手作業でターゲットの `~/.ssh/authorized_keys` に追加してもかまいません。
- 初めて接続するターゲットのホスト鍵は、自動的に `known_hosts` に登録されます。
- 「send runtime」で送ったランタイムは、何かを変える前にターゲットで 1 度起動してみます（`--help`）。別の種類の装置向けの
  ものなら、プロジェクトも含めて何も変わりません。入れ替え前のランタイムは同じ場所に `hml_runtime.prev` として残り、
  Raspberry Pi でサービスを使っているときは、新しいランタイムが 3 回起動できなければ自動でそれに戻ります（Direct と同じ）。
- ターゲットにだけあるファイル（`logs/`、システム設定画面が書く `project.local.json`）は残ります
  （`project.local.json` は「local settings」にチェックしたときだけ削除します）。
  PC 側の `logs/` と `project.local.json` は送りません。プロジェクトから削除したファイルは、ターゲットからは消えません。
- ランタイムが動いていなければ、ファイルの配置だけを行います（結果にその旨が表示されます）。
  ターゲットが別のプロジェクトを実行している場合も、結果に表示されます。
- 接続先の設定は、プロジェクトではなくデザイナーの設定ファイル（Windows: `%APPDATA%\hml_designer\settings.json`）に、
  プロジェクトごとに保存されます。

ウィンドウを開かずにコマンドラインからもデプロイできます。省略したオプションには、Deploy ダイアログで
そのプロジェクトに最後に使った値が使われます。

```
hml_designer --deploy projects\lcd35\project.json --host 192.168.0.8 --user pi ^
    [--port 22] [--key <秘密鍵>] [--remote-dir hml] [--runtime <Linux 用 hml_runtime>] [--no-restart] [--no-activate] [--clear-local]
```

`--check` を付けると何も送らず、ターゲットの状態（上の Check と同じ内容）を JSON で表示します。

#### SSH なしでデプロイする（Direct）

SSH サーバーのないターゲットにも、プロジェクトを送れます。ランタイム自身が専用のポート（既定 4856）で待ち受け、
デザイナーがプロジェクトファイルを暗号化した通信（TLS 1.2）で送ります。デプロイのダイアログの既定の方法です（接続 > 方法: Direct）。

1. ターゲットの画面で、システム設定の「保守」>「**デプロイ**」の「**プロジェクトを受け取る**」（Receive projects）をオンにします。既定はオフで、そのときポートは閉じています。
   **プロジェクトからオンにすることはできません**（装置の設定です）。ページに装置の指紋が表示されます。
2. デザイナーでターゲット（ホスト）を入れて **デプロイ** を押します。初回は、
   デザイナーがターゲットの指紋を表示します。ターゲットの画面と同じときだけ進めてください。
   以後は覚えていて、そのアドレスで別の装置が応えたらデプロイを止めます。
3. ターゲットが初めて見るデザイナーは、ターゲット側で承認が要ります。「**デザイナーを追加**」（Add a designer）がオンの間（5 分たつか、
   1 つ承認すると自動でオフ）にデプロイし、ターゲットに出た指紋がデザイナーの「このデザイナー」と同じなら「**承認**」（Accept）を押します。
   まだ 1 つもデザイナーを承認していない装置では、「プロジェクトを受け取る」をオンにしたときに「デザイナーを追加」も自動でオンになります。
   以後、このデザイナーは、ターゲットに人がいなくてもデプロイできます。
4. プロジェクトが、ターゲットで動いているものと違うことをできる場合（書き込む機器、
   送り先、ポート、自分で動くスクリプトが変わる）、
   ターゲットは先に操作者にたずねます（→「他人が作ったプロジェクト」）。デザイナーは、待っていることを表示します。
5. ターゲットは、USB メモリからの更新（→「USB メモリでの更新とバックアップ」）と同じ検査をして、動かしているプロジェクトと
   入れ替え、再起動します。ターゲットの `logs/` と `pki/` と `project.local.json` は残り、入れ替え前のプロジェクトは
   「前のプロジェクト」として残ります。
   ダイアログで **local settings** にチェックを入れると、SSH と同じく `project.local.json`（ターゲットで変えたドライバー、ユーザー、
   パスワードなど）も消します。「Ask before a project that can do more」がオンなら、ターゲットは必ず先に操作者にたずねます。
   0.3.1 より前のランタイムはこのチェックを無視して設定を残します（デザイナーがそう表示します）。

- どちらの側も、初回に自分で作る証明書（EC P-256、自己署名。誰も署名しません）
  の指紋（`SHA256:…`）で見分けます。相手がその秘密鍵を持っていることは TLS が確かめます。
  承認されていない相手には、装置のことを何も教えず、何も受け取りません。
- 接続は 1 つずつ別々に相手をします。何も言わない接続や、1 バイトずつ送ってくる接続は数秒で切り、デザイナーを待たせません。
  承認済みのデザイナーの相手をするのは一度に 1 つで、2 つ目にはすぐに「装置はほかのデザイナーとやり取りの最中」と答えます
  （少し待ってやり直します）。ターゲットが操作者の答えを待っている間にデザイナーが去ると、それに気づいて画面の問いを消します。
- **鍵の置き場所**（`~/.ssh` には置きません）:
  - ランタイム: `hml_runtime … --data-dir <フォルダー>` で指定した場所。なければ実行ファイルと同じ場所の `keys/`
    （`device.crt`、`device.key`、設定と承認したデザイナーの一覧 `deploy.json`。Windows では、ランタイムを動かしているユーザーだけが読み書きできます）
  - デザイナー: `hml_designer --data-dir <フォルダー>` で指定した場所。なければ PC のユーザーごとの設定フォルダー
    （Windows: `%APPDATA%\hml_designer\keys`。`designer.crt`、`designer.key`、`known_devices.json`）。デザイナーを別のフォルダーに
    入れ直しても、新しい版にしても、同じ身元のままです（もう一度承認する必要はありません）。0.3.1 までは実行ファイルの隣の `keys/`
    に置いていました。そこにあるものは、もう使いません。`known_devices.json` も（そこにだけあった装置は、もう一度確認します）、`designer.crt` / `designer.key` も使いません（誰かが置いた鍵が、このデザイナーの身元になってしまうためです。使わないことは、デプロイの画面とログに出ます）。0.3.1 までの身元を使い続けるには、デザイナーを閉じて、2 つのファイルを設定フォルダーへ自分でコピーしてください。

  秘密鍵は暗号化していません。これらのファイルを読める人は、その側になりすませます。`device.*` や `designer.*` を消すと
  新しい身元になり、相手側でもう一度承認が要ります。
  鍵を守っているのは、ファイルの権限だけです（持ち主だけが読める。Linux では `0600`、Windows では動かしているユーザー）。Raspberry Pi から
  SD カードを抜けば読めます。装置の鍵は、暗号化した遠隔表示（VNC）の証明書も兼ねています。
  装置は開けられない場所に置き、人に譲る装置や PC の鍵は消してください。鍵の暗号化は #629 で検討しています。
- プロジェクトは必ずターゲットが動かすものになります。
- **ランタイム本体の入れ替え**（「ランタイムも送る」。コマンドラインでは `--runtime <ファイル>`）は、
  届いたときにターゲットの画面に出ます（送り元、大きさ）。操作者が **入れ替え** を押すと入れ替わり、**拒否**
  なら何も変わりません。届いたものは、押されるまで一度も起動しません。送るファイルは、ターゲット用のリリースパッケージ（Raspberry Pi
  なら `linux-aarch64.tar.gz`）の `hml_runtime` で、デザイナーと同じ版のものです。
  人のいない装置を遠隔で更新するときは、デザイナーごとに「いつでも入れ替えてよい」と許可できます。**システム設定の「デプロイ」**
  を下へスクロールしてデザイナーの一覧から**そのデザイナーの行を押して選び**、画面下の
  **ランタイム**（選ぶ前に押すと、先に行を選ぶよう案内します）を押して **許可** を押します（もう一度「ランタイム」を押すと、
  すぐに取り消します）。プロジェクトからは許可できません。プログラムを入れ替えられる人は、装置の上で何でもできます。
  装置と同じくらい信頼できる PC にだけ許可してください。SSH でのデプロイは、SSH の鍵で決まります。
  - ターゲットは、届いたものをチェックサムと比べ、1 度起動してみてから（`--help`）入れ替えます。別の種類の装置向けの
    ランタイムや壊れたものでは、何も変わりません。入れ替え前のランタイムは、同じ場所に `hml_runtime.prev` として残ります。
    Raspberry Pi でサービス（`tools/rpi/install_service.sh`）を使っているときは、新しいランタイムが最初の 1 分の
    あいだに 3 回起動できなければ、自動でそれに戻ります。それ以外では、戻すときは手で名前を変えます。
  - ランタイムとプロジェクトは 1 つの接続で、ランタイムを先に送ります。ターゲットの再起動は最後に 1 回です。ランタイムが
    断られたら、プロジェクトも送りません。
  - ランタイムには署名がありません。ターゲットは、正規のビルドかどうかを見分けられません。現場の装置向けに、これから入れる予定です。
- プロジェクトは 512 MB まで。同時に 1 つのデザイナー。接続、デザイナーの承認と削除、
  プロジェクトの入れ替えは、ログと操作ログ（`deploy`）に残ります。これらと、
  SSH の鍵、遠隔表示、ユーザーの変更は、プロジェクトの操作ログの設定に関係なく、装置自身の鍵のフォルダーの
  `security.log` にも残ります（タブ区切り。1 MB を超えると `security.log.1` に移します）。同じ行の繰り返しは数え、プロジェクトが起こす拒否は 1 時間に 10 行、30 日で 100 行までです（再起動をまたいで数えます。履歴を押し出せません）。
- コマンドラインから: `hml_designer --deploy <project.json> --direct --host <ターゲット> [--direct-port 4856] [--data-dir <フォルダー>]`。
  初めてのターゲットは指紋を表示するだけです。ターゲットの画面と同じことを確かめてから `--trust <その指紋>` を付けてもう一度実行します。
  `--check` を付けると何も送らず、2 つの指紋と、前に確認したターゲットかどうかを表示します。
- 確認したのは、テスト（1 つのプロセスの中のデザイナーと装置、悪意ある送り手）、Windows で両方を 1 台の PC に置いた手動の確認、
  SSH サーバーを止めた Raspberry Pi 4（480x320、fbdev。22 番ポートは接続を拒否）の実機です。実機では、Windows の PC から送った
  プロジェクトを Pi のタッチ画面で承認し（Add a designer、Accept）、入れ替わって、ランタイムがそのプロジェクトで再起動しました。
  ランタイムの入れ替えも同じ Pi で確かめました。許可がなければ断られ、Pi のタッチ画面で Runtime を押して許可したあとは、
  ランタイムとプロジェクトが 1 回の再起動で入れ替わり、前のランタイムは `hml_runtime.prev` に残りました。

- **よく使うボタン**: 部品一覧のいちばん上に、動作を設定済みのボタンがあります（画面へ移動、戻る、システム設定を開く、
  ログイン / ログアウト）。中身はふつうのボタンにイベントを入れたものなので、「イベントと動作」で変えられます。
  「数値表示」の隣の「数値入力」は、「入力可」にした数値表示です。設定値の入力に使います。キャンバスでは、入力を
  受け付ける欄の左端に小さなペンが付きます（実機では表示と同じ見た目です）。
- **部品が何をするかが先**: プロパティでは、「タグとの連動」と「イベントと動作」が、部品の設定のすぐ下にあります。
  イベントは 1 つのまとまり、その動作は 1 つ 1 枚のカードで、動作の種類が幅いっぱいに、設定が 1 項目 1 行で並びます。
  イベントを足すと、すぐに「何をするか」の一覧が開きます。
- **空の欄には既定値が出ます**（30 日、5 回 など。灰色の文字）。設定の項目名は途中で切れません。
- **表示言語**: ツールバーの選択欄で日本語 / English を切り替えられます（初回は OS の言語）。日本語では、プロパティが
  「背景色」「文字色」のような名前で表示され、マウスを乗せると JSON のキー名（`bg_color` など）が出ます。保存される JSON は変わりません。
- **編集はすぐキャンバスに反映されます**: 色の選択中や数値やテキストの入力中も、確定を待たずにキャンバスが変わります（取り消しは 1 回分）。
- **よく使うスタイルは最初から並んでいます**（背景色、文字色、文字サイズ、角の丸み、枠線、余白）。空欄はテーマの既定値です。
- **画面のプリセット**: Project タブの「画面のプリセット」で、表示器を選ぶと画面サイズとタッチ補正がまとめて入ります
  （3.5 インチ LCD + ADS7846 など）。タッチ補正は「タッチパネル」の欄で 4 つの値として個別に直せます。
- キーボード: Ctrl+S 保存、Ctrl+Z / Ctrl+Y 取り消し / やり直し、Ctrl+D 複製、Delete 削除、Esc 選択解除。ダイアログ（確認や設定の箱）が開いている間、キーボードはその中だけで働きます。Tab は中を一巡し、Enter は強調されたボタンを押し（赤いボタンと、デプロイや置換や変換は押しません）、Esc はそのダイアログのキャンセルで、うしろのショートカットは動きません。2 つ目のダイアログは 1 つ目の上に重なって待ちます。保存、実行、プレビュー、デプロイ、新規、開く、ウィンドウの閉じるボタンは、欄に入力している途中の内容を先に取り込みます。
- **拡大縮小**: キャンバスの上で Ctrl + マウスホイールを回すと、マウスの位置を中心にキャンバスが拡大縮小します（キャンバスの外では今までどおりウィンドウ全体）。
  「全体表示」は、画面と、画面の外にはみ出した部品まで収めます。画面はビューの中央に置かれます。画面の編集中は、キーボードの
  Ctrl + / Ctrl - / Ctrl 0（全体表示）でも同じことができます。+ / - は 50、75、100、125 % … の段で、選んだ部品を中心に変わります。% をクリックすると 100 % です。
- **画面の縮小図**: 画面一覧に、各画面の小さな絵が出ます（一覧の上で消すこともできます）。
- **画面遷移の地図**: 画面一覧の「画面遷移の地図」で、画面と、画面を移るボタン（`goto`。`popup` は点線）のつながりを開始画面から順に描きます。
  テンプレートのボタンは、それを使う全画面のボタンとして数えます。どのボタンからも行けない画面や、無い画面へ行くボタンも出ます。
  画面を押すとその画面が開き、一覧の行を押すとそのボタンが選ばれます。
- **値を試す**: ツールバーの「値を試す」で、画面が連動しているタグの一覧が出ます。値を入れると、キャンバスの表示と非表示、`map` による色、
  `map` / `format` による文字と数値、バーやメーター、ランプ、操作可否がその値で描かれます。値は保存されません。
  色の連動は、タグの初期値でも描くようになりました。
- **使いやすさの点検**（#368）: ツールバーの「使いやすさの点検」で、保存したプロジェクトをランタイムが点検し（`--check --usability`: 押しにくい・
  見にくい）、見つけた部品ごとにキャンバスへ印を付けます。橙の点線の枠と番号で、理由はマウスを重ねると出ます。近すぎる相手の部品へは線を引きます。
  問題の一覧に「使いやすさ」のまとまりが増え、押すとその部品へ移ります。保存のたびに点検し直します。保存していない変更があるあいだは、
  印を薄く描き、ボタンに「古い結果」と出ます。オンかオフかは、プロジェクトごとにこの PC が覚えます。
- **まとめて変更**: 部品を複数選ぶと、プロパティ欄に共通の項目（大きさ、状態、アクセス制限、スタイル。同じ種類なら部品の設定も）が出て、
  変えると全部に入ります（元に戻すは 1 回）。部品ごとに値が違う欄は「部品ごとに違う」と出ます。
- **グリッド**: ツールバーでグリッド（5〜20 px）を選ぶとキャンバスに方眼が出て、動かす部品、大きさを変える部品、置く部品が方眼に吸着します
  （Alt を押すと吸着しません）。近くの部品の端への吸着が優先です。設定はプロジェクトではなく PC に残ります。
- **表を表計算ソフトとやり取り**: 行のある表（ドライバーの対応表、アラーム、シミュレーションの項目など）には「取り込み / 書き出し …」があり、
  行を Excel にコピーしたり、Excel から貼り付けたりできます（タブかカンマ区切り。1 行目に列の名前を書けば順番を変えられます）。貼り付けた行が
  表に置き換わり、プロジェクトにまだ無いタグはまとめて作れます（種類は `dtype` から）。
- **PLC のファイルからタグ**: タグ >「PLC のファイルから …」で、PLC のソフトが書き出したファイルを読み、タグとドライバーの割り付けの
  行を一度に作ります。何百ものアドレスを手で打たなくて済みます:

  | 書き出し | PLC | ドライバー |
  | --- | --- | --- |
  | L5X（Studio 5000） | Rockwell Logix | `enip`: コントローラーとプログラムのタグ、ユーザー定義型のメンバー、TIMER / COUNTER、配列の要素 |
  | PLC タグテーブル（TIA Portal。Openness の XML か、表をコピーした文字） | Siemens S7-1200 / 1500 | `s7`: I、Q、M のタグ |
  | グローバルラベルかデバイスコメント（GX Works2 / 3。CSV か TSV） | 三菱 MELSEC | `slmp`: デバイスのあるラベル、配列、文字列 |
  | PLCopen XML | CODESYS など | `opcua_client`: グローバル変数リストとプログラムの変数、構造体のメンバー、列挙型、配列の要素 |

  何かを変える前に、すべてのタグを一覧で出します。取り込むものを選び（数千あれば絞り込みで）、ドライバーを選びます（新しく作ることも）。
  読めないものは理由と一緒に一覧に残ります（ドライバーが読めない型、External Access が None、デバイスのないラベル、
  TIA のデータブロック、PLCopen のファンクションブロックのインスタンス）。PLCopen では OPC UA のノード ID を
  `ns=4;s=|var|CODESYS Control Win V3 x64.Application.{path}` の形から作ります（`{path}` = `GVL.変数`、`{name}` = `変数`）。
  デバイスの名前は自分のものに直してください。CODESYS が公開するのはシンボル設定に入れた変数だけです。
  名前はタグに使える形にします（`Program:Main.Count` → `Main_Count`、`Values[3]` → `Values_3`）。ほかのドライバーが使っている名前には `_2` が付きます。
  行は読むだけ（`ro`）で作ります（チェックを外せば別）。もう一度取り込むとアドレスが更新されます。Ctrl+Z で全部元に戻ります。
- **デプロイの前に変更を見る**: デプロイのダイアログの **変更を見る …**（⋯ > **版を比べる** からも）で、
  保存した今のプロジェクトを前の版と比べます。比べる相手は、**装置で今動いている版**（装置から取り出します。
  Direct では、装置が承認したデザイナーに 0.8 以降のランタイムが渡します。SSH では、
  装置でログと装置の設定を除いてまとめて受け取ります）、前の Git のコミット、または別のプロジェクトファイルです。
  変わった画面は前と後を並べ（どちらも `hml_runtime --check --render` で、`--time` で時計を止めて描きます）、
  違う所を赤い枠で囲みます。画面の JSON、そのテンプレート、すべての見た目に効く設定（テーマ、多言語テキスト、
  タグの初期値、フォント、画面の大きさ）のどれかが違えば「変わった」とします。タグ、アラーム、
  ドライバー（設定と割り付けの行）、スクリプト、ユーザー（PIN は出しません）などの変更は一覧で出します。
  **記録を保存 …** で、両方を日時、送り先、「承認した人」の欄と一緒に 1 つの HTML にします（何を送ったかの記録）。
- **パネルへの出し入れ**: 部品の中心をパネルの上に持っていって離すとパネルの中に入り、外へ出して離すと画面に戻ります。見た目の位置は
  そのままで、元に戻す 1 回で全部戻ります。ドラッグ中は入る先のパネルが光ります。Alt + ドラッグは動かすだけです。Alt + クリックで、そこで選んでいる部品の下の部品を選べます。
- **キャンバス上で文字を編集**: ラベル、ボタン、チェックボックスをダブルクリックすると、その場で文字を書き換えられます。Enter で確定
  （Shift + Enter で改行）、Esc で取り消し、ほかを押しても確定です。元に戻すは 1 回分です。
  文字が多言語テキストの `"@id"` なら、キャンバスに表示中の言語の訳を書き換えます。部品は `"@id"` のままです（ID はプロパティの「テキスト」欄で変えます）。
- **左右のパネル**は、境界をドラッグして幅を変えられます（このパソコンに記憶。境界をダブルクリックで元の幅）。「全体表示」の倍率のときは、
  パネルやウィンドウの大きさが変わると画面が収め直されます。狭いウィンドウでは、パネルが細くなり、ツールバーは 1 段のまま
  （「別名で保存」は … のメニューへ）です。
- 部品一覧から足した部品は、今見えている範囲の中央に置かれます（続けて足すと少しずつ右下にずれます）。選んだ部品には、四隅と四辺に
  大きさを変える取っ手が出ます（配置基準を決めた部品は右と下だけ）。取っ手は倍率にかかわらず同じ大きさです。
- 選んだ `line` と多角形の `shape` には、点ごとに丸い取っ手も出ます。ドラッグすると点が動きます（グリッドを出していればグリッドに合わせます。Alt を押すと自由に動きます）。
  辺を Ctrl+クリックするとそこに点が増え、点を Ctrl+クリックするとその点が消えます。右クリックのメニューの「頂点の追加」「頂点の削除」でも同じことができます
  （線は 2 点、多角形は 3 点より減らせません）。部品の上か左へはみ出させた点は部品ごと動かし（ほかの点の画面上の位置は変わりません）、
  決めてある `w` / `h` の外へ出した点は部品を大きくします。ドラッグ、追加、削除は、それぞれ 1 回で元に戻せます。
- **クリックで線や多角形を引く**: 部品一覧の「線」か「多角形」をクリックし、キャンバスを点ごとにクリックします（グリッドに合わせます。Alt で自由）。
  ダブルクリックか Enter で終わり、多角形は最初の角をクリックしても終わります。Backspace で最後の点を戻し、Esc でやめます。
  「線」をキャンバスへドラッグしたときは、これまでどおり決まった形の線が置かれます。
- 画面 JSON のコメントは読み込めますが、保存時には整形された JSON（コメントなし）になります。
- **保存の途中でファイルが切れることはありません**: どのファイルも、古いファイルの隣に書いてから 1 回の操作で置き換えるので、保存中にクラッシュや停電があっても、
  ファイルは欠けません。1 回の保存のファイルはひとまとまりです。途中で止まった保存を見つけたデザイナーは、書き込みが終わっていれば保存を完了し、
  終わっていなければ取り消し（ファイルは保存の前のまま）、プロジェクトを開いたときにそう伝えます。内容が変わらないファイルには触りません。改行
  （CR LF）と UTF-8 の BOM は元のままです。プロジェクトのフォルダーの `<ファイル>.hmlsave` と `.hmlsave` は、途中で止まった保存が残したものです。
- **保存していない作業は控えに取ります**: 変更の約 1 秒後に、休まず作業している間も 3 秒ごとに控えを書きます。欄に入力している途中の内容
  （Lua のコード、テキスト）も、欄を離れる前から控えに入ります。クラッシュのあとでプロジェクトを開くと、プロジェクトのファイルと時刻を示して控えを出します。
  Esc を押すと、控えは次回のために残ります。控えを取ったときのものではないファイル（そのあとに保存し直された、フォルダーに別のプロジェクトがある）に
  控えを重ねることはなく、新しいプロジェクトとして開けます。控えは `%APPDATA%/hml_designer/recovery`（Linux: `~/.config/hml_designer/recovery`）にあります。まだファイルのないプロジェクトのウィンドウと、同じプロジェクトの 2 つ目のウィンドウは、それぞれ自分の控えを持ちます。開いているどのデザイナーも使っていない控え（あとで移動されたか、名前を変えられたか、削除されたプロジェクトのもの、一度も保存しなかったもの）は起動時に一覧で示し、新しいプロジェクトとして開くか、削除できます。「変更を捨てる」（新規、開く）は、次のプロジェクトが開いたときに捨てます。その前には捨てません。
- 空、存在しない、または JSON として読めない画面ファイルは、空の画面として開きます。デザイナーはそう伝え、問題一覧に出し、保存するときはそのファイルを
  上書きする前に確認します。保存の前にはファイルも確かめます。デザイナーが読み込んだあとにほかのプログラムが変更したファイルは、確認なしには
  上書きしません。同じプロジェクトを 2 つ目のデザイナーで開くと、二重に開いていることを伝えます。保存で書き込めなかったときは、消えないダイアログで「もう一度保存する」とともに伝えます。ほかのプログラムがファイルを使っていて一部だけ書けたときも、何も失われず、次の保存で完了します。プロジェクトは名前のあるフォルダーです。ドライブの直下には保存しません。
- project.json の `"screens"` に直接書いた画面も、ほかの画面と同じように編集でき、保存すると元の場所に戻ります。デザイナーが知らないキーや要素は
  そのまま残します。
- `hml_runtime.exe` は `hml_designer.exe` と同じフォルダから探します。
- ページ本体は `tools/designer/renderer/`（`index.html`, `js/*.js`）で、ビルド時に `bin/designer/` へコピーされます。
  ランタイムが対応するウィジェットとプロパティの一覧は `js/schema.js` にまとまっているので、ランタイムに
  機能を足したらここに 1 行追加すれば GUI に現れます。
- Linux でもビルドできます（`-DHML_DESIGNER=ON`、`libwebkit2gtk-4.1-dev` が必要）。Raspberry Pi 上で使う想定ではありません。

## AI に画面を作ってもらう（Skill）

「こんな感じで画面を作って」と AI に頼めるように、HML の画面の書き方をまとめた **Skill**（AI 向けの手引き）が
`tools/skill/hml-screens/` にあります。要るのはデザイナー一式（`hml_designer` と、同じフォルダーの `hml_runtime`）と、
PC のファイルを読み書きできる AI（Claude Code、Claude のデスクトップアプリなど）だけです。ビルド環境は要りません。

| ファイル                              | 内容                                                                                   |
| ------------------------------------- | -------------------------------------------------------------------------------------- |
| `SKILL.md`                            | 手順（プロジェクトを読む → 画面を書く → ランタイムで描いて確かめる → 報告）、レイアウトとタッチと色と文字の決まり、してはいけないこと |
| `reference/widgets.md`                | 部品、プロパティ、スタイル、動作の一覧。デザイナーの `schema.js` から生成（`node tools/skill/gen_reference.js`） |
| `reference/binding-and-actions.md`    | `bind`、動作、ポップアップ、多言語、アラームやトレンドやメーターや表やログ表示などの部品の使い方、画面の外の機能を画面から使う方法 |
| `reference/project-features.md`       | 画面の外の機能の設定キー: テンプレート画面、スケジュール、音、機器間のデータ転送、メール、ログの送信 |
| `reference/whole-hmi.md`              | HMI 一式（機械、ライン、仕様書から）: することの一覧（設備、操作、アラーム、画面）を書き、ファイルを書く前にユーザーが確かめ、最後に `--check` とシナリオ（`--test`）で一行ずつ確かめる |
| `examples/`                           | そのまま動く見本のプロジェクト（概要画面と確認のポップアップ）                          |

使い方:

1. デザイナーでプロジェクトを開き、ツールバーの **AI** を押す。
2. 出てきた文を「コピー」して AI に渡し、最後の行に作りたい画面を書く。文には、デザイナーに付いている Skill
   （`<デザイナーのフォルダー>/skills/hml-screens/SKILL.md`）、プロジェクトのフォルダー、ランタイムの場所が入っています。
3. AI がファイルを変えると、**開いているデザイナーが自動で読み直します**。見た目と問題一覧を確かめる。

- Skill はデザイナーと一緒に配られるので、デザイナーと同じ版です。Claude Code に常に入れておきたいときは、同じダイアログの
  「Claude Code に Skill を入れる」（`~/.claude/skills/hml-screens` にコピー）を使います。Claude のアプリには、
  「Skill のフォルダーを開く」で出るフォルダーを zip にして、設定の Skill の追加から入れられます。
- プロジェクトファイル（`.hmlproj`）のときは、AI は作業用フォルダー（ダイアログに出る場所）で作業します。終わったら
  デザイナーで「保存」を押すと、AI の変更がファイルに入ります。
- デザイナーは、ウィンドウに戻ったときと数秒ごとに、project.json と画面のファイルが外で変わっていないかを見ます。
  変わっていたら読み直し（表示中の画面はそのまま）、デザイナー側に保存していない変更があるときは、どちらを残すかを聞きます。
  テキストエディターで直接書き換えたときも同じです。

- **機能を足すたびに Skill も足しています**（新しい部品は `schema.js` から一覧が生成され、使い方は手で書きます）。
  実際に使えるかは、デモの「生産」「記録」「予定」の 3 画面と、スケジュール、音、データ転送、メール、ログ送信の設定を、
  **Skill のフォルダーとデモのプロジェクトだけを渡した AI**（README とソースは見せない）に作らせて確かめました（2026-11）。
  結果: `--check` が指摘したのは 3 件（どれもテンプレートの `${名前}` を色に使ったもの）で、ほかは Skill の記述だけで最初から通りました。
  そのとき AI が挙げた分かりにくい点（表の高さの目安、アラーム集計の最小の幅、ログ表示を 2 つ並べるときの置き方、メーターの `decimals`、
  テンプレートで今の画面のボタンを目立たせる方法、など）は Skill に反映してあります。
- **`projects/bottling`**（2026-11-29）は、Skill とランタイム（`--check` / `--render`）だけを渡した新しい AI が、客の言葉での依頼 1 つから
  作ったものです。3 分 24 秒、描いて直すのを 6 回。ファイルは誰も手直ししていません。依頼、各回の画像、AI のメモは
  `projects/bottling/renders`（`request.txt`、`log.txt`、`step_*.png`）にあります。README の冒頭の動画は、これらと、
  このプロジェクトを動かした録画から作りました。
  **確かめていないこと**: ほかの AI やほかのモデルでの結果、480x320 の画面、ドライバーの設定（Skill の対象外）。
- PC に入れた Skill（`~/.claude/skills/hml-screens`）は自動では新しくなりません。デザイナーを更新したら、AI のダイアログの
  「Claude Code に Skill を入れる」をもう一度押してください。
- AI は `hml_runtime --check --render ...`（上記「プロジェクトの検査」）で、間違いの一覧と画面の画像を得て確かめます。
  ウィンドウは出ず、機器にもつながらず、プロジェクトには何も書かれません。
- AI が変えるのは画面と、必要なら `tags` と `texts` です。`drivers`、`users`、装置の設定には触れません。
- 見た目（重なり、はみ出し）と意味（出すタグ、単位）は機械では確かめられません。AI は画像を見て直し、最後に人が
  デザイナーで確かめます。
- 見本と一覧が実装とずれないよう、テストが確かめています（見本のプロジェクトは `hml_tests` が読み込んで全画面を描き、
  一覧は `node --test` が `schema.js` と突き合わせます）。

## project.json

```json
{
  "title": "Pump Station",
  "display": { "width": 800, "height": 480, "zoom": 1.0 },
  "theme":   { "dark": true, "primary": "#1976d2", "secondary": "#ff9800", "font": 16 },
  "start_screen": "main",
  "tags": [
    { "name": "temp",  "type": "float", "init": 20.0 },
    { "name": "speed", "type": "int",   "init": 0, "min": 0, "max": 100 },
    { "name": "run",   "type": "bool",  "init": false },
    { "name": "state", "type": "string","init": "Idle" }
  ],
  "drivers": [ ... ],
  "screens": [ "screens/main.json", "screens/settings.json" ]
}
```

- `tags[].type`: `bool` / `int` / `float` / `string`。`min` / `max` を付けると、HMI 側からの書き込み（スライダー、アーク、`inc` / `dec`）が
  その範囲に丸められます。機器（Modbus）から読んだ値は丸めず、機器が持っている値をそのまま表示します。人や外部が指定した値は、丸めずに断って知らせます: 入力欄やシステム > タグで打った値、`set` の値（ボタン、ポップアップ、スケジュール。数値のタグへの `"1x"` のような文字列も）、範囲の外にあるリストの選択や日時、スキャナーの `tag` に入るコード、`--set`、MQTT のメッセージ、OPC UA クライアントの書き込み、レシピに打った値やその CSV ファイルの値、スクリプトが書く値（数値も。`tag.x = 120` を 100 として書かない）、転送が数値のタグへ書く文字列。スライダー、アーク、リストは、自分の範囲のほうが広いとき、タグに入った値を表示します。同じ書き手は、`int` のタグへの小数（`12.7` を 13 として書かない）と、数値でないものも断ります（確かめる場所は 1 つ）。**数値を文字にする形**はどこでも同じです（`format` のない画面、MQTT、転送が入れる文字列のタグ、ログ、CSV の書き出し、システムのページ）: `int` のタグは全部の桁の整数（`1000000`。`1e+06` ではない）、`float` は読み戻すと同じ数になるいちばん短い文字（`20.5`、`123456.7`、`1234567.891`）。0.000001 から 1e21 未満までは指数なしで全部書き、その外だけ指数つき（`1e+21`、`1e-07`）。画面では、format のない float は有効 15 桁で表示します（0.1 + 0.2 は `0.3`。送る値と記録する値は `0.30000000000000004`）。`int` のタグが正確に持てる整数は 2^53（9007199254740992）まで。PLC の 32 ビットの実数（REAL）は、それが表す数として受け取ります（`20.1`。`20.100000381469727` ではない）。
  範囲外の値を読んだときは、タグごとに 1 回、警告をログに出します。`string` のタグが持てるのは、誰が書いても 4096 バイト（UTF-8）までです。長い文字列は文字の境目で切ります（タグごとに 1 回、警告）。
- `screens` はファイルパス（project.json からの相対）か、画面オブジェクトを直接書けます。タグの `comment` は人のためのメモで、ランタイムは読みません（PLC のファイルから読み込んだタグには、PLC 側のコメントが入ります）。
- **1 つのタグは 1 つの機器だけにつなぎます。** タグを書くのは 1 つのドライバーの表の 1 か所だけです: 1 つの PLC ドライバー（Modbus、SLMP、FINS、S7、EtherNet/IP、OPC UA クライアント）の `map` の 1 行か、1 つの MQTT の `subscribe`。そのドライバーがタグの機器です: タグへの書き込みはそこへ行き（MQTT の `subscribe` は書き込みを受けません。書いた値は HMI に残ります）、機器がいない間は値を薄く表示します。2 つのドライバーから読む、読むドライバーと書くドライバーが別、MQTT で受けて PLC の `map` にもある、同じ表に 2 行ある、は `--check` の問題です（デザイナーの問題一覧にも出ます）。System > Driver でオンにできるので、オフのドライバーも数えます。PLC のタグを MQTT に出す（`publish`）ことと OPC UA サーバーは問題ありません: タグを外へ渡すだけです。ある機器の値を別の機器へ渡すには、それぞれに別のタグを付け、`transfers` かスクリプトで写します。
- **ほかのタグから計算するタグ（`from`）。** 機器のタグからスクリプトで計算する HMI のタグには、元のタグを書きます: `tag.flow_total = tag.flow * 60` なら
  `{ "name": "flow_total", "from": ["flow"] }`。元のタグと同じ扱いになり、どれかが灰色の間（通信断、値なし、古い値）は灰色になって、その間はアラームを確認しません
  （「監視できないアラーム」）。起動時も、元のタグの最初の値が来るまでアラームが待ちます。`a` が `b` から、`b` が `c` から、のようなつながりもたどります。`from` がないと、
  古い値から計算した値が明るいまま表示されていました。スクリプトが機器のタグで判断するだけのとき（`if tag.auto then tag.sp = 50 end`）は書きません。`--check` と
  デザイナーは、機器のタグを読んで HMI のタグに書くスクリプトがあると `from` を勧め、タグでない名前や輪になった `from` を知らせます。機器がまだ値をくれていないタグ
  （起動時の初期値）を読んだ回にスクリプトが書いたタグのアラームは、`from` がなくても、PLC のタグのアラームと同じく待ちます。機器の値だけを読んだ回が
  書き直すまで待ちます（0.16.0 までは、起動のたびに初期値からアラームが出ていました）。
  機器のタグにも `from` を書けます。別の PLC の値からスクリプトで計算する設定値なら `{ "name": "sp2", "from": ["temp1"] }`。このとき、元のタグのどれかが
  今の値でない間（通信断、まだ読んでいない、値なし、古い値）は、スクリプトの値を書きません。PLC は通信断のときと同じく前の値のままで、元のタグが
  今の値に戻ったあとの実行で書きます（0.16.0 までは、再接続の直後に古い値から計算した値を書いていました）。ログには 1 回だけ出ます。
- **値を残すタグ（`retain`）。** `{ "name": "sp", "retain": true }` と書くと、HMI のタグの値が再起動や停電のあとも残ります
  （画面で入れた設定値、HMI で数えるカウンター、最後に選んだ品種など）。値は project.json の隣の `logs/retain.json` に入ります。値が変わっているあいだは
  最短 5 秒おきに、ランタイムの終了時にも、ファイルを丸ごと書きます（停電では古いファイルか新しいファイルのどちらかが残ります）。配備しても消えません。
  次の起動では `init` の代わりにこの値から始めます。ただし、タグの型が変わったときと、値が今の `min` / `max` の外のときは `init` からです。装置のタグ
  （PLC の map、MQTT の `subscribe`）には使えません。値は装置が持つので、`--check` とデザイナーが指摘します。`--check` と `--test` はこのファイルを書きません。

### シミュレーション（`simulation`）

```json
"simulation": {
  "items": [
    { "tag": "temp", "mode": "sine", "min": 18, "max": 32, "period_ms": 12000 },
    {
      "tag": "level",
      "mode": "ramp",
      "min": 0,
      "max": 100,
      "period_ms": 20000
    },
    { "tag": "blink", "mode": "square", "period_ms": 1000 },
    {
      "tag": "alarm",
      "mode": "counter",
      "min": 0,
      "max": 2,
      "period_ms": 4000
    },
    { "tag": "noise", "mode": "random", "min": 0, "max": 10, "period_ms": 500 },
    {
      "tag": "state",
      "mode": "cycle",
      "values": ["Idle", "Run", "Alarm"],
      "period_ms": 3000
    }
  ]
}
```

`mode`: `sine` / `triangle` / `ramp` / `square` / `random` / `counter` / `cycle` / `follow`

| キー | 内容 |
| --- | --- |
| `when` | タグ（真のとき）、または `{ "tag": "mode", "eq": 2 }`（`eq ne gt lt ge le`）。偽の間、その項目は何も書きません（カウンターは数えるのを止めます） |
| `target`、`rate`、`idle` | `follow`: `target`（タグか数値）へ、1 秒あたり `rate`（既定 (max − min) / 5）で `min`..`max` の中を近づきます。`when` が偽の間は `idle`（既定 `min`）へ |
| `noise` | `sine` / `triangle` / `ramp` / `follow` の書く値に、± `noise` までの乱数を足します。止まっている（`when` が偽の）`follow` には足さず、`min`..`max` の外には出ません |

- `counter` は、始まったときのタグの値（`init`。`min`..`max` の中なら）から数え続けます。波形は位相 0 から始まります: `sine` は真ん中、`ramp` / `triangle` は `min`。

```json
{ "tag": "mixer_rpm", "mode": "follow", "target": "mixer_rpm_sp", "rate": 40, "when": "mixer_running", "idle": 0, "noise": 1.5, "min": 0, "max": 300 },
{ "tag": "production_count", "mode": "counter", "min": 0, "max": 999999, "period_ms": 3000, "when": "line_running" }
```

- デモや、機器なしで画面を試すための、ひとりでに動く値を、project.json の別の場所に書きます。ドライバー（PLC との接続）に触らずにデモを作ったり変えたりできます。
  `"enabled": false` で止まります。デザイナーでは Drivers タブの「Simulation」です。
- 種類 `sim` のドライバーに同じ `items` を書いたもの（前からのプロジェクト）も、この設定と並んでそのまま動きます。`--check` は項目をここへ移すよう助言し、デザイナーはそのプロジェクトを開いたときに移すかを尋ねます。
- タグ `sys.sim.active`: プロジェクトが値をシミュレーションしているとき（この設定か、有効な `sim` ドライバーがあるとき）1。本物の値と取り違えないよう、画面に出します:
  `{ "type": "label", "text": "SIMULATION", "bind": { "visible": "sys.sim.active" } }`。
- タグ `sys.log.error`: ログ（データ、アラーム、操作、システム）が書き込めない間 1 になります（ディスクが一杯、SD カードが
  読み取り専用になった、など）。どのファイルがなぜ書けないかは、システム設定の「情報」に出ます。画面に出したり、アラームにしたりできます。
- PLC がつながっていない間だけ動かすなら、項目に `"when": { "tag": "plc_online", "eq": false }`（ドライバーの `status_tag`）を付けます。

### ドライバー: modbus_tcp

```json
{
  "type": "modbus_tcp",
  "host": "192.168.0.10",
  "port": 502,
  "unit_id": 1,
  "poll_ms": 200,
  "timeout_ms": 1000,
  "status_tag": "plc_online", "write_ranges": ["holding:0-29", "coil:0-15"],
  "map": [
    { "tag": "speed", "area": "holding", "addr": 0 },
    {
      "tag": "temp",
      "area": "input",
      "addr": 10,
      "dtype": "s16",
      "scale": 0.1
    },
    {
      "tag": "flow",
      "area": "holding",
      "addr": 20,
      "dtype": "float",
      "swap_words": false
    },
    { "tag": "run", "area": "coil", "addr": 0 },
    { "tag": "fault", "area": "discrete", "addr": 3 },
    { "tag": "cmd", "area": "holding", "addr": 5, "access": "wo" }
  ]
}
```

| キー               | 値                                                                                             |
| ------------------ | ---------------------------------------------------------------------------------------------- |
| `area`             | `coil` (FC1/5), `discrete` (FC2), `holding` (FC3/6/16), `input` (FC4)                          |
| `dtype`            | `uint16` (既定), `int16`, `uint32`, `int32`, `float`（短い名前 `u16` `s16` `u32` `s32` も可）。32bit 型は 2 レジスタで、上位ワードが先。行に `"swap_words": true` と書くと、その行のワード順を反転します。32 ビットの値がすべて逆順の機器では、ドライバーの設定に `"default_swap_words": true` と書きます。`swap_words` を書いていない行の既定になります（行に書いた `swap_words` は `true` でも `false` でも、そちらが優先）。ドライバーの設定の `"swap_words"` は使われません（これまでも使われていませんでした。0.9.1 のデザイナーが出していた項目です）。ランタイムのログと `--check` が知らせます。削除してください。何も変わりません（デザイナーでは「外す」。「default_swap_words として使う」は、値がずっと間違っていた機器のためのもので、先に確認します）。16 ビットの行にワード順はありません |
| `scale` / `offset` | タグ値 = 生値 × scale + offset。書き込み時は逆変換                                             |
| `access`           | `rw` (coil/holding の既定), `ro`, `wo`。大文字でもよい（`RW` は `rw`）。ほかの値（`r0`、`read`）は `ro` になり、`--check` が知らせる                                                         |
| `status_tag`       | 接続状態を書き込む bool タグ（任意）: 接続した時ではなく、その接続で PLC を読み終えてから 1 - どの PLC ドライバーでも、再接続のあとも同じです（「PLC OK」のランプが前の値のまま点くことはありません）。通信が切れると 0 |
| `heartbeat_tag` / `heartbeat_ms` | HMI が数え上げて書き、PLC が見張る数: [ハートビート](#ハートビート)（PLC のドライバーすべて） |
| `write_ranges` | 書き込みを許すレジスタとコイル: `["holding:100-199", "coil:0-15"]`。省略すると、割り付けにあるコイルと保持レジスタのすべてに書けます（`--check` とデザイナーがそう知らせます。デザイナーの問題の一覧には、割り付けが書き込む範囲から作るボタンがあります）。正しい範囲が 1 つもないリストでは何も書けません。Addresses ページにも効きます |
| `timeout_ms` | 応答を待つ時間（既定 1000）。接続を待つ時間の上限にもなります（最低 1 秒、Windows では 2.5 秒）。FINS、SLMP、S7、EtherNet/IP も同じ |
| `reconnect_ms` | つなぎ直すまでの最初の待ち（既定 500、100 .. 30000）。失敗が続くと倍々に延び、上限は 5 秒。接続して PLC を読み終えたときに、この値へ戻る（TCP がつながっただけでは戻らない）。ゲートウェイの先に複数ユニット: 読み出しに応答しなかったユニットを周期の読み出しで聞かない時間も、この値から（同じく倍々。後述のシリアル回線のユニットを参照） |
| `send_wait_ms` | 答えを受けてから次の要求を送るまでの待ち（既定 0 = 待たない、0 .. 1000。#579）。答えた直後の要求を取りこぼす機器、ゲートウェイ、RS-485 の変換器のため。1 周は、要求 1 つにつきこの時間だけ長くなります |
| `read_max` | 1 回の読み出しで求めるレジスタの数の上限（既定 1 = これまでどおり 1 行に 1 要求、1 .. 125）。2 以上にすると、同じユニット・同じ種類でアドレスが続く（または重なる）行を 1 回の要求で読む（コイルと入力リレーはレジスタ 1 つあたり 16 点、最大 2000 点）。間のあいたアドレスは読まない。要求の数が減り、行の多い 1 周が短くなる。長い要求を断る（例外 1 / 2 / 3）、答えない、接続を切る、短く答えるユニットは、1 行ずつの読み出しに戻り、システムログにそう出る。いなくなった（ケーブル、再起動）ユニットは、答えるようになるとまたまとめて読む |

- 読み出しはワーカースレッドで周期実行。UI からの書き込みはキューに積まれ、同じスレッドが送信します（読み出しの周期の合間でもすぐに）。
- 例外応答はその行だけを断ったものとして扱います（薄く表示し、ログに 1 回。接続はそのまま）。ゲートウェイの例外 0x0A / 0x0B（その先のユニットが応答しない）はそのユニットのものです: 下のシリアル回線のユニットを見てください。ドライバーが送っていないトランザクション ID の応答や別のファンクションへの応答、長さの合わないフレームや途中で切れたフレーム、要求より短い読み出しの応答は接続を切ります: ログに 1 行出して、接続し直します。`timeout_ms` 以内に応答がないとき: ユニットが 1 台（IP で直接つなぐ機器）なら同じです。ゲートウェイの先に複数のユニットがあるときはそのユニットのものとして扱い（下のシリアル回線と同じ）、どのユニットも応答しないときだけ接続し直します。`timeout_ms` を過ぎてから届いた応答は、あきらめた要求のトランザクション ID を持っています: その応答は捨て（時間切れになった直近 16 個の要求の ID を、接続し直すまで覚えておきます）、いま送っている要求の応答を待ち続けます。
- **PLC のタグは PLC から読んだ値だけを表示します**（すべての PLC ドライバー: Modbus、SLMP、FINS、S7、EtherNet/IP、OPC UA クライアント）。書き込み（ボタン、ウィジェット、スクリプト、レシピ、機器間転送、System > Tags、`--set`、MQTT のコマンド、OPC UA サーバーのクライアント）は PLC に送り、タグは次の読み出しで変わります。画面、アラーム、データログ、スクリプトが見るのは読んだ値だけです（スクリプトは同じ実行の中で自分が書いた値を読み返します:「スクリプト (Lua)」）。人が動かしたウィジェット（スイッチ、チェックボックス、スライダー、アーク、リスト、入力欄）は、結果が分かるまで動かした値を見せ、そのあとタグの値に戻ります: 次の読み出しで。書き込みが断られた、応答がない、捨てられたときはすぐに。PLC が断った値や変えなかった値が画面に残ることはありません。指で押さえているスライダーやアークは、その間の読み出しで動きません。`inc` / `dec` / `toggle` は先に PLC を読みます（「アクション」の「inc / dec / toggle」）: 素早く 3 回押すと 3 増えます。操作ログには書いた値を記録します。PLC が読み返さないタグ（`"access": "wo"`）と HMI のタグは、書いた値を表示します。（0.11.0 までは書いた値をすぐに表示していました。）
- **接続がない間の書き込みは送りません**（Modbus、SLMP、FINS、S7、EtherNet/IP。OPC UA クライアントや機器間転送と同じ）。機器が戻ったときに
  遅れて送ると、数秒後のボタン押下や古い設定値が順に届いてしまうためです。ログに一度だけ出し、画面にもタグの名前を出します（[印](#機器に届かなかった書き込み)）。値は次の読み出しで機器の値に戻ります。
  ボタンの `on_release` が書く値も例外ではありません（[そちらを見てください](#押している間だけ-on-にする指令寸動インチング)）。アドレスの型に収まらない値（u16 に 70000、符号なしのワードに負の数、S7 の INT に 40000、BYTE に 300 など。`scale` のあとの値で判定）は、どのドライバーでも書きません。アドレスより長い文字列も、BCD に収まらない数（FINS の `bcd16` / `bcd32`）も書きません: タグが変わる前に、送るときと同じ確かめでドライバーに聞きます（タグは値を変えません）。理由はログに出し、印にタグの名前を出します（「アドレスに収まりません」）。（0.10.0 までは次に読むまで値を見せ、EtherNet/IP と OPC UA クライアントは「機器が断りました」と言っていました。） Modbus は、map の行ごとに 1 回ずつ要求して読みます（32 ビットの値はレジスタ 2 個を 1 回で）。機器に要求するのは、map に書かれたアドレスだけです。読み取りの 1 巡が `poll_ms` より長くかかるときは、数値つきで 1 回ログに出します。
- 起動時にタグの初期値を PLC に書き込むことはありません（PLC 側の値が優先されます）。機器を最初に読み終えるまでの書き込み（`startup` スクリプト、`--set`、遅れて実行するスケジュール）も送りません。タグは値を変えず、ログに出します。再接続のたびに同じです（[再接続は起動直後と同じ](#押している間だけ-on-にする指令寸動インチング)）: 新しい接続で機器を読み直すまで何も書きません。その後の HMI 側の書き込みは、タグがすでにその値でも送ります（PLC のプログラムがクリアするビットへの `set` 1 など）。
- 切断時は指数バックオフ（`reconnect_ms`、既定 0.5 秒 → 5 秒）で再接続します。

### ドライバー: modbus_rtu / modbus_ascii（シリアル）

シリアルポート（RS-232 / RS-485、USB シリアル変換を含む）で Modbus RTU または Modbus ASCII のクライアント（マスター）として
通信します。`map` の書き方やデータ型は `modbus_tcp` と同じです。

```json
{
  "type": "modbus_rtu",
  "device": "/dev/ttyUSB0",
  "baud": 9600, "data_bits": 8, "parity": "none", "stop_bits": 1,
  "unit_id": 1, "poll_ms": 200, "timeout_ms": 500,
  "status_tag": "plc_online", "write_ranges": ["holding:0-9"],
  "map": [
    { "tag": "speed", "area": "holding", "addr": 0 },
    { "tag": "temp2", "area": "input",   "addr": 10, "dtype": "s16", "scale": 0.1, "unit_id": 2 }
  ]
}
```

| キー                    | 既定値                                  | 内容                                                                    |
| ----------------------- | --------------------------------------- | ----------------------------------------------------------------------- |
| `device`                |                                         | シリアルポート。Linux は `/dev/ttyUSB0` など、Windows は `COM4` など    |
| `baud`                  | `9600`                                  | 1200 / 2400 / 4800 / 9600 / 19200 / 38400 / 57600 / 115200 / 230400     |
| `data_bits`             | RTU `8`、ASCII `7`                      | RTU は 8 のみ                                                           |
| `parity`                | RTU `none`、ASCII `even`                | `none` / `even` / `odd`                                                 |
| `stop_bits`             | `1`                                     | `1` / `2`                                                               |
| `unit_id`               | `1`                                     | 相手のユニット（スレーブ）番号。シリアルでは `0` ～ `247`。`map` の行ごとに `unit_id` で上書きできる（Modbus TCP は `0` ～ `255`。`255` は IP アドレスだけで指定する機器でよく使う番号）。範囲外の番号を範囲内に直して使うことはしません（別のユニットの番号になるため）。そのドライバーは起動せず、通信が切れたものとして表示します（理由はログに出ます。`--check` は事前に知らせます） |
| `timeout_ms` | `500` | 応答を待つ時間。ユニット（と変換器）のいちばん遅い応答より長くしてください。それより遅れて届いた応答は、次の要求への応答と取り違えることがあります（下記） |
| `reconnect_ms`          | `500`                                   | 回線を開き直すまでの最初の待ち（100 .. 30000）: ポート（変換器との接続）が失敗したとき、どのユニットも直近の読み出しに応答しなかったとき。倍々に延びて上限 5 秒、回線を読み終えるとこの値へ戻る。読み出しに応答しなかったユニットを周期の読み出しで聞かない時間も、この値から（同じく倍々。後述） |
| `send_wait_ms` | `0` | 答えを受けてから次の要求を送るまでの待ち（0 .. 1000。#579）。RTU の 3.5 文字分の無音に足されます。送受信の切り替えが遅く、答えた直後の要求を取りこぼす機器や RS-485 の変換器のため。1 周は、要求 1 つにつきこの時間だけ長くなります |
| `read_max` | `1` | `modbus_tcp` と同じ。1 回の読み出しで求めるレジスタの数の上限（1 .. 125）。2 以上にすると、同じユニット・同じ種類でアドレスが続く行を 1 回の要求で読む。間のあいたアドレスは読まない。長い要求に答えないユニットは 1 行ずつに戻る（システムログに出る）。遅い回線ほど 1 周が短くなる |
| `host` / `port`         |                                         | `device` を書かずにこちらを書くと、同じフレームを TCP で送る（シリアル–イーサネット変換器） |

**シリアルポートの名前**

ポートの名前は OS によって、また機械によって違います。`device` には、**そのプロジェクトを動かす機械（ターゲット）での名前**を書きます。

| OS      | 名前の例                                                             | 備考                                                                 |
| ------- | -------------------------------------------------------------------- | -------------------------------------------------------------------- |
| Linux   | `/dev/ttyUSB0`、`/dev/ttyACM0`、`/dev/ttyAMA0`                       | USB 変換器は挿した順に番号が付くので、2 本あると入れ替わることがある |
| Linux   | `/dev/serial/by-id/usb-FTDI_USB_HS_SERIAL_CONVERTER_XXXX-if00-port0` | USB 変換器の「変わらない名前」。挿す順番や口を変えても同じ           |
| Windows | `COM4`                                                               | 番号は PC ごとに決まる                                               |

名前を調べる方法:

- **装置の画面**: システム設定の Driver ページでは、`device` をその装置で見つかったポートの一覧から選べます。
  ページを開いたときに調べ直すので、あとから挿した変換器も出ます。「ports found」に説明つきの一覧も表示されます。
- **デザイナー**: ドライバー設定の **Find serial ports …** で、ターゲットのポート（Deploy の接続設定を使って調べます）と
  この PC のポートを、説明つきで一覧表示します。ターゲットのポートを選ぶと `device` に、PC のポートを選ぶと下記の
  「device on this PC」に入ります。
- **コマンド**: `hml_runtime --list-serial-ports` が、その機械のポートを 1 行に 1 つ表示します
  （`デバイス名 <TAB> 変わらない名前 <TAB> 説明`）。

**同じプロジェクトを PC でも動かすとき**（デザイナーの Run / Preview など）は、プロジェクトを分ける必要はありません。
PC でのポート名は、デザイナーのドライバー設定の **device on this PC** に書きます。これは PC 側の `project.local.json` に保存され、
その PC で動かすときだけ `device` の代わりに使われます。デプロイでは送られないので、ターゲットには影響しません。

別の OS の名前のまま動かした場合（Windows で `/dev/ttyUSB0` など）は、その旨と、その機械にあるポートの一覧がログに出ます。

- 通信条件（ボーレート、データ長、パリティ、ストップビット）は相手の機器に合わせてください。
- **1 本の回線に複数のユニットをつなげます**（RS-485）。`map` の行に `unit_id` を書くと、そのユニットに問い合わせます。
  応答しないユニット（`timeout_ms` 以内に応答がない、壊れたフレーム、別のユニットや別のファンクションへの応答）があっても、ほかのユニットとの通信は続きます（応答しないユニットは 1 周につき 1 回だけ待ちます）。そのあと、そのユニットに聞く間隔をあけ、ほかのユニットはいつもの間隔で読みます: 時間切れから `reconnect_ms` のあいだは周期の読み出しで聞かず、時間切れが続くたびに倍にして、上限は 5 秒です。読み出しに応答すれば（例外応答も）、また毎周聞きます。そのユニットへの書き込みは待たせず、すぐ送ります。そのユニットが読み出しに再び応答するまで、そのタグは値なし（薄く表示、「値がありません」、そのタグのアラームは監視できないものとして数える。後述）になり、印にはユニット名を出します（「⚠ line unit 2: 応答なし」）。そのタグへの書き込みはそれでも送ります。応答がなければ画面で知らせ（「書き込めませんでした: b (応答なし)」）、タグはその値を表示しません（PLC のタグは読んだ値だけを表示します）。ゲートウェイ経由で複数ユニットにつなぐ Modbus TCP も、`timeout_ms` 以内に応答しないユニットと、ゲートウェイが応答なしと返したユニット（例外 0x0A / 0x0B）は同じです（接続はそのまま。0.13.0 までは時間切れで接続し直し、応答しないユニットより後のユニットは読まれませんでした）。ユニットをこの状態にするのは読み出しだけで、終わらせるのも読み出しへの応答だけです: 書き込み（ハートビート、スクリプト）には応答しても読み出しに応答しないユニットは、この状態のままです。応答のなかった書き込みはその書き込みとして知らせ（「書き込めませんでした: cmd (応答なし)」）、次の書き込みは止めません: 書き込むだけのユニット（`"access": "wo"` の行だけ）は読まないので、次の書き込みは来たときに送ります。（0.11.0 までは、この状態のユニットへの書き込みは送る前に断っていました。）
- `status_tag` は回線を読み終えるとオンになります（ユニットが応答しているあいだオン）。どのユニットも直近の読み出しに応答していないとき（すべてのユニットに聞いて 1 つも応答しない。例外応答は応答に数え、まだ聞いていないユニットは数えない。ユニットが 1 台ならその時間切れ）は、ほかのドライバーの接続と同じく回線の時間切れとして扱います: オフになり、ポート（変換器との接続）を閉じて `reconnect_ms` のあとで開き直し、間隔を延ばしながら（最大 5 秒）続けます。これは起動と同じで、ユニットは最初の 1 周と同じようにまた聞きます。複数ユニットの Modbus TCP も同じ決まりです。RTU と ASCII のフレームにはトランザクション ID がありません: 要求の前に届いていたものは捨てますが、`timeout_ms` を過ぎてから次の要求の最中に届いた応答は、その要求への応答と見分けられないことがあります。遅れて応答するユニットには `timeout_ms` を長くしてください。
- Linux では、ランタイムを動かすユーザーがシリアルポートに読み書きできる必要があります（通常は `dialout` グループ）。
- 応答のチェックサム（RTU は CRC-16、ASCII は LRC）が合わないフレームは捨てます。

### ドライバー: slmp（三菱電機 MELSEC: SLMP / MC プロトコル）

SLMP（MC プロトコルの 3E / 4E フレーム、バイナリコード、TCP または UDP）で MELSEC の CPU または Ethernet ユニットと読み書きします。

```json
{
  "type": "slmp",
  "host": "192.168.3.39", "port": 5007, "frame": "3e",
  "poll_ms": 200, "timeout_ms": 1000, "status_tag": "plc_online",
  "write_ranges": ["D0-D999", "M0-M99"],
  "map": [
    { "tag": "speed", "addr": "D100" },
    { "tag": "total", "addr": "D102", "dtype": "int32" },
    { "tag": "temp",  "addr": "D110", "dtype": "float" },
    { "tag": "run",   "addr": "M0" },
    { "tag": "in3",   "addr": "X1F", "access": "ro" },
    { "tag": "ready", "addr": "D120.3" },
    { "tag": "name",  "addr": "D200", "dtype": "string", "length": 16 }
  ]
}
```

| キー                 | 内容                                                                                                   |
| -------------------- | ------------------------------------------------------------------------------------------------------ |
| `host` / `port`      | CPU（または Ethernet ユニット）のアドレスと SLMP のポート。GX Works の「外部機器接続設定」で開けたポート |
| `frame`              | `3e`（既定）/ `4e`（要求ごとにシリアル番号が付き、応答の取り違えを防げる）                              |
| `transport`          | `tcp`（既定）/ `udp`: PLC でのポートの設定に合わせる（UDP は要求と答えを 1 つずつデータグラムで送る。答えがないと自分のポートを替えるので、遅れて来た答えを次の要求の答えと取り違えない。UDP では 4E のほうが安全）。`local_port`: こちらの UDP のポートを固定する（既定: 空いているどれか。#715）。`"frame": "4e"` と一緒に使う |
| `reconnect_ms`       | つなぎ直すまでの最初の待ち（既定 500、100 .. 30000）。失敗が続くと倍々に延び、上限は 5 秒。接続して PLC を読み終えたときに、この値へ戻る（TCP がつながっただけでは戻らない） |
| `send_wait_ms` | 答えを受けてから次の要求を送るまでの待ち（既定 0 = 待たない、0 .. 1000。#579）。答えた直後の要求を取りこぼす機器、ゲートウェイ、RS-485 の変換器のため。1 周は、要求 1 つにつきこの時間だけ長くなります |
| `network` `pc` `io` `station` | 経路（既定 0 / 255 / 0x3FF / 0 = 接続した局の CPU）                                          |
| `write_ranges`       | 書き込みを許す範囲（`"D0-D999"` のように）。省略時は SM / SD 以外すべて書き込める                      |
| `allow_system_write` | `true` のときだけ SM / SD に書き込む（既定 `false`）                                                    |
| `addr`               | GX Works の書き方: `D100` `W1A` `R0` `ZR100` `M0` `X1F` `Y20` `B0` `L0` `F0` `V0` `S0` `TS0` `TC0` `TN0` `SS0` `SC0` `SN0` `CS0` `CC0` `CN0` `SM400` `SD0` `SB0` `SW0` `DX0` `DY0` `Z0`。X Y B W SB SW DX DY ZR は 16 進。`D10.3` はワードのビット（読み取りのみ） |
| `dtype`              | ワードデバイス: `int16`（既定）`uint16` `int32` `uint32` `float` `string`（`length` 文字、下位バイトが先）。ビットデバイスは bool |
| `scale` / `offset`   | 値 = 生の値 × scale + offset（書き込みは逆算）                                                          |
| `access`             | `rw`（既定）/ `ro` / `wo`（ほかの値は Modbus と同じく `ro`）                                                                               |
| `swap_words`         | 割り付けの行に書く: この 32 ビットの値は上位ワードが先（既定は MELSEC と同じく下位ワードが先）。ドライバーの設定の `"default_swap_words": true` は、`swap_words` を書いていないすべての行に効きます。ドライバーの設定の `"swap_words"` は使われません（Modbus の説明を参照） |

- **UDP では、HMI がどのポートから送っても PLC が答える設定にしてください。** 答えがないと、ドライバーはソケットを作り直し、ポートが変わります。
  自動オープン UDP ポート（QJ71E71 は 5000、iQ-R は 5005）、QnUDE の内蔵ポートの MC プロトコル接続を使うか、外部機器構成で相手のポートを
  65535（すべてのポート）にします。HMI のポートを 1 つに決める接続（QJ71E71 の「オープン設定」で相手のポートを指定したもの）は、
  HMI のポートを固定したときだけ答えます。`local_port` をそのポートにし、`"frame": "4e"` にしてください（ソケットを作り直してもポートは同じ。要求を送る前に、届いて残っているものは捨て、遅れた答えは 4E の通し番号で見分けます）。
- 読み出しは、同じデバイスでまとめて一括読み出し（ワード単位、1 回 960 ワードまで、32 ワードまでの隙間は続けて読む）
  にするので、1000 点でも数回の要求で済みます。ビットデバイスは 16 点ずつワード単位で読みます。
- 書き込みは、ワードデバイスはワード単位、ビットデバイスはビット単位の一括書き込みです。ワードのビット（`D10.3`）は
  書き込みません（PLC が同時に同じワードを書くと消えてしまう読み書きになるため）。
- 応答はヘッダーと長さ（最大 960 ワード分）と 4E のシリアル番号を確かめ、合わないもの、途中で切れたもの、時間内に
  来ないものは捨てて接続し直します。終了コード（`C056` など）が返ったときは、接続を保ったまま値を変えずに（薄く表示）警告を
  1 度出します。書き込みは、読み込みの周期の合間でも待たずに送ります。
- SLMP は暗号化も認証もない平文のプロトコルです。PLC とは閉じたネットワークで使い、`write_ranges` で書き込める
  範囲を絞ってください。UDP と MC プロトコルのシリアル（4C フレーム）にはまだ対応していません。

### ドライバー: fins（オムロン: FINS/TCP、FINS/UDP）

FINS/TCP または FINS/UDP（`"transport": "udp"`）でオムロンの PLC（CS / CJ / CP / NJ / NX）のメモリを読み書きします。

```json
{
  "type": "fins",
  "host": "192.168.250.1", "port": 9600,
  "poll_ms": 200, "timeout_ms": 1000, "status_tag": "plc_online",
  "write_ranges": ["D0-D999", "W0-W99"],
  "map": [
    { "tag": "speed", "addr": "D100" },
    { "tag": "total", "addr": "D102", "dtype": "int32" },
    { "tag": "temp",  "addr": "D110", "dtype": "float" },
    { "tag": "count", "addr": "D120", "dtype": "bcd16" },
    { "tag": "run",   "addr": "W0.00" },
    { "tag": "in3",   "addr": "CIO1.03", "access": "ro" },
    { "tag": "name",  "addr": "D200", "dtype": "string", "length": 16 }
  ]
}
```

| キー                 | 内容                                                                                                   |
| -------------------- | ------------------------------------------------------------------------------------------------------ |
| `host` / `port`      | CPU（または Ethernet ユニット）のアドレスと FINS のポート（既定 9600）。`transport`: `tcp`（既定）/ `udp`。`local_port`: FINS/UDP で、こちらのポートを固定する（既定: 空いているどれか）。1 つのポートにしか答えない PLC 用 |
| `dest_network` `dest_node` `dest_unit` | 経路（既定 0 / 0 / 0 = 接続した PLC の CPU。ノードアドレスは接続時に PLC から受け取る。FINS/UDP では PLC の IP アドレスの最後のバイト） |
| `node`               | 自分のノードアドレス（既定 0 = PLC が割り当てる。FINS/UDP ではこちらの IP アドレスの最後のバイトで、PLC の「自動」アドレス変換が期待する値） |
| `reconnect_ms`       | つなぎ直すまでの最初の待ち（既定 500、100 .. 30000）。失敗が続くと倍々に延び、上限は 5 秒。接続して PLC を読み終えたときに、この値へ戻る（TCP とノードアドレスがつながっただけでは戻らない） |
| `send_wait_ms` | 答えを受けてから次の要求を送るまでの待ち（既定 0 = 待たない、0 .. 1000。#579）。答えた直後の要求を取りこぼす機器、ゲートウェイ、RS-485 の変換器のため。1 周は、要求 1 つにつきこの時間だけ長くなります |
| `write_ranges`       | 書き込みを許す範囲（`"D0-D999"` のように）。省略時は特殊補助リレー（A）以外すべて書き込める            |
| `allow_system_write` | `true` のときだけ特殊補助リレー（A）に書き込む（既定 `false`）                                          |
| `addr`               | CX-Programmer の書き方: `D100`（`DM100` も可）`CIO10`（数字だけの `10` も CIO）`W5` `H7` `A440` `E0_100`（EM のバンク 0。バンクは 16 進で 0〜18）`T3` `C4`（タイマとカウンタの現在値）。`D100.03` `W0.15` はビット（00〜15） |
| `dtype`              | ワード: `int16`（既定）`uint16` `int32` `uint32` `float` `bcd16` `bcd32` `string`（`length` 文字、上位バイトが先）。ビットは bool |
| `scale` / `offset`   | 値 = 生の値 × scale + offset（書き込みは逆算）                                                          |
| `access`             | `rw`（既定）/ `ro` / `wo`（ほかの値は Modbus と同じく `ro`）                                                                               |
| `swap_words`         | 割り付けの行に書く: この 32 ビットの値は上位ワードが先（既定は下位ワードが先）。ドライバーの設定の `"default_swap_words": true` は、`swap_words` を書いていないすべての行に効きます。ドライバーの設定の `"swap_words"` は使われません（Modbus の説明を参照） |

- 読み出しは、同じエリアでまとめて「メモリエリア読み出し」（1 回 990 ワードまで、32 ワードまでの隙間は続けて読む）に
  します。ビットは、読んだワードから取り出します。
- 書き込みは「メモリエリア書き込み」で、ワードはワード単位、ビットは 1 ビット単位です（PLC がそのビットだけを変えるので、
  同じワードのほかのビットは消えません）。
- `bcd16` / `bcd32` は、PLC の中の `0x1234` を 1234 として扱います。PLC の値が BCD でないとき（桁に A〜F がある）は
  タグを変えずに警告を 1 度出し、入らない値（負の数、9999 を超える数）は書き込みません。
- 応答は FINS/TCP のヘッダーと長さとサービス ID とコマンドコードを確かめ、合わないもの、途中で切れたもの、時間内に
  来ないものは捨てて接続し直します。終了コード（`1103` など）が返ったときは、接続を保ったまま値を変えずに（薄く表示）警告を 1 度出します。
  ゲートウェイの経路エラー（`0101` 〜 `0501`: その先の PLC が答えない）も終了コードとして同じに扱います。書き込みは、読み込みの周期の合間でも待たずに送ります。
- FINS は暗号化も認証もない平文のプロトコルです。PLC とは閉じたネットワークで使い、`write_ranges` で書き込める
  範囲を絞ってください。シリアル（Host Link）にはまだ対応していません。FINS/UDP では、遅れて届いた答え（古いサービス ID）を捨てます。
- 確認は、テスト内の模擬の相手と PLC シミュレーター Karakuri の FINS サーバーで行っています。**実機での確認はまだです。**

### ドライバー: s7（シーメンス S7: S7comm、PUT/GET）

S7comm（「PUT/GET」通信のプロトコル）を ISO-on-TCP（RFC 1006、TCP ポート 102）で使い、Siemens S7-300 / 400 / 1200 / 1500 の
データブロック、メモリ（M）、入力、出力を読み書きします。

**確認は模擬の PLC（テスト内の模擬 PLC）だけで行っています。Siemens の実機では確認していません。** 頼る前に、何も制御していない PLC で
試し、最初は `"access": "ro"` の行から始めてください。

**PLC 側で必要な設定**（S7-1200 / 1500、TIA Portal。S7-300 / 400 では不要）:

- CPU のプロパティ > 保護とセキュリティ > 接続メカニズム: **「リモートパートナーからの PUT/GET 通信でのアクセスを許可」**。これがないと CPU は
  すべての読み書きを断ります。そのときドライバーは `the PLC refused: the function is not available (class 0x81, code 0x04): on S7-1200 / 1500: permit
  "PUT/GET communication" ...` とログに出し、Addresses ページにも同じ理由が出ます。
- 読み書きするすべての DB: プロパティ > 属性 > **「最適化ブロックアクセス」をオフ**。オフのときだけ、`DB1.DBW4` が指す固定のオフセットが DB に
  あります（コンパイル後、TIA Portal の「オフセット」列に出ます）。最適化された DB は `the object does not exist (code 10)` で断られます。
- CPU のアクセスレベルが読み出し（書き込む場合は書き込み）を許していること: パスワードなしの「フルアクセス」または「読み取りアクセス」。ドライバーはパスワードを送りません。

```json
{
  "type": "s7",
  "host": "192.168.0.1", "port": 102, "rack": 0, "slot": 1,
  "poll_ms": 200, "timeout_ms": 1000, "status_tag": "plc_online",
  "write_ranges": ["DB1.DBB0-DB1.DBB99", "MB10-MB19"],
  "map": [
    { "tag": "run",   "addr": "DB1.DBX0.0" },
    { "tag": "state", "addr": "DB1.DBB2" },
    { "tag": "speed", "addr": "DB1.DBW4" },
    { "tag": "total", "addr": "DB1.DBD6" },
    { "tag": "temp",  "addr": "DB1.DBD10", "dtype": "float" },
    { "tag": "name",  "addr": "DB1.DBB20", "dtype": "string", "length": 16 },
    { "tag": "flag",  "addr": "M10.0" },
    { "tag": "count", "addr": "MW12" },
    { "tag": "in3",   "addr": "I0.3", "access": "ro" },
    { "tag": "lamp",  "addr": "Q0.1", "access": "ro" }
  ]
}
```

| キー                 | 内容                                                                                                   |
| -------------------- | ------------------------------------------------------------------------------------------------------ |
| `host` / `port`      | CPU（または Ethernet モジュール）のアドレスと ISO-on-TCP のポート（既定 102）                           |
| `rack` / `slot`      | CPU の位置: S7-1200 / 1500 は 0 / 1（既定）、S7-300 は 0 / 2、S7-400 はハードウェア構成のとおり         |
| `reconnect_ms`       | つなぎ直すまでの最初の待ち（既定 500、100 .. 30000）。失敗が続くと倍々に延び、上限は 5 秒。接続して PLC を読み終えたときに、この値へ戻る（TCP と ISO の接続とセットアップがつながっただけでは戻らない） |
| `send_wait_ms` | 答えを受けてから次の要求を送るまでの待ち（既定 0 = 待たない、0 .. 1000。#579）。答えた直後の要求を取りこぼす機器、ゲートウェイ、RS-485 の変換器のため。1 周は、要求 1 つにつきこの時間だけ長くなります |
| `write_ranges`       | 書き込みを許すバイトの範囲: `"DB1.DBB0-DB1.DBB99"`、`"MB10-MB19"`、`"QB0"`、DB5 全体なら `"DB5"`。省略時は入力（I）以外すべて書き込める。正しい範囲が 1 つもないリストは、何も書き込ませない |
| `allow_system_write` | `true` のときだけ入力（I）に書き込む（既定 `false`。入力は CPU がモジュールから読んだ値で上書きする）   |
| `addr`               | STEP 7 / TIA Portal の書き方。大文字でも小文字でも、先頭の `%` はあってもなくてもよい。データブロック: `DB1.DBX0.0`（ビット）`DB1.DBB2`（バイト）`DB1.DBW4`（ワード）`DB1.DBD6`（ダブルワード）。メモリ: `M0.0` `MB1` `MW2` `MD4`。入力: `I0.0` `IB0` `IW0` `ID0`（ドイツ語表記 `E0.0` `EB0` …）。出力: `Q0.0` `QB0` `QW0` `QD0`（ドイツ語表記 `A0.0` `AB0` …）。数字はバイト（0〜65535）、ビットは 0〜7。シンボル名（`"Data".speed`）、タイマ、カウンタ、ペリフェラル領域には対応していない |
| `dtype`              | アドレスがバイト数を、`dtype` が読み方を決める。ビット: bool。バイト（`DBB`）: `uint8`（既定）`int8`、または `string`（`length` = STRING の宣言した長さ、1〜254）。ワード（`DBW`）: `int16`（既定）`uint16`。ダブルワード（`DBD`）: `int32`（既定）`uint32` `float`。大きさの合わない `dtype` は誤り: ドライバーがそう伝え（`--check` でも）、既定の型を使う |
| `scale` / `offset`   | 値 = 生の値 × scale + offset（書き込みは逆算）                                                          |
| `access`             | `rw`（既定）/ `ro` / `wo`（ほかの値は Modbus と同じく `ro`）                                                                               |

- 値はすべて、CPU が持っているとおりのビッグエンディアンです（`swap_words` はありません）。S7 の型との対応: Bool → ビット、Byte / USInt → `DBB`、
  SInt → `DBB` + `int8`、Int → `DBW`、Word / UInt → `DBW` + `uint16`、DInt → `DBD`、DWord / UDInt → `DBD` + `uint32`、Real → `DBD` + `float`、
  String[n] → `DBB` + `string` + `"length": n`。LReal、LInt、Time、Date_And_Time、WString には対応していません。
- **文字列**は S7 の STRING です。アドレスが指すバイトに宣言した長さ、次のバイトに今の長さ、そのあとに文字（1 文字 1 バイト、ASCII）が並びます。
  ドライバーは `length` + 2 バイトを読み、今の長さの分だけ文字を表示します（`length` を超えることはありません）。書き込みは今の長さと文字
  （残りは 0 で埋める）を書き、宣言した長さには触れません。
- 読み出しはまとめます。同じ領域や同じ DB の近くのアドレスは 1 つの項目にし（32 バイトまでの隙間は続けて読む）、入るだけの項目を 1 回の
  「read var」要求に入れます（20 個まで）。ドライバーは CPU に 480 バイトの PDU 長を求め、要求も応答も CPU が答えた長さ（240〜480）に収めます
  （1 項目が運べるデータはその長さ − 18 バイトまでで、それより長い並びは分けます）。**1000 タグ**（2 つの DB とメモリの 800 ワード、100 個の float、
  100 ビット）は **5 回の要求**で、PC 上でテストの模擬 PLC を相手にした 1 周は約 1 ms（6 回の実行で 0.7〜1.3 ms）でした（実際には PLC とネットワークで決まります）。
- 書き込みは「write var」で、1 回の要求に 1 つの値です。ビットは 1 ビットとして書き（CPU がそのビットだけを変えるので、同じバイトのほかのビットは
  消えません）、数値はそのバイト列を書きます。接続がない間は何も書き込みません（上記）。
- PLC が断った理由は、ログ（アドレスごとに 1 度）と Addresses ページに言葉で出ます: `address out of range (code 5)`（DB がそれより短い）、
  `the object does not exist (code 10)`（その DB がない、または最適化されている）、`access denied (code 3)`、`data type not supported (code 6)`、
  `data type inconsistent (code 7)`、要求全体のエラーはクラスとコードつきで。断られた項目があっても同じ要求のほかの項目は止まらず、接続は保たれ、タグの値は変わりません（薄く表示）。
  ただし要求全体のエラーのうち `wrong PDU length (class 0x85, code 0x00)` と `the function was aborted (class 0x84, code 0x04)` は、
  接続とセットアップのやり直しが要るので、接続し直します。
  1 つの項目にまとめたアドレスは一緒に断られます: DB の終わりを越えたアドレスが 1 つあると、近く（32 バイト以内）のアドレスも読めません。
- 応答は TPKT と COTP のヘッダー、すべての長さ、PDU 参照番号（この要求への応答であること）、ファンクション、項目の数を確かめ、合わないもの、
  途中で切れたもの、時間内に来ないものは捨てて接続し直します（最初は `reconnect_ms` 後、以後は間隔を延ばして最大 5 秒）。
  書き込みは、読み込みの周期の合間でも待たずに送ります。
- S7comm は暗号化も認証もない平文のプロトコルで、PUT/GET を許可すると、ネットワーク上の誰でも CPU を読み書きできます。PLC とは閉じた
  ネットワークで使い、`write_ranges` で書き込める範囲を絞ってください。S7-1200 / 1500 の新しいプロトコル（S7comm-plus。シンボルでのアクセスと
  TLS）には対応していません。これらの CPU で暗号化が要るときは、OPC UA クライアントのドライバーを使ってください。

### ドライバー: enip（EtherNet/IP: Logix とオムロン NJ / NX のタグを名前で）

Rockwell の ControlLogix / CompactLogix（Studio 5000 のコントローラー）とオムロンの NJ / NX のタグを、名前で読み書きします。
EtherNet/IP（TCP ポート 44818）の CIP 明示メッセージを使います: 非接続のメッセージ（UCMM）、Read Tag / Write Tag、多くの読み出しを
1 つの Multiple Service Packet にまとめます。

**試したのは模擬 PLC（テストの中）と cpppo の Logix シミュレーター（`tools/enip_check.py`）だけで、実機のコントローラー（Rockwell でもオムロンでも）では
まだ試していません。** 何も制御していないコントローラーで試してから使い、最初は `"access": "ro"` の行から始めてください。

**コントローラー側で必要な設定**:

- Logix（Studio 5000）: 読むタグには **External Access** を「Read Only」か「Read/Write」に（書くタグは「Read/Write」）。「None」のタグは断られます
  （そのときコントローラーが返すステータスはまだ見ていません）。プログラムのタグは `Program:<プログラム名>.<タグ名>` で読みます。
- オムロン NJ / NX（Sysmac Studio）: 外から読めるのは、**ネットワーク公開**を「公開のみ」か「入力」/「出力」にしたグローバル変数だけです。

```json
{
  "type": "enip",
  "host": "192.168.1.10", "port": 44818,
  "path": "1,0",
  "poll_ms": 200, "timeout_ms": 1000, "status_tag": "plc_online",
  "write_ranges": ["Setpoint", "Recipe", "HMI_*"],
  "map": [
    { "tag": "level",  "addr": "Tank_Level", "access": "ro" },
    { "tag": "count",  "addr": "Program:Main.Count", "access": "ro" },
    { "tag": "speed",  "addr": "Line.Speed", "scale": 0.1, "access": "ro" },
    { "tag": "v3",     "addr": "Values[3]", "access": "ro" },
    { "tag": "run",    "addr": "Flags.5", "access": "ro" },
    { "tag": "batch",  "addr": "Batch_Name", "access": "ro" },
    { "tag": "sp",     "addr": "Setpoint" },
    { "tag": "start",  "addr": "HMI_Start", "access": "wo", "dtype": "bool" }
  ]
}
```

| キー                 | 説明                                                                                                   |
| -------------------- | ------------------------------------------------------------------------------------------------------ |
| `type`               | `enip`（`ethernet_ip` でも可）                                                                           |
| `host` / `port`      | コントローラー、またはそのラックの Ethernet モジュール（1756-EN2T など）のアドレスと、ポート（既定 44818） |
| `path`               | TCP でつないだモジュールから CPU までのルート。ポートとリンクの組で書きます: `"1,0"` = ポート 1（バックプレーン）のスロット 0。**既定は `"1,0"`**: CPU がスロット 0 にある ControlLogix（CompactLogix もふつうこれで届きます。CPU が自分のバックプレーンのスロット 0 なので）。別のスロットは `"1,2"`（または `"slot": 2`）。2 台目の Ethernet モジュールを経由するなら `"1,2,2,192.168.2.20,1,0"`。**`""` または `"none"`: ルートなし** - TCP でつないだ機器のメッセージルーターに直接送ります。Ethernet ポートが CPU 自身のもの（オムロン NJ / NX、Micro800、CompactLogix 5380 / 5480）向けです。どれがどちらを受け付けるかはまだ試していません - 一方が断られたら、もう一方を試してください。ルートが違うと途中のモジュールが答え、ドライバーは `the route "1,4" to the controller failed: ... nothing at that link address (slot)` を 1 回だけ記録し、タグを薄く表示します（断られたものとして扱い、接続は保ちます） |
| `reconnect_ms`       | つなぎ直すまでの最初の待ち（既定 500、100 .. 30000）。失敗が続くと倍々に延び、上限は 5 秒。接続して PLC を読み終えたときに、この値へ戻る（TCP の接続とセッションができただけでは戻らない） |
| `send_wait_ms` | 答えを受けてから次の要求を送るまでの待ち（既定 0 = 待たない、0 .. 1000。#579）。答えた直後の要求を取りこぼす機器、ゲートウェイ、RS-485 の変換器のため。1 周は、要求 1 つにつきこの時間だけ長くなります |
| `write_ranges`       | 書き込んでよいタグ。名前を書くと、そのタグとその中のもの（`"Recipe"` なら `Recipe.Speed`、`Recipe[2]`、`Recipe.Flags.3`。`RecipeX` は含みません）、末尾に `*` を付けると、その名前で始まるタグすべて（`"HMI_*"`）。大文字小文字は区別しません。省略すると表のタグすべてに書けます。有効な名前が 1 つもない一覧は、何も書かせません |
| `addr`               | Studio 5000 / Sysmac Studio と同じタグの書き方: `Tank_Level`、`Program:Main.Count`（プログラムのタグ）、`Line.Speed`（構造体のメンバー）、`Values[3]`（配列の要素）、`Grid[1,2]`（2 次元と 3 次元）、`Lines[2].Speed`、`Local:1:I.Data`。**最後のドットのあとの数字は整数のビット**です（SINT、INT、DINT、LINT と符号なしのもの）: `Flags.5`、`Values[3].0`。大文字小文字は区別しません（コントローラーと同じ） |
| `dtype`              | 省略可: PLC は送る値ごとに型を言うので、その型で読みます。`bool` `sint` `int` `dint` `lint` `usint` `uint` `udint` `ulint` `real` `lreal` `string`（`int16`、`float` なども可）。PLC の言う型と違う `dtype` は、ログに 1 回だけ書きます（使うのは PLC の型）。役に立つのは `"wo"` の行です: ないと、最初の書き込みの前に型を知るため 1 回読みます |
| `scale` / `offset`   | 値 = 生の値 × scale + offset（書き込みは逆算）                                                          |
| `access`             | `rw`（既定）/ `ro` / `wo`（ほかの値は Modbus と同じく `ro`）                                                                               |

- 型: BOOL、SINT、INT、DINT、LINT、USINT、UINT、UDINT、ULINT、REAL、LREAL、BYTE / WORD / DWORD / LWORD、そして **Logix の STRING**（LEN と 82 文字。
  読み書きとも。書き込みは LEN と文字を書き、残りは 0、最大 82 文字）。オムロンの文字列（CIP の STRING）と SHORT_STRING は**読むだけ**で、書き込みにはまだ
  対応していません（そう記録し、何も送りません）。LINT / ULINT は HMI の中では double なので、2^53 までが正確です。構造体（UDT）は丸ごとは読みません -
  メンバーを割り付けてください。長さの違う文字列型（STRING_20 など）、BOOL の配列、構造体の配列を丸ごと読むことには対応していません。
- **ビット**（`Flags.5`）: ドライバーは整数を読んでそのビットを取り出します。1 つの整数のビットがいくつあっても読み出しは 1 回です。書き込みは
  「Read Modify Write」（CIP のサービス 0x4E）を使うので、コントローラーはそのビットだけを変え、その間に PLC のプログラムが書いたほかのビットは消えません。
  このサービスを持たないコントローラーは断ります（`service not supported`）。そのとき代わりに整数ごと書くことはしません。
- 書き込み: Write Tag、1 回の要求に 1 つの値、タグの型で書きます（Logix は別の型の書き込みを断ります: `the type in the request is not the type of the tag`）。
  型の範囲を超える数は書きません（ログと「書き込めませんでした」の印に出ます。以前は範囲の端にしていました）。82 文字を超える文字列も書きません。型が分かっていれば（`dtype`、または 1 回読んだ）タグが変わる前に聞きます。`dtype` のない `wo` の行は最初の書き込みで型を知り、その書き込みも「(アドレスに収まりません)」で、「(機器が断りました)」にはなりません。接続がない間は何も書き込みません（上記）。
- 読み出しはまとめます: 何行が名指ししても PLC の 1 つのタグは 1 回だけ読み（1 つの整数のビットも）、型がわかれば同じ配列の近い要素（間が 8 つまで）を
  1 つの Read Tag（複数要素）で読み、入るだけの Read Tag を 1 つの **Multiple Service Packet** に入れます。要求も応答も 500 バイト以内に収めます（非接続の
  メッセージは約 504 バイトまで運べます）。起動直後の 1 周は型がまだわからないので要求が多くなります。**1000 タグ**（DINT 配列の 800 要素、REAL のタグ 100、
  DINT 4 つの 100 ビット）は 1 周 **10 回の要求**、1 周は PC 上でテストの模擬 PLC を相手に約 1.2 ms でした（実際は PLC とネットワークで決まります）。
  Multiple Service Packet を持たないコントローラーには、タグごとに 1 回の要求で読みます。
- コントローラーが断ったことは言葉で、ログ（タグごとに 1 回）と Addresses ページに CIP のステータスつきで出ます:
  `path segment error: no tag of that name ... (status 0x04)`、`path destination unknown (0x05)`、`privilege violation (0x0F)`、
  `not enough data / too much data (0x13 / 0x15)`、`general error (status 0xFF, extended 0x2105): the elements go beyond the end of the tag`
  など。**ないタグはタグごとに伝えます**: 同じ要求のほかのタグは読め、接続も保ちます。
  まとめて読んだ配列の要素が断られたとき（配列が短くなったなど）は、1 つずつ読み直すので、欠けた 1 要素が隣を巻き込みません。
- 応答は、カプセル化ヘッダー（コマンド、長さ、セッション、送った sender context: この要求への応答であること）、Common Packet
  Format の項目、応答のサービス、Multiple Service Packet のオフセットと応答の数、Read Tag のデータがその型の大きさちょうどであることを確かめ、
  合わないもの、途中で切れたもの、時間内に来ないものは捨てて接続し直します（最初は `reconnect_ms` 後、
  以後は間隔を延ばして最大 5 秒）。「invalid session」（カプセル化のステータス 0x0064）も同じです。ほかのカプセル化のステータスは、そのメッセージだけを断ったものとして扱います。
  書き込みは、読み込みの周期の合間でも待たずに送ります。
- 対応していないもの: 接続型のメッセージ（Forward Open。HMI の読み出しには非接続で足ります）、Read Tag Fragmented（1 メッセージに収まらないタグ、大きな配列を
  丸ごと読むなど）、コントローラーのタグ一覧の取得、SLC / PLC-5 / MicroLogix の PCCC、I/O 接続（クラス 1）。
- EtherNet/IP には暗号化も認証もありません。ポート 44818 に届く人なら誰でも、External Access のあるタグを読み書きできます。コントローラーは閉じた
  ネットワークに置き、HMI が書けるものを `write_ranges` で絞ってください（暗号化した CIP Security には対応していません）。

### ドライバー: mqtt（MQTT クライアント）

MQTT 3.1.1 でブローカーに接続し、タグの値を送り（publish）、指令を受け取って（subscribe）タグに書き込みます。
**既定で TLS（1.2 / 1.3）を使い、ブローカーの証明書とホスト名を確認します。** 実装は mbedTLS（Apache-2.0）です。

```json
{
  "type": "mqtt",
  "host": "broker.example.com", "port": 8883,
  "ca_file": "certs/ca.pem",
  "client_id": "hml-pump1", "topic_prefix": "plant/line1/pump1/",
  "status_topic": "status", "status_tag": "mqtt_online",
  "publish": [
    "temp",
    { "tag": "state", "qos": 1, "retain": true },
    { "tag": "flow", "topic": "flow_lpm", "mode": "interval", "interval_ms": 10000 }
  ],
  "subscribe": [
    { "tag": "speed_sp", "topic": "cmd/speed_sp" }
  ]
}
```

| キー                         | 内容                                                                                          |
| ---------------------------- | --------------------------------------------------------------------------------------------- |
| `host` / `port`              | ブローカー。ポートの既定は 8883（TLS）、`"tls": false` なら 1883                                |
| `tls`                        | 既定 `true`。`false` は平文（ユーザー名もパスワードも値もネットワーク上で読める）。閉じたネットワークだけで |
| `verify`                     | 既定 `true`: 証明書を `ca_file` の CA で確かめ、ホスト名も確認する。`false` は警告付き（なりすましを防げない） |
| `ca_file`                    | ブローカーの CA 証明書（PEM、project.json からの相対パス）。Linux では空欄ならシステムの CA（`/etc/ssl/certs/ca-certificates.crt`） |
| `cert_file` / `key_file`     | クライアント証明書と秘密鍵（PEM）。ブローカーが求める場合                                       |
| `username` / `password`      | 装置のシステム設定（システム設定の「ドライバー」）で入れると `project.local.json` に入り、project.json には残りません |
| `client_id`                  | 装置ごとに別の値にする                                                                         |
| `topic_prefix`               | すべてのトピックの前に付く                                                                     |
| `status_topic`               | 接続すると `online`（retain）、切れるとブローカーが遺言（last will）で `offline` を出す          |
| `status_tag`                 | 接続して購読を終えると 1（ブローカーが SUBSCRIBE に答えたとき。購読がなければ CONNECT に答えたとき）。接続が切れると 0 |
| `payload`                    | `value`（既定。`21.5`。数値は全部の桁 - `1234567.891`。`1.23457e+06` ではない。bool は `true` / `false`）/ `json`（`{"v": 21.5, "ts": ミリ秒}`）         |
| `qos` / `retain`             | publish の既定（QoS は 0 か 1）                                                                |
| `publish[]`                  | `tag`、`topic`（既定はタグ名）、`mode`: `change`（既定、変化したとき）/ `interval`（`interval_ms` ごと）、`qos`、`retain` |
| `subscribe[]`                | `tag`、`topic`（既定はタグ名）、`accept_retained`。**ここに書いたタグだけが外から書き込まれます**。ワイルドカード（`+` `#`）は使えません |
| `accept_retained`            | `false`（既定）: 受信するトピックの保持（retain）メッセージは無視します。`true`: ほかのメッセージと同じに受けます（`subscribe[]` の既定。行ごとにも書けます） |
| `keepalive_s` / `timeout_ms` / `reconnect_ms` | 既定 30 秒（5 .. 3600。その半分のあいだ何も送らないか、ブローカーから何も来なければ PINGREQ - 値をずっと送り続けていても同じ。その時間内にブローカーから何も来なければつなぎ直す）/ 5000 ms（接続、ハンドシェイク、CONNECT と SUBSCRIBE への答え、送る 1 パケットごと: 受け取らないブローカーはつなぎ直す）/ 1000 ms（再接続の最初の待ち、100 .. 30000。失敗が続くと倍々に延びて上限 30 秒、ブローカーが SUBSCRIBE に答えたときにこの値へ戻る） |

- 受け取った値は、数値のタグなら数値か、bool なら `true` / `false` / `1` / `0` / `on` / `off` か、文字列なら UTF-8 で
  256 バイト以下かを確かめ、タグの `min` / `max` の外なら書き込みません（ログに警告）。`{"v": ...}` の形も受け付けます。そのあと画面からの書き込みと同じに確かめます（「機器に届かなかった書き込み」）: ランタイムが知らせるタグ、システムのページの欄、PLC が書かない行（`"access": "ro"` など）、`write_ranges` の外、PLC のアドレスに収まらない値、PLC がいない、接続した後まだ読んでいない - 書き込まず、タグの値は変わりません。答える相手がいないので、トピックと理由ごとに 1 回ログに出します（`mqtt: 'cmd/sp' -> sp refused: no connection to 'plc'`）。そのトピックの指令が通った後はもう一度出します。印も操作記録の行もありません（パネルの前の人は何もしていません）。
  受け取って書いた値は、同じタグを publish していても送り返しません。
- **書き込むのは画面のスレッドで、メッセージが届いた順です。** ドライバーのスレッドは指令を列に入れるだけで、HMI のメインループ（ドライバーの起動、停止、読み直しをするスレッド）が書き込みます。待てるのは 1024 件までです。それを超えると、待っているタグの指令は、そのタグの古い指令と入れ替わります（タグの最新の値が生きる）。そうでなければ、2 件以上待っているタグの古い指令が場所を譲ります。1024 種類のタグが 1 件ずつ待っているときは、新しい指令を断ります: 受け付けた指令を、別のタグの指令が追い出すことはありません。どれも数えて、件数をログに出します（`network writes: 476 merged or refused ...`、多くても 1 秒に 1 回）。ドライバーが止まるとき（読み直し、Driver の Apply、ランタイムの停止）にまだ待っている指令は捨て、次に起動したドライバーには書きません。
- **保持（retain）メッセージは指令として扱いません。** ブローカーは保持メッセージを覚えていて、接続のたびに渡してきます。そのまま
  受けると、古い「起動」が、つなぎ直すたび、再起動するたびに PLC に書き込まれます。そこで、受信するトピックに RETAIN フラグ付きで
  届いたメッセージは無視します（ログに警告。トピックごとに 1 回）。指令ではなく、元に戻したい状態（設定値など）を置くトピックなら、
  その行に `"accept_retained": true` と書きます（ドライバーに書くと、すべての行の既定になります）。
- JSON メッセージは 64 KiB まで、入れ子は 32 段までを受け付けます。それより深いものは断ります。
- ブローカーからのパケットは、長さ（64 KiB まで）、種類、フラグ、トピック（UTF-8、ワイルドカードなし）を確かめ、
  壊れていれば接続を切ってつなぎ直します（QoS 2 には対応していません）。
  ブローカーが断った購読（SUBACK 0x80）のタグは値なしになります - 薄く表示し、そのタグの警報は確かめず、`sys.comm.no_value` に数えます。ほかのトピックは続けます（MQTT から指令する PLC のタグは、PLC から読んだ値を見せます）。
- ブローカーにつながらない間は、`change` のトピックごとに最新の値だけを覚えておき、つながったときに送ります。
  確認（PUBACK）が来ていない QoS 1 のメッセージは、つなぎ直したあと DUP を付けて送り直します（100 件まで）。
- パスワードはログに出しません。`project.local.json` には平文で入るので、装置のファイルを読める人は読めます。

#### 複数のタグを 1 つの JSON メッセージで

相手（クラウド、MES、ゲートウェイ）は、たくさんの値を 1 つの JSON で送り、受け取ることがよくあります。`fields` を書いた行は、
そのメッセージの中の場所とタグを対応させます。キーは JSON Pointer（RFC 6901: `/oven/temp`、`/list/0`）、値はタグ名です。

```json
"publish": [ { "topic": "line1/status", "fields": { "/oven/temp": "oven_temperature", "/count": "production_count", "/run": "line_running" },
               "const": { "/device": "line1" }, "ts": "/ts", "mode": "change" } ],
"subscribe": [ { "topic": "line1/cmd", "fields": { "/oven/setpoint": "oven_target_temperature", "/mixer/rpm": "mixer_rpm_sp" } } ]
```

- publish: `{"device":"line1","oven":{"temp":211.5},"count":3420,"run":true,"ts":1763800000000}`（数値は数値、bool は `true` / `false`、
  int のタグは整数）。`const` は決まった値、`ts` はミリ秒の時刻を入れます。`change` なら、どれかのタグが変わるたびに送り直し、
  `interval` なら `interval_ms` ごとに送ります。`qos`、`retain` は 1 タグのときと同じです。
- subscribe: メッセージにあるフィールドは、上と同じ確かめ（型、`min` / `max`）をしてタグに書きます。ないフィールドや `null` はタグを変えず、
  値の場所にオブジェクトや配列があれば書きません。外から書けるのは `fields` に書いたタグだけです。JSON でないメッセージは捨てます。
- `--check` は、`/` で始まらないポインタ、ないタグ、トピックのないメッセージ、ワイルドカードを知らせます。
- デザイナーでは、送信と受信の行の `{ }` ボタンでメッセージを開き、場所とタグ、送信なら固定の値と時刻の場所を表で入れます。
  場所をすべて消すと、1 つのタグの行に戻ります。

### ドライバー: opcua_client（OPC UA クライアント）

ほかの OPC UA サーバー（PLC、SCADA など）のノードをタグにします。**既定で署名と暗号化（Sign & Encrypt）を使い、
サーバーの証明書を確認します。** 実装は open62541（MPL-2.0）で、暗号は mbedTLS です。

```json
{
  "type": "opcua_client",
  "endpoint": "opc.tcp://192.168.0.20:4840",
  "server_cert": "certs/plc.der",
  "status_tag": "plc_online", "publish_ms": 500,
  "map": [
    { "tag": "temp", "node": "ns=2;s=Temp" },
    { "tag": "sp",   "node": "nsu=urn:plc:vars;s=Setpoint", "access": "rw" }
  ]
}
```

| キー                         | 内容                                                                                          |
| ---------------------------- | --------------------------------------------------------------------------------------------- |
| `endpoint`                   | サーバーの `opc.tcp://ホスト:ポート`                                                            |
| `security`                   | `sign_encrypt`（既定）/ `sign` / `none`（平文。値がネットワーク上で読めて、書き換えられる。警告付き） |
| `policy`                     | 空欄なら両方が使える最も強いもの。`Basic256Sha256`、`Aes128_Sha256_RsaOaep`、`Aes256_Sha256_RsaPss` など |
| `server_cert`                | 信頼するサーバーの証明書（DER / PEM、project.json からの相対パス。配列も可）。装置の `pki/trusted/` に置いたものも信頼する。**どちらもないと接続しません**（open62541 は信頼リストが空だと何でも受け入れるため） |
| `verify`                     | 既定 `true`。`false` はサーバーの証明書を確認しない（警告付き。なりすましを防げない）              |
| `cert_file` / `key_file`     | このクライアントの証明書と秘密鍵（DER）。空欄なら、装置が初回に `pki/own/opcua_client.der`（RSA 2048、20 年）を作り、以後それを使う。サーバー側でこの証明書を信頼させてください |
| `application_uri`            | クライアントの URI（既定 `urn:hml:opcua_client`）。`cert_file` を使うときは証明書の URI と同じに |
| `username` / `password`      | 装置のシステム設定（システム設定の「ドライバー」）で入れると `project.local.json` に入り、project.json には残りません |
| `publish_ms`                 | サーバーが変化を送る間隔（サブスクリプション。既定 500）                                         |
| `timeout_ms` / `reconnect_ms`| 既定 5000 ms（サーバーが答えるまで待つ時間: 接続、読み出し、書き込み。キープアライブが来ない時間のおよその上限）/ 1000 ms（再接続の最初の待ち、100 .. 30000。失敗が続くと倍々に延びて上限 30 秒、接続してノードを読み終えたときにこの値へ戻る） |
| `status_tag`                 | 接続して、その接続ですべてのノードが最初の値を届けたら 1（接続した時ではありません）                 |
| `map[]`                      | `tag`、`node`（`ns=2;s=Temp`、`ns=3;i=1001`、名前空間 URI で書く `nsu=urn:...;s=...`）、`access`: `ro`（既定）/ `rw`（ほかの値は Modbus と同じく `ro`） |

- 値はサブスクリプションで受け取ります（Boolean、整数、Float、Double、String、LocalizedText。配列は未対応）。
- **サーバーへの書き込みは `"access": "rw"` の行だけ**です。値はノードのデータ型に変換し、入らないもの
  （Int16 のノードに 40000、数値のノードに文字列など）は書き込まずにログに残します。接続していない間の変更は、
  あとからまとめて送りません。
- 接続が切れたら、`reconnect_ms` のあとでセッションとサブスクリプションを作り直します。
- **およそ `timeout_ms` のあいだにサーバーが答えなければ、接続が切れたものとします**。TCP の接続が残っていても（固まったサーバー、読み出しには
  答えるのに送信を止めたサーバー）同じです。サブスクリプションはサーバーに少なくとも `timeout_ms` ごとのキープアライブを求め（maxKeepAliveCount =
  `timeout_ms` / `publish_ms` の切り上げ、最低 1。`publish_ms` を長くしても遅くなりません。`publish_ms` が `timeout_ms` より長いときは
  `publish_ms` ごと）、ドライバーは自分のタイマーで見ます。その時間に公開間隔 1 回分と `timeout_ms` の 10 分の 1（0.1〜0.5 秒）を足したあいだ
  サブスクリプションから何も来なければ、値は灰色になり、`status_tag` は 0 に、猶予時間のあとバッジが出ます。
- 新しい接続では、すべてのノードが最初の値を届けたときに読み終えたものとします（その前にキープアライブを送るサーバーなら、残りのノードを
  読みます）。それまでは何も書きません。
- 書き込みは、サブスクリプションの次の配信を待たずにすぐサーバーへ送ります。書き込みのたびにノードを読み直すので、値が変わらなかったときも、
  タグはサーバーの持つ値を表示します（サブスクリプションは変化しか送りません）。
- サーバーが答えなかった書き込み（BadTimeout、BadSecureChannelClosed、閉じたセッションなど）は「書き込めませんでした: ...（応答なし）」と出て
  （サーバーがその値を持っているかどうかは分からない）、タグは読んだ値のままです（書いた値は表示していません）。「機器が拒否」は、サーバーが値やノードについて
  返した Bad の状態（BadNotWritable、BadTypeMismatch、BadOutOfRange、BadUserAccessDenied など）だけです。
- ゲートウェイのサーバーは、その先の機器がいないノードに BadNoCommunication、BadCommunicationError、BadTimeout などを返します（ツクラクの
  `opcua_server` も同じです）。これはそのノードについてのサーバーの答えです。そのノードへの書き込みは「機器が拒否」、値は灰色になり、
  接続とほかのノードはそのままです。接続が切れたものとするのは、サーバーが要求そのものに答えなかったときだけです。
- 切れた接続のセッションは、タイムアウトするまでサーバーに残ります。クライアントは 4 x `timeout_ms`（最低 10 秒）を求めるので、
  サーバーが古いセッションで埋まりません（ツクラクの `opcua_server` は 20 まで）。生きているセッションはサブスクリプションの要求
  （少なくとも `timeout_ms` ごとに答えが来る）で保たれます。
- `pki/` は装置の持ち物で、`logs/` や `project.local.json` と同じくデプロイで消えず、プロジェクトファイルにも入りません
  （プロジェクトファイルから信頼する証明書を仕込むこともできません）。
- 接続できない理由を調べるときは、環境変数 `HML_OPCUA_LOG=info`（または `debug`）で open62541 のログを増やせます。

### ドライバー: opcua_server（OPC UA サーバー）

タグを OPC UA の変数ノードとして公開します。SCADA や他の HMI、Python (asyncua) などの
OPC UA クライアントから読み書きでき、クライアントからの書き込みはそのままタグに反映されて
画面と他のドライバー（Modbus など）に伝わります。実装は open62541 (MPL-2.0) です。

```json
{
  "type": "opcua_server",
  "port": 4840,
  "namespace": "urn:hml:runtime",
  "folder": "Tsukuraku",
  "tags": [
    "temp",
    { "tag": "setpoint", "access": "rw" },
    { "tag": "alarm", "access": "ro" }
  ]
}
```

| キー        | 意味                                                                                              |
| ----------- | ------------------------------------------------------------------------------------------------- |
| `port`      | 待ち受けポート（既定 4840）。エンドポイントは `opc.tcp://<host>:<port>`                           |
| `namespace` | タグノードの名前空間 URI。インデックスは起動時に割り当てられます（通常 2）                        |
| `folder`    | `Objects/` 直下に作るフォルダ名（既定 `Tsukuraku`）                                                     |
| `tags`      | 公開するタグ。省略時は全タグを読み書き可で公開。要素は文字列か `{ "tag", "access": "rw" / "ro" }`（ほかの値は Modbus と同じく `ro`） |
| `security` | `sign_encrypt`（**既定**: 署名と暗号化のセッションだけ）、`sign`（署名だけのものも）、`none`（セキュリティなし。警告を出します。ネットワークの誰でも値を読めますが、**書き込みは誰にもできません**） |
| `allow_insecure_write` | `"security": "none"` のときだけ: `true` でクライアントの書き込みも許します。ネットワークの誰でもタグを、タグを通して PLC を書き換えられるようになります。既定は `false`。`--check`、デザイナー、「プロジェクトにできること」の一覧に出ます |
| `client_certs` | 受け入れるクライアントの証明書（DER。project.json からの相対）。装置の `pki/trusted/` に置いたものも加わります。**それ以外は入れません**（1 つもなければ、どのクライアントも断ります） |
| `cert_file` / `key_file` | サーバーの証明書と鍵。空なら、装置が最初の起動で `pki/own/opcua_server.der` を作ります（名前: アプリケーション URI、ホスト名、localhost、127.0.0.1）。クライアント側でこれを信頼します |
| `application_uri` | 既定 `urn:hml:runtime:server`（証明書の URI と同じにします） |
| `username` | 匿名の代わりにログインを求めます。パスワードは装置（システム設定の「ドライバー」。`project.local.json` に入ります）で設定し、project.json には書きません |

- ノード ID は `ns=<index>;s=<タグ名>`、型は bool → Boolean、int → Int64、float → Double、string → String です。
  クライアントは、この型で書き込んでください。別の型（Int64 のノードに Int16 など）の書き込みは、サーバーが
  `BadTypeMismatch` で断ります（一般のクライアントはノードの型を読んでから書くので、そのまま使えます）。
- タグの `min` / `max` の外の値は `BadOutOfRange` で断り、タグの値は変わりません（MQTT ドライバーと同じです）。そのあと画面からの書き込みと同じに確かめ（「機器に届かなかった書き込み」）、書かないものは Bad のステータスで答え、タグの値は変わりません: ランタイムが知らせるタグ、システムのページの欄、PLC が書かない行（`"access": "ro"` など）、`write_ranges` の外は `BadNotWritable`、PLC のアドレスに収まらない値（u16 の行に 70000）は `BadOutOfRange`、PLC がいないときは `BadNoCommunication`、PLC に接続したがまだ読んでいないときは `BadWaitingForInitialData`。印も操作記録の行もありません（クライアントが答えを受けます）。ログにはノードと理由ごとに 1 回出します。
- **答えは画面のスレッドを最大 1 秒待ちます。** サーバーのスレッドは書き込みを列に入れるだけで、HMI のメインループ（ドライバーの起動、停止、読み直しをするスレッド）が届いた順に書き込み、その結果をクライアントに返します。メインループが 1 秒以内に取らないとき（画面が止まっている）は `BadTimeout` を返し、その書き込みは後からも行いません。ドライバーが止まるとき（読み直し、Driver の Apply、ランタイムの停止）にまだ待っている書き込みは、すぐ `BadTimeout` を返して行いません。1024 件が待っているときは、待っているタグの書き込みがそのタグの古い書き込みと入れ替わり（古いほうには `BadTooManyOperations`）、そうでなければ 2 件以上待っているタグの古い書き込みが場所を譲ります。1024 種類のタグが 1 件ずつ待っているときの新しい書き込みには `BadTooManyOperations` を返します: 受け付けた書き込みを、別のタグの書き込みが追い出すことはありません。
- `"security": "none"` のときは、すべてのノードが読み取り専用になります（`BadNotWritable`。ノードのアクセスレベルにも出ます）。
  プロジェクトに `"allow_insecure_write": true` があるときだけ書けます。`none` は閉じたネットワークでの試し用です。書き込む SCADA にはセキュリティを使ってください。
- 読み出しはタグストアから都度取得するので、Subscription / MonitoredItem でも最新値が届きます。
- **SourceTimestamp は、PLC から値を読んだ時刻です**（読むたび。同じ値でも更新します。どの装置も読まないタグは最後に変わった時刻、変わっていなければ起動の時刻）。クライアントが読んだ時刻ではありません。ノードに書いて、次に PLC を読む前に読み返したクライアントには前の値が返りますが、この時刻で自分の書き込みより古いと分かります。ServerTimestamp は答えた時刻です。
- **値の状態コードは、HMI がその値について知っていることを表します**（いつも Good ではありません）。装置からまだ一度も読めていない（起動直後、再接続の直後）ときは `Bad_WaitingForInitialData`、装置がそのアドレスを断ったときは `Bad_DeviceFailure`、装置との接続が切れているときは `Uncertain_LastUsableValue`（最後に読んだ値）です。HMI のタグはいつも Good で、ほかのタグから作るタグ（`from`）は、元のタグのうち最も悪い状態になります。どの状態でも値は返します。
- セキュリティがあるとき、`None` のエンドポイントはエンドポイントを探すため（GetEndpoints）だけにあり、セッションには安全な通信路が要ります。
  セキュリティポリシーは mbedTLS 版の open62541 のもの（Basic256Sha256、Aes128_Sha256_RsaOaep、Aes256_Sha256_RsaPss など）です。
- SCADA や UaExpert をつなぐには、その証明書（DER）をプロジェクトに入れて `client_certs` に書き（または装置の `pki/trusted/` にコピーし）、
  クライアント側で装置の `pki/own/opcua_server.der` を信頼します。
- ポートをほかのプログラムが使っているとき（IPv4 / IPv6 の片方だけでも）は起動しません（「port N is in use: not started」）。
- 動作確認用のクライアントを同梱しています（`pip install asyncua` が必要）。

```
python tools\opcua_client_test.py                       # Objects/Tsukuraku 配下のタグを一覧
python tools\opcua_client_test.py --write speed_sp=77   # 書き込み（型はノードから自動判定）
```

## 遠隔表示と遠隔操作（VNC）

装置の画面を、PC やスマートフォンの VNC ビューアーで見て、操作できます（ネットワークからは、TigerVNC Viewer のように暗号化するもので）。
ランタイムが、VNC のビューアーから接続できる小さなサーバー（Remote Framebuffer
プロトコル、RFB 3.3 / 3.7 / 3.8、RFC 6143、Raw エンコーディング）を持っています。既定は無効です。

```json
"remote": { "enabled": true, "port": 5900, "view_only": false }
```

| キー        | 内容                                                                                             |
| ----------- | ------------------------------------------------------------------------------------------------ |
| `enabled`   | `true` で待ち受ける（既定 `false`）                                                              |
| `port`      | 既定 5900（ビューアーには `装置のアドレス:5900` または `装置のアドレス:0` と入れる）             |
| `view_only` | `true` で見るだけ（ビューアーのマウスもタッチも効かない）                                        |

デザイナーでは **プロジェクト > 遠隔表示（VNC）** で設定できます（オンにすると `"enabled": true` が入り、オフで `remote` ごと消えます）。

- **誰がつなげるかは、プロジェクトではなく装置で決めます。** パスワードは装置のシステム設定 **システム設定の「遠隔操作」** で
  設定し（6 文字以上。使われるのは先頭の 8 文字）、`project.local.json`（`"remote": { "password": … }`）に残ります。
  **そこでパスワードを設定するまでは、装置自身（127.0.0.1）からしかつなげません。**
  `project.json` に書いた `password` は使われません（ログと `--check` がそう知らせます）。プロジェクトの中身は
  作った人が知っているので、使ってしまうと、他人が作ったプロジェクトが装置をその作者に開けてしまうからです。
- 同じページで、装置側からサーバーを止めることも、見るだけにすることもできます（`project.local.json` の
  `"enabled": false`、`"view_only": true`）。プロジェクトが求める以上に開くことはできません。「Remove the password」で
  「装置自身だけ」に戻ります。変更はすぐに効き、操作ログに残ります（パスワードそのものは残りません）。
- 使われるのは、**この装置で**設定したものだけです。プロジェクトのフォルダーに付いてきた（zip、git clone）、または手で書いた
  `project.local.json` の `"remote"` は使いません（作者のパスワードで装置が開いてしまうためです）。ログ、`--check`、`--capabilities` が知らせます。
  システム設定の「遠隔操作」で設定し直してください。（装置は、自分が書いた内容を keys フォルダーの `local_settings.json` に覚えています。0.9 より前から遠隔表示を使っていた装置は、0.9 の最初の起動で、ランタイムの隣の `projects/` にあるプロジェクトの設定を引き継ぎます。それ以外（PC でフォルダーのプロジェクトを動かしている場合）は、パスワードを設定し直してください。）
- パスワードは `project.local.json` に平文で入っているので、装置のファイルを読める人には読めます。
- ビューアーに映るのは、スクリーンショットと同じ絵（画面と、その上のダイアログや画面消灯）です。ビューアーがつないでいる
  間だけ画面を取り込み、変わった所だけを送ります。
- ビューアーのクリックは、装置の画面を指で押したのと同じに扱われます（ユーザーのレベル、操作ログもそのまま働きます）。
  キーボードの入力は送られません（画面のキーボードを押してください）。
- つなげるビューアーは一度に 1 つです。接続と切断はシステムログと操作ログ（`remote`）に残ります。
- 同じアドレスからパスワードを 5 回間違えると、そのアドレスは 30 秒のあいだログインできません。ほかのアドレスのビューアーは、いつでもつなげます。
  どこからであれ 20 回続けて間違えると、1 分のあいだ、間違えたパスワードへの返事が 2 秒後ではなく 10 秒後になります。正しいパスワードはすぐに通ります。
- `project.local.json` に手で書いた 6 文字未満のパスワードは使いません（ログに出ます）。装置自身からしかつなげません。
- **押したままは、ビューアーがいなくなれば離されます。** ボタンを押している間は、ビューアーからの通信が届いている必要があります。
  3 秒のあいだ何も届かないとき（タブレットが WiFi の圏外に出た、ビューアーが固まった）や接続が切れたときは、指を離したのと同じに
  扱います。（押している間、サーバーは 1 秒ごとに小さな更新を送ります。生きているビューアーは、次の更新を求めて応えます。）
- でたらめなデータを送るビューアーは、その接続が切られるだけです（ログインの前には画面の内容を一切送りません）。
  ただし、つないだまま何も送らない相手は、ログインの前でも最大約 30 秒（あいさつの各段階で 10 秒、パスワードありでは約 50 秒）その 1 つの枠をふさぎます。画面を受け取らなくなった相手は 5 秒で切ります。信頼できない機器が
  いるネットワークには出さないでください。
- 負荷の目安: Raspberry Pi 4、480x320、動きのある画面（`projects/factory35`）で、ランタイムの CPU 使用率は
  ビューアーなしで約 7 %、TigerVNC をつないで約 13 % でした。800x480 の実機では測っていません。
- **ネットワークからのビューアーは暗号化が必須です**（VeNCrypt X509Vnc: 装置の証明書で TLS をつなぎ、その中で VNC のパスワードを確かめます）。
  TigerVNC Viewer は何も設定せずにこれを使います。使えないビューアー（RealVNC Viewer、スマートフォンの多くのアプリ）は「cannot encrypt」で断られ、
  装置自身からだけ使えます。初めてつなぐとき、TigerVNC は装置を信用するかを聞き、証明書を見せます。受け入れる前に、その `pin-sha256` を
  装置の **システム > Remote > 証明書** と見比べてください（証明書は Direct deploy と同じもので、keys フォルダーにあります）。暗号化されない
  ふつうの VNC（パスワードの確認も DES、8 文字と弱い）は装置自身（127.0.0.1）だけのものです。
  たとえばパスワードを設定せず、SSH のトンネル越しに使います:
  `ssh -L 5900:127.0.0.1:5900 <user>@<装置>` を実行したまま、ビューアーで `localhost:5900` につなぎます。
- 確認は、テスト内の小さなクライアントで行っています（認証の値は OpenSSL の結果と比べています）。
  TigerVNC Viewer 1.16.2（Windows）で、パスワード付きの接続と画面の表示を確かめました。ビューアーからのクリックと、ほかのビューアーは未確認です。暗号化した接続（VeNCrypt）はテスト内の TLS クライアント（mbedTLS）で確かめており、TigerVNC 自身ではまだ確かめていません。

## PLC が答えないとき

ドライバーと PLC や機器の通信が 3 秒以上切れていると（最初からつながらない、ケーブルが抜けた）-
つながっていてもその接続でまだ機器を読み終えていないときも（起動直後、再接続のたび: 値は前のままです）-、プロジェクトが何もしなくても、
どの画面でもそれが分かります:

- 右上に赤い印「⚠ 通信できません: modbus_tcp」（ドライバーの名前。3 つ以上あるときは「a, b (+2)」。システム画面の言語。文の幅だけの 1 行で、画面の幅の 60 % まで。それより長い文は 2 行目に続け、さらに長い分は「...」で切ります。つながっていて、その接続で初めて機器を読んでいる間は「⚠ 接続済み、読み込み中: modbus_tcp」 - 大きな map は時間がかかります。読む前にまた切れた接続は「通信できません」）。project.json に `"comm_warning": false`
  と書くと出しません（ドライバーの `status_tag` で自分のランプを出すプロジェクト向け）。**印はたためますが、消せません**: 印に触れると、下のオレンジ色の印と一緒に、同じ角の小さな記号（⚠。問題が複数あるときはその数も）にたたみます。記号に触れるとまた開きます。触れた操作は下の画面には届きません。たたんでいても、新しい問題が起きると自分で開きます（別のドライバーが切れた、書き込みが届かなかった、戻った通信がまた切れた。一覧が短くなっただけでは開きません）。問題が続いている間は、10 分たつとまた開きます（project.json の `"comm_warning_reopen_min": 30` で変えられます。0 = 新しい問題が起きたときだけ）。たたんだ状態は画面を切り替えても保ちます（再起動すると元に戻ります）。開いた表示は 10 秒たつと自分でたたみ、印が残ります。新しい問題で勝手に開いた行が、その下の部品（隅のボタン）を押すつもりの 1 回を取っていたためです。
  画面の `alarm_banner` がそのドライバーの「通信できません」アラーム（下記）を表示しているときは、同じ文を横に並べません。記号だけを出します（記号に触れると文が出ます）。ランタイム自身の画面（システム設定とログイン画面）では、記号はヘッダーの中の決まった場所に出るので、ボタンを隠しません。文は、記号に触れたとき、またはその画面を表示中に新しい問題が起きたときに、ヘッダーの下に開きます。 ランタイム自身の画面（システム設定、ログイン画面）では、開いた行は 6 秒でひとりでに畳まれます（ヘッダーの記号は残ります）。そこでは操作中のものに重なるためです。タップは行ごとに受けます。短い行の横をタップすると、その下にあるものに届きます。プロジェクトの画面にも、`comm_badge` の部品で同じ置き場所を作れます（部品の表を参照）。記号はそこに描かれ、開いた行はその下に出ます。右上の角はあきます。
- そのドライバーのタグによる表示は、すぐに薄く表示します（そのドライバーのタグとは、そのドライバーを機器とするタグ: `map` の行、MQTT の `subscribe`（1 つのタグは 1 つの機器: project.json）。PLC に書くだけ（`"access": "wo"`）のタグはその PLC のタグ、`publish` するだけのタグはどのドライバーのタグでもありません。数値、文字、バー、スイッチのほか、`bind.bg_color` / `text_color` / `border_color`、`visible`、`enabled`、`animate` の `when`、そのタグと比べる条件で作ったランプも。タグを自分で読むウィジェット `chart`、`trend`、`bar_chart`、`xy_chart`、`table`、`datetime_input`、`recipe_table` も）。古い値を今の値と見間違えないためです。
  新しい接続でドライバーが機器を読み終えると元に戻ります（読み取りを 1 周。OPC UA クライアントはすべてのノードの値）。「薄く」は、色を灰色に寄せる表示です。背景や画像のあるウィジェットは透けません（「NORMAL」のランプに重ねた「HIGH」のランプの下が見えることはありません）。文字や線だけのものは、あわせて淡く描きます。 グレーの度合いは控えめです（グレーへ 30 %。文字だけの部品はさらに 80 % の濃さ）。古い値の部品の文字は読めるように保ちます。文字と背景のコントラストが 4.5 : 1 に届かないところは、文字を白か黒に寄せ、足りなければその部品の背景を反対に寄せます（選択行のオレンジに白文字は、暗い文字になります）。古い値で、かつ無効の部品は、薄くせずそのままの濃さで描きます。古い値のボタン（文字が値のボタンも）は 1 つの見た目で描きます: 濃い灰色に明るい縁、白い文字。機器が応答するまで、ボタン自身の色は使いません。古い値の部品にはどれも、専用の印も付きます。マゼンタの破線の縁と、左上の角の「?」です（24 px より小さい部品は角だけ）。灰色の画面（ISA-101）でも、古い値のボタンを、灰色の普通のボタンと取り違えません。色だけに頼る印でもありません。マゼンタはほかには使わないので、プロジェクトの色にも使わないでください。
- タグ `sys.comm.down`（切れているドライバーの数）と `sys.comm.drivers`（その名前）。プロジェクトのアラームやランプに使えます。これらと、プロジェクトが読むランタイムのほかのタグ（`sys.alarm.*`、`sys.screen`、`sys.recipe.*`、`sys.user.*`、`sys.login.user`、`sys.health.*`、時計）は、タグを書ける所ならどこでも使えます: バインド、データログのグループ、アラーム、スクリプトを起動する `tags`。
- **ドライバーごとのアラーム**（プロジェクトに `alarms` があるとき。`"alarms": {}` だけでもよい）: ドライバーの通信が 5 秒切れたままだと「通信できません: <ドライバーの名前>」（名前は `comm.<ドライバーの名前>`、重大度は `critical`）が発生し、戻って 5 秒たつと復帰します。切れたり戻ったりを繰り返す回線でも、アラームは 1 件です（フラッドになりません）。プロジェクトのアラームと同じ扱いです: アラーム一覧、バナー、履歴、音、メール、確認。ドライバーに `"comm_alarm": false` と書くと出しません。`"comm_alarm": { "severity": "warning", "message": "@plc_lost", "delay_ms": 10000, "clear_delay_ms": 0, "ack": false, "shelvable": true, "equipment": "Line 1", "first_out": "line1", "procedure": { ... } }` と書くと、書いた項目だけ変わります（アラームの項目と同じキー。重大なアラームは、`shelvable` を書かない限りシェルビングできません）。見ているタグは `sys.comm.lost.<ドライバーの名前>`（1 = 今つながっていない）。通信のあるドライバーすべてにあります: Modbus、SLMP、FINS、S7、EtherNet/IP、MQTT、OPC UA クライアント。`comm_warning` が false で、ドライバーにこのアラームもないとき（通信が切れてもどこにも出ない）は、`--check` とデザイナーの問題一覧が知らせます。
- **ドライバーの名前**（バッジ、`sys.comm.drivers`、`comm.<ドライバー名>`、`sys.comm.lost.<ドライバー名>`、System > Driver のページ、機器が project.local.json に残すそのドライバーの設定で使います）は ID です: `"name"`、なければ種類名です。`"name"` のないドライバーが種類ごとに 1 つだけの古いプロジェクトはそのまま動きます。同じ名前のドライバーが 2 つある（`"name"` のない同じ種類が 2 つ、または同じ名前を 2 回書いた。オフのものも数えます）のは `--check` の問題です（デザイナーの問題一覧にも出ます）: ドライバーごとに別の `"name"` を付けてください。そのような 0.11.0 のプロジェクトが更新した機器で動き続けるときは、同じ名前の 2 つめのドライバーは起動しません: そのタグは薄く表示され、書き込みは断られ、バッジに `Not started: modbus_tcp - two drivers named 'modbus_tcp': open the project in the designer and save it` と出ます。機器が名前ごとに残す設定は、その名前の最初のドライバーだけに使います（どのドライバーにも合わない設定はログに出ます）。デザイナーで保存すると、`"name"` のないドライバーと、前のドライバーと同じ名前のドライバーに、0.11.0 が動かしていた名前を書きます（種類名、そのあとはファイルの順に `<名前>#2`、`<名前>#3`。オフのものも数えます）。これでプロジェクトは正しくなり、機器の設定（`modbus_tcp#2`）、`sys.comm.lost.modbus_tcp#2`、「通信なし」のアラームは同じドライバーのままです。どのドライバーにもない名前の `sys.comm.lost.<名前>#2` を使うプロジェクトには、`--check` がドライバーに名前を付けるよう助言します。デザイナーはドライバーを作るときに名前を付けます: 種類名、同じ種類の 2 つめは `<種類名>2` です。
- **動いていないドライバー** - 設定が使えない（`device` も `host` もない `modbus_rtu`、そういう設定での Driver の Apply）、または起動できなかったもの - は、理由付きの「通信なし」として示します: 「⚠ line: 開始していません: 設定が使えません」（アドレスが範囲外のものと同じ: 「開始していません: unit_id 300 は範囲外です (0 .. 255)」）、そのタグはグレー、それに付いたアラームは「確認できていない」、そのドライバーの「通信なし」アラーム、`status_tag` は 0、そのタグへの書き込みは断ります（「Not sent: <タグ> (no connection)」）。以前は通信が正常なように見えていました。
- **つながっている PLC が値を返さないタグ**（読み出しを拒否された = PLC にない、または読ませないアドレス: Modbus の例外、FINS と SLMP の終了コード、S7 の項目や要求のエラー、EtherNet/IP のステータス、OPC UA サーバーの不良ステータスやないノード。一度読めたあとでも同じ。または、ドライバーが全体を 2 回読んでも値が来ない。OPC UA は 10 秒）も同じく薄く表示し、印に「値がありません: <タグ>」と出します。同じ回線のほかのユニットが応答しているのに応答しない Modbus ユニットのタグ（印はユニットを示します: 「line unit 2: 応答なし」）も、次に読めるまで同じです。そのタグを `tag`、`value_tag`、`suppress_tag` として見ているアラームがあれば「監視できないアラーム: n」（アラームごとにログに一度、タグ `sys.alarm.unchecked`）。通信が切れている（3 秒以上）ドライバーのアラームも同じく数えます（ログにはまとめて 1 行）。ほかに出すものがない `alarm_banner` と `alarm_list` は、「No alarms」の代わりに「監視できないアラーム: n」と出します（`"comm_alarm": false` で、印をたたんでいる、または出していないときも）。タグ `sys.comm.no_value`（数）と `sys.comm.no_value_tags`（先頭の名前）。以前は初期値（または最後に読めた値）のまま正常な値として表示され、アラームは出ませんでした。
- **古い値** - 周期で読む PLC ドライバー（Modbus、SLMP、FINS、S7、EtherNet/IP。購読に keep-alive がある MQTT と OPC UA クライアントは除く）がつながっているのに、1 周を読み終えないまま `poll_ms` の 5 倍（最低 2 秒。速い `poll_ms` で一瞬遅れただけでは薄くしません）を過ぎたとき、または最後の 1 周にそれより長くかかったとき - 書き込みが続いて読む時間がない、または機器の応答が遅い - そのタグも同じく薄く表示し、そのタグのアラームは監視できないものとして数え（ログにはまとめて 1 行）、印に「<ドライバー>: 値が古い（最後に読んだのは N 秒前）」と出します。タグ `sys.comm.old`（そうなっているドライバーの数）。ユニットが複数ある Modbus（シリアル回線、TCP のゲートウェイ）では、ユニットごとに、そのユニットの最後の完全な読み込み（その行を 1 周ですべて読んだ）からの時間で決めます - 答えないユニットを待った時間は数えないので（そのユニットを 1 回読み終えるごとに `timeout_ms` 1 回分まで）、黙ったユニットのせいでほかのユニットの値が古くなることはなく（黙ったユニットがいくつもあって、その時間切れで 1 周が長くなるときは古くなります: 答えているユニットの値が本当にそれだけ古いためです）、答えないユニットは「返事なし」で、古いとはしません。印はユニットを示し（「<ドライバー> unit 2: 値が古い（最後に読んだのは N 秒前）」）、`sys.comm.old` は今までどおりドライバーの数です。1 周そのものが遅いときは答えているユニットがすべて古くなります。書き込みは止めません - 書き込みが先で、原因であることが多いためです。間に合って読み終えた最初の 1 周で戻ります（上限 2 秒で 1 周 1.5 秒なら古くなりません: 点滅しません）。書き込みではなく 1 周そのものが遅いときは、1 周にかかる時間と対処をログに一度出します:「1 周に N 秒かかる - poll_ms を大きくする（上限は poll_ms の 5 倍）か、読む行を減らす」。シリアルポートの Modbus RTU / ASCII は、`--check` がボーレートと行の数から前もって知らせます（回線の時間だけ - 機器の応答時間はその上に加わります）。以前はこのような値も正常な値として表示されていました。

`--check` とデザイナーのプレビューでは出ません（どこにもつながないため）。

### 機器に届かなかった書き込み

書き込みが届かなかったときは、ログだけでなく、その下のオレンジ色の印でも知らせます:

- 「⚠ 書き込めませんでした: run (通信できません)」 - 通信が切れている機器のタグに対するボタンの `set` / `toggle` / `inc` / `dec` は
  断ります。ウィジェット（スイッチ、スライダー、入力欄）の書き込みも同じです。書き込みは、タグの機器（project.json: 1 つのタグは 1 つの機器）が PLC のドライバー（Modbus、SLMP、FINS、S7、EtherNet/IP、OPC UA クライアント）のときにそこへ行きます。MQTT の `publish` / `subscribe` や OPC UA サーバーは書き込みを受けません。MQTT にも出す PLC のタグは、ブローカーではなく PLC がいない間に断り、MQTT に出すだけか受けるだけの HMI のタグは自由に書けます。薄く表示するかは別です（上記）: MQTT の `subscribe` で受ける値はブローカーがいない間、薄く表示します。タグの値は変わらず（PLC に届いたかのように新しい値を表示しません）、ウィジェットは元の値に戻ります。通信がない間のスクリプトの
  書き込みはドライバーが捨て、同じように名前を出します。「(機器が拒否)」: PLC が書き込みにエラーで答えた（Modbus の例外、
  終了コード）。「(応答なし)」: 書き込みへの応答が来なかった。機器が何を持っているかはわかりません。PLC が読むタグは最後に読んだ値のまま（書いた値は表示していません。0.11.0 までは次に読むまで「値がありません」でした）、書き込むだけのタグ（`"access": "wo"`）は書いた値です。「(アドレスに収まりません)」: アドレスに収まらない値をドライバーが送らなかった（どれだけ外れたかはログに出ます）。通信が切れたときにドライバーの送信待ちにあった書き込みも名前を出します（「(通信できません)」。その前の書き込みや読み込みに機器が答えなかったときは「(応答なし)」）。待っている書き込みが多すぎて押し出された書き込みも同じです（「(送信待ちが多すぎます)」）。10 秒で消えます。画面からの書き込み（ウィジェット、ボタンの `set` / `toggle` / `inc` / `dec`、ポップアップの `set`、日時の部品、スケジュールの動作）と、スキャナーの `tag` に入るコード、システム > タグで書く値は、タグが変わる前に、どれも同じ決まりで確かめ、書いても断っても操作記録に 1 行残します（「(not written: ...)」。機器への書き込みは、タグがすでにその値でも残します - 送ったので）。次のときも断ります: 接続した後まだ PLC を読んでいない（「(まだ読み込んでいません)」。ランプは点いています）、map の行が書かない - `"access": "ro"`、Modbus の入力、SLMP のワード内ビット -（「(書き込めないタグ)」）、`write_ranges` の外（「(write_ranges の範囲外)」。Modbus だけでなくどの PLC のドライバーでも）、アドレスに収まらない値（「(アドレスに収まりません)」）、ランタイムが知らせるタグ（`sys.screen`、`sys.alarm.*`、`sys.user.*` など。「(書き込めないタグ)」）、タグが受け付けない `set` の値（「(値が不正です)」。入力欄と日時の部品は、代わりに赤い注意で知らせます）。レシピと転送も同じように確かめます: 断られる項目が 1 つでもあるレシピは、どの項目も書きません（`sys.recipe.status` に項目と理由が出ます。印は出しません）。書かれない転送先への転送は、印を 1 回出し、転送元が変わったらもう一度出します。MQTT からの指令と OPC UA クライアントの書き込みも同じに確かめますが、印も操作記録の行もありません: パネルの前の人は何もしていません - クライアントには Bad のステータスで答え、MQTT はログに出します。
- 押している間だけ ON にするボタン（`on_release`）の OFF が、どんな理由でも送られなかった（通信できない、まだ読んでいない、拒否、応答なし、アドレスに収まらない、書き込めない）: 「⚠ 書き込めませんでした: jog (機器が拒否)」を、そのタグへの書き込みが届くか、PLC を読んで OFF だとわかるまで出したままにします。下を見てください。

この印は `"comm_warning": false` でも出ます。赤い印と同じく、触れるとたためます。

### 押している間だけ ON にする指令（寸動、インチング）

`on_press` で ON、`on_release` で OFF を書きます。指を置いている間に何が起きても、ランタイムは OFF を書きます:

- **指の下からボタンがなくなった** - 無効になった（`bind.enabled`、ログアウト後の `level`）、非表示になった、画面が切り替わった、
  ポップアップが閉じた、画面を作り直した（F5、`reload`）、ランタイムが止まる（Esc、`exit`、デプロイ、再起動）: その `on_release` を
  すぐに 1 回だけ実行します。このとき実行するのはタグを書くアクション（`set`、`toggle`、`inc`、`dec`）と `script` だけで、
  画面を変えるものは実行しません。止まるときは、ドライバーを閉じる前に、待っている書き込みを最大 1 秒送ります。
- **押している間に通信が切れた**（切断になるタイムアウトも同じ）: やりかけのことは捨てます。OFF も同じです。
  送れなかった離した指令は覚えておかず、「書き込めませんでした: jog (通信できません)」の印を出したままにし（下）、通信が戻っても送りません - 接続は戻ったが PLC をまだ読んでいない間に離したときも同じです。再接続は起動直後と同じです。どの PLC ドライバーでも（Modbus TCP / RTU / ASCII、SLMP、FINS、S7、EtherNet/IP、OPC UA クライアント）、接続のたびに、まずその接続で map 全体を読みます - 読み取りを 1 周。OPC UA クライアントはサブスクリプションを作ったあと、すべてのノードの値を読みます。それまでは何も書かず（「書き込めませんでした: <タグ> (まだ読み込んでいません)」。押しボタンの OFF も同じ）、ハートビートも待ち、値は通信がないときと同じに薄く表示します（3 秒たつとバッジ「接続済み、読み込み中」。`sys.comm.lost.<ドライバー>` は 1）。読んだ値を正とし（PLC がまだ ON なら、タグも ON を表示します。その間にほかの局が書いた値も）、そのあと HMI が自分から何かを送ることはありません。遅れて送った OFF は、その間にほかの局や PLC のプログラムがしたことの上に重なってしまうからです。（0.10.0 までは覚えておき、再接続のときに最初に送っていました。このリリースまでは SLMP、FINS、S7、OPC UA クライアントは接続が戻るとすぐ、PLC を読み直す前に書き込みを受け付けていました: `inc` が、その間にほかの局が設定した値の上に、古い値に 1 を足した値を書いていました。）
- **PLC が OFF を拒否した**（Modbus の例外 06「ビジー」など、SLMP と FINS の終了コード、S7 と EtherNet/IP と OPC UA のエラー）、または応答しなかった: すぐに「書き込めませんでした: jog (機器が拒否)」（「(応答なし)」）の印を出し、送れなかったほかの OFF と同じに出したままにします（下）。送り直しはしません。どうするかはオペレーターが決めます（もう一度押す）。（応答のない書き込みを通信の切断として扱うドライバー（Modbus TCP、SLMP、FINS、S7、EtherNet/IP）は、そこで接続を切ります。上と同じです。）
- **ドライバーを起動し直した**（システム設定の「ドライバー」の「適用」）: 押されているボタンを先に離し、ドライバーが止まる前にその OFF を送ります（最大 1 秒）。送れなかった OFF は、新しいドライバーに引き継ぎません。（画面の作り直し、F5 では、ドライバーはそのままです。）
- **通信がなくて書かなかった押下**（「書き込めませんでした: jog (通信できません)」）: 通信がない間は、離した指令も同じように断ります。それまでに通信が戻っていれば、ほかの書き込みと同じように書きます。
- **送れなかった OFF の印 - 決まりは 1 つ:** PLC に届かなかった理由が何でも（通信できない、接続したがまだ読んでいない、機器が拒否、応答なし、アドレスに収まらない、書き込めない、接続が切れたときや機器が答えなかったときに送る順番待ちから外れた）、「書き込めませんでした: jog (...)」を出したままにします - PLC はまだ ON のままかもしれないので、10 秒では消しません。消えるのは、そのタグへの書き込みが届いたとき、そのタグを PLC から、今の接続で、OFF より後に**読んで** OFF の値だったとき（PLC がその値を持っている - 誰が切ったかは問いません: PLC のプログラム、別の操作盤）、F5 のあとそのタグを書く押しボタンの `on_release` がなくなったとき、システム設定の「ドライバー」の「適用」のあとそのタグを書くドライバーがなくなったときです。読んだ値は印を消すだけで、HMI が何かを送ることはありません。
- **本当の守りは PLC の中にあります**: 通信の切断、HMI の停電、異常終了、固まった画面、抜けたままのケーブルは、HMI では防げません。PLC は OFF が届くことを当てにしてはいけません。
  **PLC に通信の監視（ウォッチドッグ）、つまり[ハートビート](#ハートビート)を入れてください。** HMI が数を数え上げ続け、数が変わらなくなったら、PLC のプログラムが
  押している間の指令をすべて落とします。押している間の指令で人がけがをしうる場所では、配線したイネーブル装置を使ってください。

**誰も押していないのに PLC が寸動している。** 押しボタンには、PLC の「寸動中」を表すタグを、書き込み先とは別に指定できます。書き込むだけの機器でも、そのタグをほかから読めれば使えます（`held_feedback`）:
```json
{ "type": "button", "text": "JOG +", "on_press": { "action": "set", "tag": "jog_fwd", "value": true },
  "on_release": { "action": "set", "tag": "jog_fwd", "value": false }, "held_feedback": "jog_active" }
```

誰もボタンを押していない（同じタグを指定したボタンのどれも押されていない）のに `jog_active` が 2 秒 ON のままなら、アラーム `held.jog_active`「jog_active が ON のままです（ボタンを誰も押していません）」（critical）を出します。再接続のあとだけでなく、いつでも確かめます。タグが OFF になったら解除します。ボタンをもう一度押しても解除しません。タグに値がない間は、出しも解除もしません: 通信が切れた瞬間から（その前の値は、いまの PLC の値ではありません）再接続のあとに機器を読み終えるまでと、機器が値を返さない間です（そのアラームは「確認できない」に数えます）。画面を読み込み直すたびに（F5）、画面を読み直します。`{ "tag": "jog_active", "after_ms": 3000 }` で時間を変えられます。`"enabled": false` にすると、タグを残したまま確かめなくなります（別の操作盤からも寸動する現場向け）。`alarms` の設定が要ります: ないとき、タグが未定義のとき、部品に `on_press` と `on_release` がないときは `--check` が知らせます。これはオペレーターへの知らせです。機械を止めるのは、やはり PLC の監視（[ハートビート](#ハートビート)）です。

### ハートビート

PLC のドライバー（Modbus TCP / RTU / ASCII、SLMP、FINS、S7、EtherNet/IP、OPC UA クライアント）は、設定にタグを書くとハートビートを書きます:

```json
{ "type": "modbus_tcp", "host": "192.168.0.10", "heartbeat_tag": "hmi_beat", "heartbeat_ms": 1000, "write_ranges": ["holding:90-90", "coil:0-15"],
  "map": [ { "tag": "hmi_beat", "area": "holding", "addr": 90, "access": "wo" }, { "tag": "jog_fwd", "area": "coil", "addr": 3 } ] }
```

| キー | 値 |
| --- | --- |
| `heartbeat_tag` | プロジェクトの `int` のタグ（`float` でも動きます）。書かなければハートビートはありません。このドライバーの `map` に、書き込むワード（`rw` か `wo`）として、`write_ranges` の中に割り付けます - ビットではなくワード（ビットでは 1 のままになります） |
| `heartbeat_ms` | 数え上げる間隔: 1000 ms（既定）、100 〜 60000 |

- 値は 0, 1, 2 … と数え、32767（どの PLC の 16 ビットのワードにも入る数）の次は 0 に戻ります。タグの `max` がそれより小さければ `max` の次で戻ります。`bool` と `string` のタグは使えません。
- **数えるのは HMI のメインループ**で、ドライバーのスレッドではありません: 画面が固まればハートビートも止まり、PLC が気づけます。止まっていたループは、動き出したときに 1 回だけ書きます（遅れを取り戻そうとはしません）。
- ドライバーのいつもの書き込みの道筋で、タグのアドレスに書きます - 接続していて、その接続で PLC を読み終わってからだけです: 起動直後には書かず、再接続のために取っておくこともしません。再接続のあとは、PLC を読み直してから打ち始めます。操作履歴には残りません（人の操作ではないため）。
- PLC が断ったとき（返事がない、値がアドレスに入らないときも）は、ログとオレンジのバッジで 1 回だけ知らせ、拍ごとには知らせません。書き込みは拍ごとに続け、PLC がまた受け取ったあとで断られたら、また知らせます。接続が切れたことは赤いバッジが知らせ、ログはハートビートが止まったことを 1 回書きます。
- `--check` とデザイナーの問題一覧（ドライバーのページに 2 つの欄があります）は、タグがない、`bool` か `string` のタグ、このドライバーが書かないタグのときに知らせます。`--check` は行が `write_ranges` の外のときも知らせます。押している間のボタン（`on_press` / `on_release`）があってハートビートのないプロジェクトには、`--check` が助言します。

**PLC 側**: HMI だけが ON にしてよいものを落とす見張り（ウォッチドッグ）です。ラダーで書くと、この順で（N × `heartbeat_ms`。N は 3 以上 - ネットワークが混んでいるときや読み取りの一巡が遅いときは拍が遅れます）:

```
|-[ HMI_BEAT == LAST_BEAT ]--------------( TON T_HB  N x heartbeat_ms )-|   変わらない: タイマーが進む（新しい値でそのスキャンだけリセット）
|-[ HMI_BEAT <> LAST_BEAT ]--------------[ MOV HMI_BEAT LAST_BEAT ]-----|   見た値を覚える
|-[ T_HB.Q ]-----------------------------( SET HMI_LOST )---------------|   N 拍来ない: HMI がいないか固まっている
|-[ HMI_LOST ]---------------------------( RST JOG_FWD ) ( RST JOG_REV )-|   HMI の押している間・寸動の出力をすべて落とし、軸を止める
```

`HMI_LOST` は、人がリセットするか、拍がしばらく来続けたらリセットします - 機械に合わせてください。**HMI 自身の決まりが役に立つのは、HMI が接続していて動いている間だけです**: 押している間のボタンの OFF は HMI が送ります（[上](#押している間だけ-on-にする指令寸動インチング)）。HMI が異常終了した、固まった、電源やケーブルが抜けたときに ON を戻せるのは PLC だけで、それに気づく手段がハートビートです。

## 画面消灯（スクリーンセーバー）

操作がないまま一定時間が経つと画面を消します。

```json
"screen_saver": { "after_s": 600, "wake_on_alarm": true, "logout": false }
```

| キー            | 内容                                                                 |
| --------------- | -------------------------------------------------------------------- |
| `after_s`       | 操作がないまま消すまでの秒数（既定 0 = 消さない）                     |
| `wake_on_alarm` | 新しいアラーム（発生、未確認）で点ける（既定 `true`）                  |
| `logout`        | 消えたらログアウトする（既定 `false`）                                |

- 消灯中は、画面、ポップアップ、ダイアログの上に黒い層を出し、バックライトを消せる表示器では消します
  （Linux: `/sys/class/backlight/*/bl_power`、なければフレームバッファのブランク。どちらも使えない表示器、
  PC では黒い画面にするだけです）。
- **点けるためのタッチでは何も押されません**（そのタッチは最後まで黒い層が受け取ります）。
- **暗い間は何も描きません。** 黒い画面を描いたあとは、値やアニメーションが変わっても描き直さないので、描画の CPU は 0 です。
  点けたときに、そのときの画面全体を描きます。
- 点くのは、タッチ、新しいアラーム（`wake_on_alarm`）、`sys.screen.off` だけです。スクリプト、スケジュール、動作で画面が切り替わっても
  暗いままです（アラームで画面を切り替える場合は、アラームのほうで点きます。`"wake_on_alarm": false` なら暗いまま）。
- タグ `sys.screen.off`: 消灯中は 1。1 を書くとすぐに消え、0 で点きます（「画面を消す」ボタンなど）。
- 装置のシステム設定 **システム設定の「画面」** で時間を変えられます。変えた値は `project.local.json`（`"screen_saver": { "after_s": N }`）
  に残り、プロジェクトの値と同じに戻すと消えます。デプロイでは上書きされません。

## フルスクリーン（PC で動かすランタイム）

Windows（と Linux のデスクトップ）では、ランタイムはプロジェクトの大きさのウィンドウで開きます。**システム設定の「画面」> 表示** で
**フルスクリーン** に切り替えられます（`F11` でも切り替わります）。

- プロジェクトの大きさはそのままで、縦横比を保って画面いっぱいに拡大します（形が違う所は黒い帯）。配置はやり直さず、クリックやタッチは
  見えている所に当たります。
- 選んだものは、この PC のこのプロジェクトの `project.local.json`（`"window": { "fullscreen": true }`）に残り、次の起動もその形になります。
  デプロイでは上書きされません。
- コマンドラインの `--fullscreen` / `--window`（`hml_runtime.json` の `"args"` でも）は、選んだものより優先します。必ずフルスクリーンで
  起動したい展示用の PC などに。フルスクリーンで起動したとき（残した選択、または `--fullscreen`）、プロジェクトに `users` があれば、`F11`（ウィンドウへ）と `Esc` はシステム設定を開けるユーザー（`system_level`）だけが使えます。キーボードがあれば誰でも `F11` の後の `Esc` で HMI を終了できたためです。`users` がなければ制限はありません。
- 画面より大きいプロジェクトは、縦横比を保って小さくしたウィンドウで、タイトルバーが画面に入るように開きます。
- ウィンドウは、前に動かした場所（`"window": { "x", "y" }`。ランタイムの終了時に残ります）に開きます。その画面がなければ
  最初の画面に出します。フルスクリーンはウィンドウのある画面に出ます。別のモニターに出すには、ウィンドウをそこへ動かしてから `F11`。
- Windows で `hml_runtime.exe` をダブルクリックしたときは、コンソールを出しません。起動できないとき（プロジェクトがない など）は理由をメッセージボックスで出します。
- Raspberry Pi のコンソール（fbdev / drm）では出ません。もともと画面全体に出ているためです。

## 日付と時刻

ランタイムは装置の日付と時刻を 3 つの文字列のタグに持ちます。スクリプトなしで画面に時計を出せます:
`sys.date`（`2026-11-22`）、`sys.time`（`13:05:07`）、`sys.datetime`（`2026-11-22 13:05:07`）。その地域の時刻で、毎秒変わります。

```json
{ "type": "label", "bind": { "text": "sys.datetime" } }
```

- 別の形（`13:05`、曜日つき）: プロジェクトの文字列のタグと、周期のスクリプト `tag.clock = os.date("%H:%M")`。
- `--check --render` は実行した時刻を描きます。`--set "sys.datetime=2026-11-22 08:30:00"` で決まった時刻を描けます（タグごとに `--set` します）。
- `sys.idle_s`（数）は、最後に画面に触れたか、キーを押してからの秒数です。触れると 0 に戻ります。これを見るスクリプトで、触れたら自動デモを止めたり、しばらく操作がなければ最初の画面に戻したりできます。

## 画面に出す日付と数値の書式（`locale`）

日付と小数の書き方は国によって違います。`locale` で、作業者が読むものと打つものの書式を決めます。

```json
"locale": { "date": "dmy", "decimal": "," }
```

| キー | 値 |
| --- | --- |
| `date` | `"ymd"` 2026-11-28（既定）／ `"dmy"` 28.11.2026 ／ `"mdy"` 11/28/2026 |
| `decimal` | `"."`（既定）／ `","` |

- **変わるもの**: 時計（`sys.date`、`sys.datetime`、システム設定画面のヘッダー）、アラーム一覧、ログの表、トレンド、スケジュールの
  ページ、メール（`{time}`）の時刻。タグに連動したラベルと数値表示、表、メーター、トレンド、XY グラフ、レシピの表の数値。数値の入力（数字キーボードの小数点が
  その書式になり、ピリオドで打っても読みます）。
- **変わらないもの**（どの装置でも同じ形。ある装置のファイルを別の装置で読めるようにするため）: データベースと CSV、ファイル名、
  タグの値、Lua から見える値、`project.json`、`datetime_input` がタグに書く値。
- まだ対応していないもの: `datetime_input` のローラーの並び、12 時間制。
- デザイナーでは、プロジェクト タブ >「日付と数値の書式」で設定します。

## バーコード / カードリーダー（`scanner`）

キーボードとして動く読み取り機（USB HID。ほとんどのバーコードリーダーと、多くのカードリーダー）を、フォーカスがどこにあっても読みます。
速く打たれた文字（文字の間隔が `gap_ms`、既定 50 ミリ秒以内。人が打つのはもっと遅い）で、`min_length`（3）文字以上、Enter で終わったもの
（`"end": "timeout"` なら間が空いたら終わり）を読み取りとみなします。`sys.scan.code`（と `tag`）に入り、`sys.scan.count` が回数を数え、
`on_scan` の動作が起きます:

```json
"scanner": { "tag": "lot", "on_scan": [ { "action": "call", "fn": "data_log.sample", "arg": "lots" } ] }
```

読み取り機は英語配列のキーボードとして送る設定にしてください（Linux では、ランタイムがキーボードのキーを自分で読みます）。フォーカスのある
入力欄にも、今までどおりキーは届きます。デザイナーでは、プロジェクト タブ >「バーコード / カードリーダー」。

**IC カードリーダー（PC/SC）。** `"pcsc": true` にすると、PC/SC の読み取り機（Sony PaSoRi RC-S380、ACS ACR122U など）も見張ります。
読み取り機に置いたカードの番号（FeliCa の IDm、MIFARE / ISO 14443 の UID）を、置くたびに 1 回読み、打たれた番号と同じ流れで扱います
（ユーザーのカードならログイン、それ以外は読み取り）。あとからつないだ読み取り機も見つけます。Windows は winscard（Windows に入っています）、
Linux は装置に `pcscd` と `libpcsclite1` を入れてください（ランタイムは起動時に pcsc-lite を読み込みます。ログに `pcsc: <読み取り機>`
か、使えない理由が出ます）。

**カードでログインする。** `users` と読み取り機があれば、カードをかざすと、そのユーザーでログインします（ログイン画面でも。そのあとは
行こうとしていた画面へ進みます）。カードの番号は読み取りとしては扱いません（画面にもログにもタグにも出しません）。カードの登録は装置で:
システム設定 > ユーザー でユーザーを押し、**カードを登録** を押して 30 秒以内にカードをかざします（**カードを外す** で外せます）。
project.json のユーザーの一覧に `"card": "<番号>"` と書くこともできます。番号は、PIN と同じく、ソルト付きの要約だけを保存します。
1 枚のカードは 1 人のものです。カードだけでログインできるのは `users.card_max_level`（既定: `system_level` の 1 つ下）までで、それより上の
ユーザー（システム設定を開ける人）は PIN でログインします（なくしたカードや複製されたカードで、システム設定が開かないようにするため）。
操作ログには `login (card)`、`card registered`、`card removed`、断ったカードが残ります。
**だれのカードでもないコードは遅くします。だれも締め出しません。** 装置には、間違ったカードとバーコードの区別がつきません
（カードでないコードは、ふつうの読み取りです）。ロックにすると、バーコードを読む現場が自分のカードをロックし、間違ったカードを
かざすだけでほかの人を締め出せてしまいます。そこで、カードを持つユーザーがいるあいだは、そういうコードを 20 個まではすぐに扱い、
そのあとは 2 秒に 1 個だけ調べます。そのあいだに読んだものは順番を待ちます（32 個まで。カードも同じです。それを超えた分は
捨てます）。カードでログインしても回数は戻りません。PIN でのログインはいつもどおりです。操作ログと `security.log` には
`card login slowed` と個数を残します（コードそのものは残しません）。カードを使わないプロジェクトでは、何も遅くなりません。

## スケジュール（時刻で動作を実行する）

決まった時刻に、画面のボタンと同じ動作（アクション）を実行します。始業時に運転の許可を入れる、夜に照明を切る、
決まった日に点検の画面を出す、といった使い方です。

```json
"schedules": [
  { "name": "start",   "at": "08:00", "days": "weekdays", "do": { "action": "set", "tag": "run_enable", "value": true } },
  { "name": "stop",    "at": "17:30", "days": ["mon", "tue", "wed", "thu", "fri"],
    "do": [ { "action": "set", "tag": "run_enable", "value": false }, { "action": "goto", "screen": "main" } ] },
  { "name": "report",  "at": "23:59", "catch_up": true, "do": { "action": "script", "name": "daily_report" } },
  { "name": "service", "at": "2099-12-01 09:00", "do": { "action": "popup", "screen": "service_due" } }
]
```

| キー       | 内容                                                                                              |
| ---------- | ------------------------------------------------------------------------------------------------- |
| `name`     | 名前（必須、64 文字まで、重複不可）。装置の画面と操作ログに出ます                                   |
| `at`       | `"HH:MM"`（毎日、または `days` の曜日）か、`"YYYY-MM-DD HH:MM"`（その日時に 1 回だけ）。装置の時計（現地時刻） |
| `days`     | 曜日: `"daily"`（既定）、`"weekdays"`、`"weekend"`、または `["mon", "wed"]`（`sun mon tue wed thu fri sat`） |
| `do`       | 実行するアクション 1 つ、またはその配列（→「アクション」）。知らないアクションは飛ばします            |
| `enabled`  | `false` で、残したまま実行しない（既定 `true`）                                                    |
| `catch_up` | `true`: 装置が止まっている間に過ぎた時刻を、次の起動時に 1 回だけ実行する（既定 `false`）           |

- 判定は 1 秒ごとです。時刻になった最初の判定で 1 回だけ実行し、数秒の遅れ（重い処理、NTP の補正）で飛ばしません。
- **時計を戻しても、同じ時刻を 2 回は実行しません。** 時計を 2 分より大きく進めたとき（手で合わせた、停止していた）は、
  その間に過ぎた時刻は実行しません。`catch_up` を付けた予定だけ、過ぎたいちばん新しい時刻（1 日以内）を 1 回実行します。
  電源を切っていた間の扱いも同じです（`catch_up` の予定は、最後に実行した時刻を `project.local.json` に覚えます）。
- 夏時間のある地域では、切り替えで存在しない時刻や 2 回ある時刻の扱いは OS の時刻変換に従います（未確認）。
- 実行は操作ログに `schedule` として残ります（`operation_log` があるとき）。ユーザーのレベルには関係なく実行されます
  （予定はプロジェクトを作った人が決めたものだからです）。画面を切り替えるアクションは、操作中でも切り替わるので注意してください。
- 上限は 200 件です（200 件を 1 秒ごとに判定しても 0.1 ms 未満）。
- **装置での変更**: システム設定 **システム設定の「スケジュール」**（`schedules` のあるプロジェクトに出ます）で、予定を押して
  時刻、曜日、オン / オフを変えられます。**実行する内容（`do`）は装置では変えられません。** 変えた値は
  `project.local.json`（`"schedules": { "<name>": { "at": ..., "days": ..., "enabled": ... } }`）に残り、プロジェクトの値と
  同じに戻すと消えます。デプロイでは上書きされません。変更はシステム設定のレベル（`users.system_level`）で守られ、操作ログに残ります。
- `--check` とデザイナーの問題一覧は、時刻や曜日の書き間違い、名前の重複、知らないアクション、ないタグや画面を見つけます。
  デザイナーでは プロジェクト > スケジュール で編集します。

## メールで知らせる（`mail`）

アラームが出たときに、メールで知らせます。メールサーバー（SMTP）に直接つなぎます。

```json
"mail": {
  "host": "smtp.example.com", "port": 587, "security": "starttls",
  "username": "hmi",
  "from": "hmi@example.com", "to": ["shift@example.com", "boss@example.com"],
  "alarms": { "severities": ["critical"], "events": ["raised"],
              "subject": "[{project}] {alarm.severity}: {alarm.message}",
              "body": "{alarm.time}\n{alarm.message}\n値: {alarm.value}\nタンクの液位: {level} %" }
}
```

| キー                  | 内容                                                                                              |
| --------------------- | ------------------------------------------------------------------------------------------------- |
| `host`、`port`        | メールサーバー。`port` を省くと 587（starttls）/ 465（tls）/ 25（none）                              |
| `security`            | `"starttls"`（既定: 何かを送る前に暗号化する）/ `"tls"`（最初から TLS）/ `"none"`（暗号化しない。自社内の中継サーバーだけ） |
| `username`、`password`| ログイン（省くとログインしない）。**パスワードはプロジェクトに書かず、装置の システム設定の「メール」 で設定します**（`project.local.json` に保存） |
| `from`、`to`          | 差出人のアドレス、宛先（1 つ、または配列。20 件まで）                                               |
| `verify`、`ca_file`   | サーバーの証明書を検証する（既定 `true`）。`ca_file` を省くと OS が信頼する証明書を使う             |
| `timeout_ms`          | サーバーの応答を待つ時間（既定 10000）                                                              |
| `retry_s`、`retries`  | 届かなかったときの再送: `retry_s` 秒後、その 2 倍後、3 倍後 …（既定 60 秒、5 回）                    |
| `queue`               | 送信待ちの上限（既定 50）。あふれたら古いものから捨てて、ログに書きます                             |
| `alarms`              | どのアラームを送るか（下）。`false` でアラームは送らない（アクションからは送れる）                  |
| `enabled`             | `false` で送らない（装置の システム設定の「メール」 で切り替えられる）                                         |

`alarms`: `events`（`"raised"`（既定）、`"cleared"`、`"acked"`）、`severities`（省くとすべて）、`min_interval_s`（同じアラームを
この秒数より短い間隔では送らない。既定 60）、`subject`、`body`。

- **件名と本文の `{名前}`**: タグの値（`{level}`）、`{project}`（プロジェクトの題名）、`{time}`、アラームの
  `{alarm.name}` `{alarm.message}` `{alarm.severity}` `{alarm.value}` `{alarm.event}` `{alarm.time}` `{alarm.user}`。
  ない名前はそのまま出ます。
- **送信は別スレッド**で、画面もドライバーもメールサーバーを待ちません。サーバーに届かないときは待ち行列に残して送り直し、
  サーバーがはっきり断ったとき（パスワード違い、宛先なし）はすぐにあきらめてログに書きます。
  送信待ちは `logs/mail_queue.json` に残るので、**再起動しても消えません**（送信中に電源が切れたメールは、次の起動でもう一度送ります）。
- **装置の システム設定の「メール」**（`mail` のあるプロジェクトに出ます）: 送信のオン / オフ、宛先、ユーザー名、パスワードを変えられ、
  「Send a test mail」で試せます。結果（送れた / 送れなかった理由）が「State」に出ます。パスワードの欄はいつも空で、
  空のまま Apply するとパスワードは変わりません。変更は `project.local.json`（`"mail"`）に残り、操作ログに記録されます（パスワードの値は記録しません）。
  サーバー、暗号化の方式、差出人は、装置からは変えられません。
- アクション: `{ "action": "call", "fn": "mail.send", "arg": "件名\n本文 {level}" }`（1 行目が件名）、`"mail.test"`。
  タグ: `sys.mail.waiting`（送信待ちの数）、`sys.mail.error`（最後のメールが失敗している間 1）。
- **安全のために**:
  - ユーザー名とパスワードは、**暗号化された接続でしか送りません**。`starttls` でサーバーが STARTTLS を出さないとき、証明書が信頼できないときは、
    何も送らずにやめます（`"security": "none"` を明示したときだけ平文で送り、ログと `--check` で知らせます）。
  - 件名や宛先に入る値（タグ、アラームの文字）に改行があっても、ヘッダーや宛先を足すことはできません（改行を取り除き、アドレスは形を検査します）。
  - パスワードは、待ち行列のファイル、ログ、画面、操作ログのどこにも出しません。`--check` とデザイナーは、プロジェクトのファイルに
    パスワードが書かれていると知らせます。
- `--check` の間は、メールを送らず、ファイルも書きません。
- 対応していないもの: 添付ファイル、HTML メール、OAuth2（Gmail / Microsoft 365 の「アプリ パスワード」でないログイン）、
  差出人の表示名。ログ（CSV）を外に出す機能は別です。
- 確かめた範囲:
  - 自作でないメールサーバー（aiosmtpd 1.4.6、WSL で起動）を相手に、Windows のランタイムから: STARTTLS + ログイン、最初から TLS、平文の 3 通りで
    **メールが届くこと**、日本語の件名と本文、タグの値、1 行だけの `.` がサーバー側で元どおり読めること、アラームからの送信、
    パスワード違い、ログインなし、信頼できない証明書、STARTTLS のないポートでは何も届かず理由が出ること、宛先の一部だけ断られたとき、
    サーバーがいないときに待ち行列に残ること（`tools/mail_check/check.py`）。
  - Windows と Raspberry Pi 4 から、公開のメールサーバー（smtp.gmail.com:587）に対して、STARTTLS と OS の証明書での検証まで
    （ログインなしなので、送信はサーバーに断られます）。
  - **確かめていないこと**: 各社のメールサービスにログインしての送信（Gmail、Microsoft 365 など）、Raspberry Pi からの実際の送信。
- 上の確認をもう一度するには: WSL のフォルダーに `tools/mail_check/get.py`（aiosmtpd を取得する）と `smtpd.py` を置き、`localhost` 用のサーバー証明書
  （`server.crt` / `server.key` と、それを署名した `ca.crt`）を作って `python3 smtpd.py` を起動し、Windows で
  `python -I tools/mail_check/check.py <WSL のフォルダー> <ca.crt>` を実行します。サーバーは受け取ったメールをファイルに書くだけで、外へは送りません。

## ログを外に出す（`uploads`）

ログ（変数ロギング、アラーム、操作ログ、システムログ）を CSV ファイルにして、サーバーへ送ります。

```json
"uploads": [
  { "name": "nightly", "url": "https://files.example.com/hml/", "username": "hmi",
    "logs": ["data:line1", "alarms", "operation", "system"] }
],
"schedules": [
  { "name": "upload", "at": "23:55", "catch_up": true, "do": { "action": "call", "fn": "upload.run", "arg": "nightly" } }
]
```

| キー                  | 内容                                                                                              |
| --------------------- | ------------------------------------------------------------------------------------------------- |
| `name`                | 名前（英数字、`_`、`-`。必須、重複不可）                                                            |
| `url`                 | 送り先。`https://サーバー/フォルダー/`、`http://…`（暗号化なし）、`ftp://サーバー/フォルダー/`（暗号化なし、パッシブ） |
| `method`              | HTTP: `"put"`（既定: `URL + ファイル名` に PUT）/ `"post"`（URL にそのまま POST。ファイル名は `Content-Disposition`） |
| `username`、`password`| ログイン（HTTP は Basic 認証）。**パスワードはプロジェクトに書かず、装置の システム設定の「ログの送信」 で設定します** |
| `logs`                | 送るもの: `"data:<グループ名>"`、`"alarms"`、`"operation"`、`"system"`                              |
| `verify`、`ca_file`   | HTTPS のサーバー証明書を検証する（既定 `true`）。`ca_file` を省くと OS が信頼する証明書を使う       |
| `timeout_ms`          | サーバーの応答を待つ時間（既定 30000）                                                              |
| `retry_s`、`retries`  | 届かなかったときの再送: `retry_s` 秒後、その 2 倍後 …（既定 300 秒、3 回）                           |
| `keep`                | 送信待ちのファイルの上限（既定 20）。超えたら古いものから消して、ログに書きます                     |
| `enabled`             | `false` で送らない（装置の システム設定の「ログの送信」 で切り替えられる）                                       |

- **自動では送りません。** アクション `{ "action": "call", "fn": "upload.run", "arg": "<名前>" }`（`arg` を省くとすべて）で送ります。
  上の例のようにスケジュールに入れると毎晩送れます（`catch_up` を付けると、その時刻に電源が切れていても次の起動時に送ります）。ボタンにも置けます。
- 1 回の実行で、ログごとに 1 ファイルを `logs/upload/<名前>/` に書き出し、1 つずつ別スレッドで送ります（画面はサーバーを待ちません）。
  ファイル名は `<プロジェクトの題名>_<ログ>_<YYYYMMDD-HHMMSS>.csv` です。中身は、そのときログに残っている全体です
  （ログの量は、各ログの `retention_days` / `max_rows` で決まります）。
- **送れたファイルは消し、送れなかったファイルは残します。** サーバーに届かないときは間隔を伸ばして送り直し、回数を使い切っても
  ファイルは消さずに、次の `upload.run`、装置の再起動、パスワードの変更のときにまた送ります。サーバーがはっきり断ったとき
  （パスワード違い、フォルダーなし）も同じで、原因を直せば送れます。
- 装置の **システム設定の「ログの送信」**（`uploads` のあるプロジェクトに出ます）: 送り先ごとに、送信のオン / オフ、ユーザー名、パスワードを変えられ、
  「Send the logs now」ですぐ送れます。結果と送信待ちの数が出ます。パスワードの欄はいつも空で、空のまま Apply するとパスワードは変わりません。
  変更は `project.local.json`（`"uploads": { "<名前>": … }`）に残り、操作ログに記録されます（パスワードの値は記録しません）。送り先の URL は装置からは変えられません。
- タグ: `sys.upload.waiting`（送信待ちのファイル数）、`sys.upload.error`（最後のファイルが失敗している間 1）。
- **安全のために**:
  - `http://` と `ftp://` は暗号化されません。ファイルも、ユーザー名とパスワードも、ネットワーク上で読めます。起動時のログと `--check`、
    デザイナーの問題一覧で知らせます。**外のネットワークへ送るときは `https://` を使ってください。**
  - HTTPS では証明書を検証します。サーバーが別の URL へ移れと答えても（リダイレクト）、付いていきません（ファイルとパスワードを別の所へ送らないため）。
  - FTP では、サーバーの返事に書かれたアドレスではなく、つないでいるサーバーへデータを送ります。
  - URL にユーザー名、パスワード、`?`、`..` は書けません。ファイル名は英数字と `._-` だけにします。
  - パスワードは `project.local.json` だけに置き、ログ、画面、操作ログには出しません。
- `--check` の間は、ファイルを書かず、何も送りません。
- 対応していないもの: FTPS / SFTP、差分だけの送信（毎回そのログの全体を送ります）、圧縮、OAuth などのトークン認証、プロキシ。
- 大きなログ: ファイルは 16 KB ずつ読んで送るので、送信でメモリーは増えません。CSV の書き出しは今ある書き出し機能と同じで、
  画面とは別のスレッドで 1 行ずつ書きます（その間 `sys.export.busy` が 1）。大きなログを書いている間も HMI は動き続けます。1 つの送信のファイルは順に書き、全部そろってから送ります。
- 確かめた範囲:
  - 自作でないサーバー（Python 標準の `http.server`、pyftpdlib 2.2.0。WSL で起動）を相手に、Windows のランタイムから:
    HTTP の PUT、HTTPS の PUT と POST（ログインあり）、FTP（パッシブ、ログインあり）で**ファイルが届き、中身が CSV として読めること**、
    パスワード違い（HTTPS / FTP）、信頼できない証明書、サーバーの容量不足（507）、リダイレクト（301）、ないフォルダー、書き込み権限のないフォルダーでは
    届かず、理由がログに出て、ファイルが残ること、残ったファイルが正しいパスワードでの次の起動で送られること、サーバーがいないときに残ること
    （`tools/upload_check/check.py`、23 項目）。
  - **確かめていないこと**: Raspberry Pi からの送信、インターネット上のサーバー（nginx の WebDAV、S3 の署名付き URL など）、10 万行のログ。
- 上の確認をもう一度するには: メールの確認（「メールで知らせる」）と同じ WSL のフォルダーに `tools/upload_check/servers.py` を置き、
  `python3 get.py . pyftpdlib pyasyncore pyasynchat` で FTP サーバーを取得して `python3 servers.py` を起動し、Windows で
  `python -I tools/upload_check/check.py <WSL のフォルダー> <ca.crt>` を実行します。サーバーは 127.0.0.1 だけで待ち受け、受け取ったファイルを `received/` に置くだけです。
  （Windows では `localhost` が先に IPv6 に解決され、WSL のサーバーへの接続に 2 秒ほど余計にかかります。確認では `127.0.0.1` を使っています。）

## 機器間のデータ転送

あるタグの値を別のタグに写します。タグは PLC につながっているので、PLC から別の PLC へ、PLC から上位（OPC UA、MQTT）へ、
表示器を中継にして値を渡せます。

```json
"transfers": [
  { "name": "speed", "from": "plc1_speed", "to": "plc2_speed" },
  { "name": "temp",  "from": "plc1_temp",  "to": "plc2_temp", "trigger": "cyclic", "every_ms": 1000,
    "scale": 0.1, "offset": 0, "out_of_range": "clamp", "when": { "tag": "run", "eq": 1 } }
]
```

| キー           | 内容                                                                                                   |
| -------------- | ------------------------------------------------------------------------------------------------------ |
| `name`         | 名前（必須、64 文字まで、重複不可）。装置の画面とログに出ます                                           |
| `from`、`to`   | 値を取るタグ、書くタグ。`to` に `sys.*`（ランタイムのタグ）は書けません                                 |
| `trigger`      | `"change"`（既定: 転送元が変わったとき）/ `"cyclic"`（変わったとき + `every_ms` ごと）                   |
| `every_ms`     | `cyclic` の周期（既定 1000、100 以上）                                                                  |
| `scale`、`offset` | 書く値 = 転送元の値 × `scale` + `offset`（既定 1 と 0）                                              |
| `out_of_range` | 転送先のタグの `min` / `max` を外れた値: `"skip"`（既定: 書かない）/ `"clamp"`（近いほうの限界値を書く） |
| `when`         | 条件（省略可）: タグ名（0 でない間）、または `{ "tag": "mode", "eq": 2 }`（`eq ne gt lt ge le`、相手は数値か文字か `{ "tag": ... }`） |
| `enabled`      | `false` で、残したまま実行しない                                                                        |

- 値は転送先のタグの型に合わせます（整数へは四捨五入、bool へは 0 かどうか、文字へは表示どおり、文字からは全体が数値のときだけ）。
  **数値でない値、NaN、無限大、転送先のタグの上下限を外れた値は書きません。**
- `change` は転送元が変わったときだけ書きます（転送先がほかで書き換えられても、そのままです）。
  `cyclic` は周期ごとに見て、転送先の値が違っていれば書き直します（同じ値を何度も送ることはしません）。
- **切断中は書きません。** どちらかのタグのドライバー（Modbus、SLMP、FINS、S7、EtherNet/IP、MQTT、OPC UA クライアント）がつながっていない間は
  何も書かず、**再接続のあとは値を読み直してから、最新の値で再開します**。切断前に読んだ古い値を、あとから書くことはありません
  （周期で読むドライバーは 1 周読み終わるまで、MQTT / OPC UA クライアントは値が届くか 2 秒たつまで待ちます）。
  起動時も同じで、PLC から読む前の初期値（0）を相手に書くことはありません。
- 条件（`when`）が成り立たない間は書かず、成り立ったときに、そのときの値を書きます。
- **輪になった転送（A → B → A）は実行しません**（起動時のログ、`--check`、デザイナーの問題一覧に出ます）。
- デザイナーでは、プロジェクト タブ >「データ転送」で設定します。条件は、タグを選び、比較と「反転」を選びます（JSON を書く必要はありません）。
- ドライバーが書かない転送先（読み取り専用の割り付け、`write_ranges` の外）には書きません: 状態は `destination: not writable` で、ログと「書き込めませんでした」の印に 1 回出ます（転送元が変わったらもう一度）。アドレスに収まらない値（u16 の行に 70000）は `out of range` で、同じように知らせます。上限は 500 件です。
- 装置のシステム設定 **システム設定の「データ転送」**（`transfers` のあるプロジェクトに出ます）に、転送ごとの状態と、動いていない理由
  （`source offline (plc1)`、`out of range` など）、書いた回数が出ます。表示だけで、設定は変えられません。
  状態が変わると、ログにまとめて 1 行出ます（`transfers: 3 of 100 do not run: 3 destination offline (plc2);`）。
- 接続の単位はドライバーです。Modbus のシリアルで 1 台だけ応答しない、といった機器ごとの区別はしません。
  MQTT へ送る値と、読み取りのない割り付けは、再接続のあとに同じ値をもう一度送ることはしません。
- 速さの目安（PC、Karakuri が相手、各ドライバーの周期 100 ms）: 転送元の変化から転送先に届くまで 100〜200 ms。
  転送が 100 件あっても変わりません。

## 音（タッチ音、アラーム音）

`"sound"` を書くと、タッチしたときと新しいアラームのときに音を出します。書かなければ何も鳴りません。

```json
"sound": { "volume": 80, "touch": "click", "alarm": "alarm", "alarm_every_s": 3 }
```

| キー              | 内容                                                                                              |
| ----------------- | ------------------------------------------------------------------------------------------------- |
| `output`          | `"auto"`（既定）/ `"audio"`（Windows: 既定の音声デバイス、Linux: ALSA）/ `"gpio"`（GPIO のブザー、Linux）/ `"none"`。`auto` は `gpio` があればブザー、なければ audio |
| `volume`、`mute`  | 音量 0〜100（既定 80）と消音。ブザーに音量はありません                                             |
| `touch`           | タッチ音: `"click"`（既定）、`"beep"`、`"alarm"`、プロジェクトの WAV ファイル、または `false`        |
| `alarm`           | 新しいアラームの音: 同じ書き方（既定 `"alarm"`）                                                    |
| `alarm_every_s`   | アラームが確認されるまで、この秒数ごとに鳴らし直す（既定 3、0 = 1 回だけ）                           |
| `device`          | Linux: ALSA のデバイス名（既定 `"default"`。例 `"plughw:1,0"`）                                     |
| `gpio`、`gpio_active_low`、`gpio_chip` | ブザーをつないだ GPIO の番号（Raspberry Pi: GPIO 番号）、Low で鳴るブザーか、チップ（既定 `/dev/gpiochip0`） |

- **タッチ音**は、クリックとして受け付けられたときに鳴ります（ボタン、スイッチ、入力欄など。何もしないパネルや、
  指でスクロールしたとき、無効な部品では鳴りません）。
- **アラーム音**は、確認待ちのアラームが増えたときに鳴り始め、すべて確認されるまで繰り返します
  （原因が消えても、確認するまで鳴ります）。起動時にすでにあったアラームでは鳴りません。
- タグ: `sys.sound.mute`（消音）、`sys.sound.volume`（音量）、`sys.sound.alarm`（アラーム音が鳴っている間 1。
  **0 を書くと、次の新しいアラームまで止まります**: 「ブザー停止」ボタン）。外から 1 にはできません。
- アクション: `{ "action": "call", "fn": "sound.play", "arg": "beep" }`（`arg` は内蔵の音か WAV ファイル）、
  `"sound.stop"`、`"sound.silence"`（アラーム音を止める）。アラーム音が鳴っている間、ほかの音は割り込みません。
- **音のファイル**は、プロジェクトのフォルダーの中の `.wav`（PCM、8 / 16 ビット、モノラル / ステレオ、4 MB まで。
  30 秒より長い分は切ります）。フォルダーの外、圧縮された WAV、MP3 などは鳴りません（`--check` が見つけます）。
- 装置のシステム設定 **システム設定の「音」** で、消音と音量を変え、試しに鳴らせます。変えた値は `project.local.json`
  （`"sound": { "mute": ..., "volume": ... }`）に残り、プロジェクトの値と同じに戻すと消えます。
- **音の出口がない装置でも、そのまま動きます**（音声デバイスや GPIO を開けなければ、ログに 1 回書いて、鳴らさないだけです。
  `sys.sound.alarm` は変わらず動くので、画面のランプには使えます）。
- Linux の audio は ALSA（`libasound.so.2`）を実行時に読み込みます（ビルドには要りません）。GPIO のブザーは、
  電圧をかけると鳴るタイプ（アクティブブザー）を、GPIO の文字デバイス（`/dev/gpiochipN`）で On / Off します。
  実行するユーザーが `audio` / `gpio` グループに入っている必要があります。
- **Raspberry Pi のイヤホン端子**: ALSA の既定の出力先（`"default"`）は、ふつう HDMI です。イヤホン端子（3.5 mm）に出すには
  `"device": "plughw:CARD=Headphones,DEV=0"` と書きます（カードの名前は `aplay -L` で見られます）。
- 確認した範囲: Raspberry Pi 4 のイヤホン端子で、アラーム音が鳴ること、確認すると止まること、新しいアラームでまた鳴ること、
  Silence で止まることを、耳で聞いて確かめました。GPIO のブザーは、線が音に合わせて切り替わることまで（実物のブザーは未確認）、
  Windows は音声デバイスへの再生命令が通ることまでです（耳での確認はしていません）。

## 多言語表示とフォント

画面の文字を複数の言語で持ち、装置で切り替えられます。日本語などラテン文字以外には、その文字があるフォントを
プロジェクトに入れます。

```json
"languages": ["ja", "en"],
"language": "ja",
"font": { "file": "assets/fonts/NotoSansJP-subset.otf" },
"texts": {
  "title": { "ja": "ポンプ場 1号", "en": "Pump Station #1" },
  "alarm_temp_high": { "ja": "温度が高い", "en": "Temperature high" }
}
```

| キー        | 内容                                                                                          |
| ----------- | --------------------------------------------------------------------------------------------- |
| `languages` | 言語コード。最初のものが既定で、訳がないときもその言語を表示する                                |
| `language`  | 起動時の言語（既定: 最初のもの）                                                              |
| `texts`     | ID ごとの各言語のテキスト                                                                     |
| `font.file` | すべての文字に使う TTF / OTF（どの大きさでも使える）。省略時は組み込みの Montserrat（ラテン文字のみ） |

- 部品の `text` / `placeholder` / `options` の各項目、アラームとレシピとトレンドの部品の `labels`、アラームの `message` に
  `"@ID"` と書くと、その言語のテキストになります。`texts` にない ID はそのまま表示され（既存の `"@..."` を壊さない）、
  `"@@"` は `"@"` 1 文字です。
- 言語はタグ `sys.lang` です。動作 `{ "action": "language", "lang": "en" }`（`"next"` で次の言語）や、`sys.lang` に連動した
  部品、Lua で書き換えると、画面を作り直してその言語で表示します（表示中の画面と「戻る」の履歴はそのまま。スクリプトの
  状態も保たれます）。`sys.languages` に一覧（`ja,en`）があります。
- アラームの記録には、その時点の言語のメッセージが残ります。
- 組み込みのシステム設定画面とログイン画面は、プロジェクトの言語に合わせて英語、ドイツ語、日本語、簡体字中国語のどれかで表示します（「システム設定画面」の節）。
- フォントのファイルがあれば、各大きさの字形はそのファイルから作られ（TinyTTF）、ファイルにない文字（`LV_SYMBOL_*` の
  アイコンなど）は組み込みのフォントで表示します。字形は最初に表示するときに作られ、キャッシュされます。
- 日本語のフォントは大きいので、`tools/subset_font.py` で使う文字だけにした小さなファイルを作れます
  （ASCII、かな、記号、JIS 第 1 水準漢字で約 1.2 MB。`--jis2` で第 2 水準、`--text` でプロジェクトの文字を追加）。
  デモには Noto Sans JP のサブセット（SIL Open Font License。`projects/demo/assets/fonts/OFL.txt`）が入っています。
  フォントを同梱するときは、ライセンスの条件（著作権表示とライセンス文を添える、フォント単体で販売しない）を守ってください。

```
python -I tools/subset_font.py NotoSansJP-Regular.otf projects/myhmi/assets/fonts/NotoSansJP-subset.otf --text projects/myhmi/project.json projects/myhmi/screens/*.json
```

**欧州の言語のフォントもデザイナーに付いています**（`<デザイナーのフォルダー>/fonts/NotoSans-subset.ttf`。Noto Sans のサブセット、
SIL Open Font License、0.2 MB）。アクセント付きの欧文（ドイツ語、フランス語、スペイン語、ポーランド語、チェコ語、ハンガリー語、
トルコ語、ルーマニア語、バルトと北欧の言語）、ギリシャ文字、キリル文字、ユーロ記号が入っています。組み込みのフォントは英語の文字だけで、
ä も é も € も出ないので、英語以外の欧州の言語のプロジェクトにはこれが要ります。新規作成のダイアログの「フォント」か、
プロジェクト タブ > フォント の「欧州の言語のフォントを入れる」で入ります。組み込みのフォントに無い文字を使っていると、問題一覧に出ます。
（日本語フォントにも西欧の文字は入っていますが、€、œ、中東欧の文字は入っていません。）
作り方: `python -I tools/subset_font.py NotoSans-Regular.ttf NotoSans-subset.ttf --latin`

**簡体字中国語のフォントも付いています**（`<デザイナーのフォルダー>/fonts/NotoSansSC-subset.otf`。Noto Sans SC のサブセット、SIL Open Font
License、1.7 MB）。GB 2312 の漢字 6763 字と、中国語の句読点が入っています。新規作成のダイアログの「フォント」か、プロジェクト タブ >
フォント の「簡体字中国語のフォントを入れる」で入ります。作り方: `python -I tools/subset_font.py NotoSansSC-Regular.otf NotoSansSC-subset.otf --sc`

**デザイナーには日本語フォント（Noto Sans JP のサブセット、SIL Open Font License）が付いています**（`<デザイナーのフォルダー>/fonts/`）。
ランタイムの組み込みフォントは欧文だけなので、日本語を出すプロジェクトには次のどちらかで入れます。フォントとライセンス文が
プロジェクトの `assets/fonts/` にコピーされ、`font.file` が設定されます（デプロイやプロジェクトファイルにも一緒に入ります）。

- 新規作成のダイアログの「日本語フォント」（デザイナーを日本語で表示しているときは既定でオン）
- プロジェクト タブ > フォント の「日本語フォントを入れる（Noto Sans JP）」

日本語の文字があるのにフォントが未設定のプロジェクトは、問題一覧に出ます。

デザイナーでは「多言語テキスト」タブ（Ctrl+8）で ID と各言語の訳を表で編集でき、表計算ソフトとの取り込み / 書き出し
（翻訳者に渡す用）、キャンバスに表示する言語の切り替えもできます。訳がないテキスト、`texts` にない `"@ID"`、元の言語より
かなり長い訳（収まらないかもしれない）は問題一覧に出ます。フォントはプロジェクト タブの「フォント」で指定します。
タブの絞り込みは ID でもどの言語の訳でもテキストを探せ、「使用箇所」の数を押すと使われている場所が出ます。言語が 2 つ以上なら、キャンバスの上の一覧でも表示する言語を切り替えられます。

LVGL 9.4 の TinyTTF には不具合が 2 つあり、ランタイムは回避しています: フォントにない文字を求めるとキャッシュの要素が
二重に解放される（フォントの文字表 `cmap` を自分で読み、ある文字だけを TinyTTF に求める）、カーニングのキャッシュが
解放済みの要素を使い、一部の文字の送り幅が別の字形のものになる（カーニングを使わず、送り幅は `hmtx` から求める）。
どちらも AddressSanitizer と表示の確認で見つけたものです（`src/font_cmap.hpp`）。LVGL 9.6 ではどれも起きなくなりましたが、
回避は残しています（負担が小さく、カーニングはこのフォントでは文字の配置がかなり遅くなるため）。

## ユーザー管理

ユーザーごとにレベルを決め、レベルが足りないユーザーには画面やウィジェットを操作させないようにできます。
project.json に `users` を書いたときだけ有効で、書かなければ今までどおり何も制限されません。

```json
"users": {
  "levels": ["Operator", "Maintenance", "Admin"],
  "list": [
    { "name": "operator", "level": 1, "pin": "4827" },
    { "name": "maint",    "level": 2, "pin": "9053" },
    { "name": "admin",    "level": 3, "pin": "0000", "pin_temporary": true }
  ],
  "auto_logout_s": 300,
  "max_failures": 5,
  "lock_s": 60,
  "system_level": 3
}
```

| キー            | 既定値                          | 内容                                                                              |
| --------------- | ------------------------------- | --------------------------------------------------------------------------------- |
| `levels`        | Operator / Maintenance / Admin  | レベル 1, 2, 3 … の名前（最大 9）。レベル 0 は「誰もログインしていない」。`texts` の `"@ID"` なら表示中の言語に合わせる |
| `list`          |                                 | ユーザー（最大 16）。`name`（16 文字まで）、`level`、`pin`（4〜8 桁の数字）       |
| `auto_logout_s` | `300`                           | この秒数だけ操作がないと自動でログアウト（`0` = しない）。ログアウトしたことは、次にログイン画面が出るならそのメッセージ欄に、そうでなければ画面の上の帯に 5 秒出る（開いていたキーボードや質問が閉じることがあるため） |
| `max_failures`  | `5`                             | PIN を続けてこの回数まちがえると、そのユーザーをロック。回数とロックは、再起動や読み直しの後も残ります（プロジェクトではなく、装置の keys フォルダーに） |
| `lock_s`        | `60`                            | 最初のロックの時間（秒）。正しい PIN が入らないままロックが続くと、そのたびに 2 倍になります（60、120、240 秒 … 最長 1 時間）。ロックのあとに正しい PIN が入ると `lock_s` に戻ります ログイン画面は、ロック中のユーザーを選んだ時点でロックを表示し、実際の残り時間をカウントダウンします（「ロック中です。1 分 12 秒後に…」）。その間キーは押せない表示になり、ロックが終わると表示は消えます。 |
| `system_level`  | いちばん高いレベル              | システム設定画面を開くのに必要なレベル（`0` = 制限なし）                          |
| `enabled`       | `true`                          | `false` で設定を残したまま無効にする                                              |

- `"pin": "4827"` と書いた PIN（と `"card"` と書いたカード）は、project.json にも、そこから作る `.hmlproj` にも、デプロイした
  装置にも、そのまま残ります。`hml_runtime --check` は `advice:` として知らせ（チェックは通ります）、デザイナーは問題の一覧に
  出します。デザイナーで PIN を入力し直すか、装置で設定すると、`pin_hash`（`"pbkdf2-sha256$<rounds>$<salt>$<hash>"`）だけが残ります。**最初に試される `"pin"`** - 同じ数字の並び（`0000`）、連続した数字（`1234`、`9876`）、4 桁より短いもの - **は、`--check` が `advice:` として出し、デザイナーも一覧に出します**（装置はそのプロジェクトを入れます）。装置を使い始める前に装置で変える仮の PIN には `"pin_temporary": true` を書きます。デモのプロジェクトはハッシュで
  持っています（PIN は 1111、2222、0000。デモ用です）。
- ログインにかかる手間は、名前が存在しないときも、ロック中も、PIN が違うときも同じです。かかった時間からは区別できません。

**レベルの指定**

画面とウィジェットに `level`（必要な最低レベル）を書きます。

```json
{ "name": "settings", "level": 2, "children": [ ... ] }

{ "type": "button", "text": "Start", "level": 1, "on_click": { "action": "set", "tag": "run", "value": true } }
{ "type": "button", "text": "Reset", "level": 3, "level_deny": "hide", "on_click": { "action": "set", "tag": "fault_reset", "value": true } }
{ "type": "numeric_display", "input": true, "bind": "setpoint", "level": 2, "level_deny": "login" }
```

- **画面の `level`**: レベルが足りないユーザーがその画面へ移動しようとすると、ログイン画面が出ます。
  十分なレベルでログインすると、そのまま目的の画面へ進みます。ログアウトしたとき（自動ログアウトを含む）に
  表示中の画面が見られなくなった場合は、開始画面へ戻ります。
- **ウィジェットの `level`**: レベルが足りないあいだの扱いを `level_deny` で選びます。

  | `level_deny`       | レベルが足りないとき                                               |
  | ------------------ | ------------------------------------------------------------------ |
  | `disable`（既定）  | 無効表示（薄くなる）になり、操作できない                           |
  | `hide`             | 表示しない                                                         |
  | `login`            | 見た目は通常どおり。触るとログイン画面が出る（操作は行われない）   |

  `level` はそのウィジェット自身にかかります。パネルに付けた場合、`hide` は中身ごと隠れますが、
  `disable` は中のウィジェットには及ばないので、操作させたくないウィジェットそれぞれに付けてください。
- **システム設定画面**は `system_level` 以上でないと開けません（鍵の管理やドライバー設定を含む全ページ）。

**ログイン**

ログイン画面は組み込みです。左の一覧からユーザーを選び、テンキーで PIN を入れて OK を押します。
`{ "action": "login" }` で開けるほか、レベルが必要な操作をしたときに自動で出ます。ログイン中は右上に
Logout ボタンが出ます。`{ "action": "logout" }` でもログアウトできます。

画面からは次のタグを使えます（OPC UA には公開されません）。

| タグ                  | 内容                                          |
| --------------------- | --------------------------------------------- |
| `sys.user.name`       | ログイン中のユーザー名（いなければ空）        |
| `sys.user.level`      | レベル（`0` = ログインしていない）            |
| `sys.user.level_name` | レベルの名前                                  |
| `sys.user.logged_in`  | ログイン中なら true                           |

たとえば `"bind": { "visible": { "tag": "sys.user.level", "ge": 2 } }` で、表示だけを切り替えることもできます。

**装置の画面でユーザーを編集する**

システム設定の Users ページで、ユーザーの追加、変更（レベル、PIN）、削除ができます。

- 追加: Name、Level、PIN を入れて Save。変更: 一覧の Edit で Name と Level が入るので、直して Save
  （PIN を空のままにすると、今の PIN のまま）。削除: Delete を押し、確認でもう一度 Delete。
- システム設定を開けるユーザー（`system_level` 以上）の最後の 1 人は、削除もレベルを下げることもできません。
- システム設定の操作（`system.do` / `system.apply`: タグへの書き込み、デバイスモニター、プロジェクトのインストールなど）は、
  画面だけでなく操作そのものも `system_level` を確かめます。プロジェクトの画面のボタンやスクリプトから呼んでも、
  レベルが足りなければ何もしません（システムログに警告が残ります）。
  装置を変えてよい相手と、装置で動くものを決めるページ（**Deploy、Keys、Remote、Users、Storage**）は、そのページの画面で人が押したときだけ動きます。
  プロジェクトのボタンからもスクリプトからもスケジュールからも押せません（押せると、デザイナーの承認、ランタイムや USB のプロジェクトへの入れ替え、
  装置のパスワードの USB への書き出しを自分でできてしまいます）。設定を変えるほかのページ（ネットワーク、メール、アップロード、ドライバーなど）は、
  人が押したとき（プロジェクトの画面のボタンでも可）に動き、タイマーのスクリプト、スケジュール、起動時の処理からは動きません。
  タグのページ（monitor、device）のコマンドはスクリプトからも使えます。**すべての**ページのタグ（`sys.<page>.<key>`: 入力欄の `sys.remote.password`、`sys.users.pin`、`sys.driver_plc.host`、`sys.mail.to`、`sys.network.method` など、および状態の行 `sys.<page>.status`）は、システム設定の画面で人が操作したときだけ書き込まれます。プロジェクトのスクリプト、アクション、そのタグにバインドしたプロジェクト画面の入力欄やスイッチ、スケジュール、機器間転送、レシピ、OPC UA サーバーや MQTT からの書き込みは拒否されてシステムログに残り、`--check` は書き込もうとするプロジェクトのアクションと入力部品を知らせます（読むのは自由です）。したがって、これらの設定の入力画面をプロジェクトの画面に作ることはできません。`{ "action": "system" }` でそのページを開いてください。例外は `sys.sound.mute` と `sys.sound.volume` だけです（プロジェクト画面の消音ボタン、音量の調整）。スクリプトはログイン画面のキー（`user.key`）も押せません。
  `__` で始まる名前のプロジェクトの画面は読み込みません（ランタイム自身の画面の名前です）。
- 装置で編集すると、その装置は自分のユーザー一覧（`project.local.json` の `users`）を使うようになり、
  **project.json の `list` は使われなくなります**。デプロイしても装置の一覧は残ります。デザイナーの Deploy
  ダイアログにその旨が表示され、「local settings」にチェックを入れてデプロイすると project.json の一覧に戻せます。 最初の変更のときは、保存の前にそのことを確認します。新しい PIN は 2 回入れます（PIN と確認。同じでなければ保存しません）。システム設定を開けるユーザーの PIN は、保存の前に確認します（「システム設定を開くには、この PIN が必要になります」）。

**PIN の保存について**

- デザイナーと装置の画面で設定した PIN は、ソルト付きの、計算に時間のかかるハッシュ（`pin_hash`: PBKDF2-HMAC-SHA256、20 000 回。Raspberry Pi 4 で約 0.1 秒）で保存され、
  ファイルに数字は残りません。手で書くときは `"pin": "1234"` と平文で書くこともできます。カードの番号（`card_hash`）も同じ形です。0.8 までの形（`<salt>$<sha256>`）でもログインできます。装置は自分の一覧を次のログインのときに保存し直し、デザイナーでは PIN を入力し直すと新しい形になります（「ユーザー」タブがどのユーザーかを知らせます）。
- PIN は桁数が少ないので、ハッシュは、プロジェクトのファイルを手に入れた人の総当たりを遅くするだけです。4 桁の PIN は
  数分ですべて試せます。強い秘密を守る仕組みではありません。
- ログイン画面で押したキーは操作ログに記録されません。押せるのはログイン画面の前にいる人だけです。スクリプト、スケジュール、スキャナーの `on_scan`、プロジェクトの画面のボタンから呼んだ `user.key` / `user.select` は断ります。

レベルや `auto_logout_s` などの設定の変更は、ランタイムの再起動で反映されます。

## システム設定画面

ランタイムは project.json とは別に、組み込みの「System」メニュー画面（`__system`）と設定ページ画面
（`__system_<id>`）を自動生成します。画面のボタンから `{ "action": "system" }` で開けます。

**画面の作り**（スクロールしようとした指で、何かを押してしまわないように）:

- **メニューはスクロールしません。** ページは分類（Device / Connection / Notify / Service。ページのない分類は出ません）に
  分かれていて、上のタブで選んだ分類だけが、2 列のタイルで並びます。480x320 の画面に 6 ページまで収まります。タイルには
  ページ名の下に、今の状態が 1 行で出ます（プロジェクト名、IP アドレス、「Off」、「Receiving, 1 designer(s)」など）。
  6 ページを超える分類（ドライバーが多いとき）だけがスクロールします。
- **押すと何かが起きるものは、スクロールする所に置きません。** ページでは、「戻る」と題名と **Apply** が上のバーに、
  ページのほかのボタン（テストメール、「Remove the password」など）が下のバーにあります。その間の設定の一覧には、
  ボタンがありません。
- **どの一覧も、右端の帯は空いています**（480x320 で 22 px、
  800x480 で 30 px）。スクロールするときに指を置く場所です。
- 選んだものと押しているものの色は、プロジェクトのテーマの `primary` です。
- **指で押せる大きさ。** 押すものは、480x320 でも高さ 48 px 以上です（3.5 インチの画面で 7.4 mm。素手の指には 7〜10 mm が
  目安とされています）。ただし 480x320 のログインの PIN のキーは約 42 px です（12 個をユーザーの一覧の横に並べるため）。
  読むものは 14 px 以上です。手袋にはこれでも小さいので、手袋で使うなら大きな画面を選んでください。
- **色に意味を持たせています。** 赤は取り消せない操作（Remove、Delete、Install、Write）
  だけです。保存と承諾（Apply、Save、Accept）は `primary` の色、それ以外は無彩色で、
  今は押せないボタンには色を付けません。下のバーでは、赤いボタンは右端に離して置きます。
- **確認は画面全体を使います。** 「Remove this designer?」のような確認が出ている間は、後ろのページが暗くなってタッチを
  受け付けません。やめるボタンは左、実行するボタンは右端です。
- **幅の広い画面では、内容は中央の列になります**（最大 880 px。幅 1100 px 以上では 1040 px で、文字と行も一段大きくなります）。
  端から端まで引き伸ばしません。上と下のバーは幅いっぱいで、その中身は列に合わせます。880 px まで（480x320、800x480）は
  幅をすべて使います。

設定の一覧だけではないページ（Deploy、Keys、Storage、Users、
Tags、Addresses、Schedule、Sound など）も、同じ決まりに従います。

- **行は、まず選んでから操作します。** デザイナー、鍵、ユーザーは 1 行ずつで、
  行を押すと選ぶだけです（色が変わります。もう一度押すと選択をやめます）。それに対してできること（Runtime、
  Remove、Delete）は、選んだあと下のバーに出ます。値の書き込み（Tags、Addresses）、
  Save（Users、Schedule）、Backup / Install（Storage）、音のテストも下のバーにあります。
- **確認は一覧の中に出しません。** 「Remove this designer?」「Install this project?」や、返事を待っている新しいデザイナーや
  新しい鍵は、ページの上に重ねた枠に、2 つのボタンと一緒に出ます。
- 一覧に残っているのは、1 回押しても何も変えないもの（Refresh、ページ送りの `<` `>`、フォームを閉じる）と、設定そのものの
  スイッチや入力欄だけです。

自分で作るページでも、`SettingsPage::actions()`（下のバー: 文言、コマンド、いつ出すかといつ押せるか）と
`SettingsPage::dialogs()`（確認）で同じ形にできます。

**ボタンがなくても開けます: 画面の隅の長押し。** **左上の隅を 3 秒**押し続けると、
どのプロジェクトでもシステム設定が開きます。そのボタンを置いていないプロジェクトでも、
装置から自分の設定（システム設定の「デプロイ」「USB メモリ」「SSH の鍵」「ドライバー」…）に入れるようにするためです。
押し始めて 1 秒たつと、隅に残り秒数（「System 2」）が出ます。途中で離せば何も起きません。

```json
"system_access": { "hold": "top_left", "hold_s": 3 }
```

| キー     | 内容                                                                                             |
| -------- | ------------------------------------------------------------------------------------------------ |
| `hold`   | 隅の位置: `"top_left"`（既定）、`"top_right"`、`"bottom_left"`、`"bottom_right"`、`"none"`（長押しでは開かない）。大文字でもよい。知らない値も `"none"` になり、`--check` が知らせる（0.10.0 までは `"top_left"`）。`"system_access"` がオブジェクトでない（`"none"`、`false`、`null`、`[]`）ときも隅はなし - ログに警告が出て、`--check` が知らせる（0.10.0 までは左上の隅が開いた） |
| `hold_s` | 押し続ける秒数。2〜10（既定 3）                                                                  |

- 隅は、画面の短い辺の 1/8（最小 48 px）の正方形です（480x320 で 48 px、800x480 で 60 px）。
- `{ "action": "system" }` と同じ入口です。`users` があれば、`users.system_level` のログインが先に出ます。`users` がなければ、
  装置の前にいる人は誰でもこの方法で設定を開けます（ボタンを置いた場合と同じ）。困る場合は、ユーザーを足すか `"hold": "none"` にします。PLC のドライバー（Modbus、SLMP、FINS、S7、EtherNet/IP、OPC UA クライアント）があって `users` のないプロジェクトには、`--check` とデザイナーの問題一覧が助言として知らせます。
- メニューが開いたとき、そのタッチの残りは捨てられます。指の下のボタンはクリックになりません。ただし、押している間に動く部品
  （`repeat`、長押し）は、その時点までに動いています。そういう部品をその隅に置かないか、別の隅を選んでください。
- 消灯中の画面を点灯させるタッチ、隅から外へ出たタッチ、システム設定の画面でのタッチは数えません。
- `"hold": "none"` で、`{ "action": "system" }` もどこにもないプロジェクトには、
  `--check` が「装置でシステム設定を開けない」と知らせます。
- タッチパネルなしで試すには: `hml_runtime <project.json> --click 5,5,500,3300`（0.5 秒後から、5,5 を 3.3 秒押す）。

**明るい／暗い。** システム設定画面は、プロジェクトのテーマに従います。`"theme": { "dark": false }` なら明るい配色
（明るい背景に暗い文字）、それ以外は暗い配色です。選んだものや押すものは、どちらでもプロジェクトの `primary` の色です。

**システム設定画面の言語。** 英語、ドイツ語、日本語、簡体字中国語のどれかで、プロジェクトに合わせて表示します。
プロジェクトの表示言語（`texts`。`{ "action": "language" }` で切り替えると、システム設定画面も切り替わります）
に従い、言語を持たないプロジェクトでは、プロジェクトのタイトルが日本語なら日本語にします。
`project.json` に `"system_language"` に `"en"`、`"de"`、`"ja"`、`"zh"` のどれかを書くと固定できます。
日本語にするには、その文字を持つプロジェクトのフォント（`font.file`）が必要です。無いときは、
文字化けさせずに英語のまま表示します。プロジェクトや機器から来る名前（タグ、ドライバー、ホスト名、指紋）はそのままです。

| ページ | 内容 |
|---|---|
| About | ホスト名、IP アドレス、プロジェクト、表示バックエンド、ビルド情報（表示のみ） |
| Network | NetworkManager (`nmcli`) のある Linux で、インターフェース、DHCP / 固定 IP、アドレス (CIDR)、ゲートウェイ、DNS を設定。Apply で `nmcli connection modify` + `up` を実行（一般ユーザーでは polkit が認証を求めるので、`sudo -n` で root の小さなプログラム `hml-net` に頼みます。受け取るのはこの値だけです。どちらも `install_service.sh --sudoers` が入れます）。接続中の IP を変えると SSH が切れます。Windows では表示のみ 値はまず確かめます。アドレスを変えるには Apply をもう一度押します（そのあとは別のアドレスでつながることがあります） |
| Date and time | 装置の時計（システム画面の上の時計を触っても開きます）。systemd のある Linux で、タイムゾーン、同期しているか、自動（NTP）のオン・オフ、自動がオフの間は手で日付と時刻を設定（ロールで選び、キーボードは使いません）。Apply をもう一度押すと合わせます（ログ、アラーム、スケジュールは新しい時刻で動きます）。`sudo -n` で root の小さなプログラム `hml-time` に頼みます。受け取るのは `ntp on\|off` と `set <日付> <時刻>` だけです（`install_service.sh --sudoers` が入れます）。どちらの変更も操作ログに残ります。電池で動く時計（RTC）がない装置（Raspberry Pi にはありません）では、電源を切ると時刻が失われることをページに出します。Windows では表示のみ |
| Keys | SSH の鍵の管理（Linux の fbdev / drm バックエンドで表示）。デプロイに使う鍵の登録と削除 →「鍵の管理」 |
| Users | ユーザーの追加、変更、削除（project.json に `users` があるとき）→「ユーザー管理」 |
| Driver: … | project.json の各ドライバー（1 ドライバー 1 ページ）。`enabled` と、`host` / `port` / `poll_ms` などのスカラー設定を編集。Apply で `project.local.json` に保存し、全ドライバーを再起動 |
| Sound | 消音、音量、試しに鳴らす、出力先の表示（`sound` があるとき）→「音」 |
| Transfers | 機器間のデータ転送の状態と、動いていない理由（`transfers` があるとき。表示のみ）→「機器間のデータ転送」 |
| Upload | ログの送信: 送り先ごとのオン / オフ、ログイン、今すぐ送る、送信の状態（`uploads` があるとき）→「ログを外に出す」 |
| Mail | メール通知のオン / オフ、宛先、ログイン、テスト送信、送信の状態（`mail` があるとき）→「メールで知らせる」 |
| Remote | 遠隔操作（VNC）のオン / オフ、パスワード、見るだけ、状態（`remote` があるとき）→「遠隔表示と遠隔操作（VNC）」 |
| Schedule | スケジュールの一覧と次の実行時刻。予定を押して時刻、曜日、オン / オフを変える（`schedules` があるとき）→「スケジュール」 |
| Tags | すべてのタグの今の値を一覧で見る（8 件ずつ、名前の一部で絞り込み。`sys.` と入れるとランタイム自身のタグ）。行を押すと、そのタグに値を書き込める（bool は TRUE / FALSE のボタン、数値は数字のキーパッド、文字列はキーボード。絞り込みは「x」で消す）。立ち上げと保守で、画面を作っていない値を確かめたり変えたりするためのもの。タグの上下限を外れた値、`int` のタグへの小数、数値でないものは書き込まない（状態の行に出る）。それ以外はドライバーを通って機器にも届き、操作ログに `monitor` として残る。書き込みは画面からと同じように確かめる（「機器に届かなかった書き込み」）: タグの機器と通信できない間や接続した後まだ読んでいない間、map の行が書かないタグ（`"access": "ro"` など）、`write_ranges` の外には書き込まず（「書きませんでした: 機器と通信できません。」／「書きませんでした: 機器をまだ読み込んでいません。」／「書きませんでした: ドライバーはこのタグを書きません。」／「書きませんでした: アドレスが write_ranges の範囲外です。」/「書きませんでした: 値が機器のアドレスに収まりません。」、バッジ「書き込めませんでした」、操作ログには書かなかったことが残る）、通信できない間は一覧の値が灰色になる。Write、TRUE、FALSE は赤: どれも 1 回押すと機械に書き込む。ランタイムが知らせるタグ（`sys.screen`、`sys.alarm.*`、`sys.user.*` など）と、ほかのシステムのページの欄（`sys.<ページ>.<キー>`。そのページで入力する）には、ここからは書き込めない。それ以外の `sys.` のタグ（`sys.lang`、`sys.sound.*` など）は書き込める |
| Addresses | **タグを割り付けていない PLC のアドレス**を読み書きする（Modbus、SLMP、FINS、S7、EtherNet/IP のドライバーがあるプロジェクトに出る）→「デバイスモニター」 |
| Storage | USB メモリ（ネットワークのない現場用）へのバックアップ（装置のパスワードと PIN の情報が入るので、メモリは大切に保管する）、USB メモリのプロジェクトファイルのインストール、ひとつ前のプロジェクトに戻す →「USB メモリでの更新とバックアップ」 |
| Deploy | SSH なしでデザイナーからプロジェクトを受け取る: オン / オフ、デザイナーの追加、承認と削除、ランタイムを入れ替えてよいデザイナー →「SSH なしでデプロイする（Direct）」 |
| Operation log / System log | 装置のログを新しい順に 1 ページずつ: 誰がどこに何を書いたか（`operation_log` があるとき）、ランタイム自身のメッセージをレベルで絞って（`system_log` があるとき）。表示だけ。書き出しはストレージのページと `uploads` で |

設定値は `sys.<page>.<key>` というタグに入り、Apply で各ページの `apply()` が呼ばれます（結果は `sys.<page>.status`）。プロジェクトはこれらのタグを読めますが、書き込めません（「ユーザー」を参照）。
`project.local.json` は project.json と同じ場所に書かれ、起動時に `drivers` のスカラー値を上書きします
（project.json 自体は変更しません。OPC UA には `sys.*` タグは公開されません）。
保存されるのは project.json と値が違う項目だけです。project.json と同じ値に戻して Apply するとその項目は消え、
何も残らなければファイルごと削除されます（変更していない項目は、あとから project.json を書き換えれば反映されます）。

### デバイスモニター（Addresses ページ）

立ち上げや保守で、画面もタグも作っていないアドレスの値を確かめたり変えたりするためのページです。ドライバーを選び、
そのドライバーの書き方でアドレスを入れると、ページを開いている間その値を読み続けます。

| ドライバー | アドレスの書き方 |
|---|---|
| Modbus（TCP / RTU / ASCII） | `holding:100`、`input:5`、`coil:3`、`discrete:0`（`hr` `ir` `di` とも書ける）。別のユニットは `holding:100@2` |
| SLMP | `D100`、`W1F`、`R0`、`ZR100`、`M10`、`X1F`、`Y20`、`SM400`、`SD0`、ワードの中のビットは `D100.3`（読むだけ） |
| FINS | `D100`、`CIO10`、`W5`、`H3`、`A440`、`E0_100`、`T5`、`C5`、ビットは `CIO10.03` |
| S7 | `DB1.DBW4`、`DB1.DBD6`、`DB1.DBB2`、`MW10`、`IB0`、`QB0`、ビットは `DB1.DBX0.0`、`M0.0`、`I0.0`、`Q0.0` |
| EtherNet/IP | タグ名: `Tank_Level`、`Program:Main.Count`、`Line.Speed`、`Values[3]`（個数を指定するとそこからの要素）、ビットは `Flags.5` |

- **型**（ワードのアドレス）: `int16`、`uint16`、`int32`、`uint32`、`float`、`hex`。32 ビットの値のワードの順は、そのドライバーの
  タグの既定と同じです（SLMP と FINS は下位ワードが先、Modbus は上位ワードが先）。ビットとコイルは `0` / `1` です。
  **S7** では、大きさはアドレスが決め（`DBB` は 1 バイト、`DBW` は 2、`DBD` は 4）、型は読み方だけを決めます: `int16` / `int32` は符号つき、
  `uint16` / `uint32` は符号なし、`hex`、ダブルワードには `float`。
  **EtherNet/IP** では、型は PLC が答えた型です。選んだ型が効くのは `hex`（整数を 16 進で）だけです。書き込みはタグの型で行い（先に 1 回読んで型を知ります）、
  Logix の STRING には打ったとおりの文字列を書きます。
- **個数**: 1、8、16。そのアドレスから続けて読み、`+0:` `+1:` … と並べます。
- **書き込み**: 値を入れて Write。ドライバーの `write_ranges` と `allow_system_write` の制限はここでも効きます。
  書き込みは操作ログに `device` として残ります。システム設定画面全体が `system_level` で守られます。
- PLC が断った理由（FINS と SLMP の終了コード、Modbus の例外、S7 のリターンコードと EtherNet/IP の CIP ステータスを言葉にしたもの）は、そのままページに出ます。タグの通信は止まりません。
- 読み書きはドライバーのスレッドが、タグの書き込みと読み出しの間に行います。ページを開いていない間は何も送りません。
- OPC UA と MQTT は対象外です（アドレスではなくノードやトピックを扱うため）。

### USB メモリでの更新とバックアップ（Storage ページ）

ネットワークのない現場では、Storage ページで USB メモリを使ってプロジェクトを入れ替えます。

| 操作 | 内容 |
|---|---|
| Backup to this location | `<USB>/hml-backup/<名前>-<日付-時刻>/` に、プロジェクトファイル（`<名前>.hmlproj`）、`logs/`（記録したログ）、`project.local.json`（装置の設定）を書き出す。証明書と秘密鍵（`pki/`）は書き出さない |
| Install this project | USB メモリの直下か `hml/` フォルダーにあるプロジェクトファイル（`.hmlproj`。デザイナーの「名前を付けて保存」で作る）を、今のプロジェクトと入れ替えてランタイムを再起動する |
| Remove safely | 書き込みを終わらせて USB メモリをアンマウントする（抜く前に押す。Linux） |
| Previous project | 最後のインストールで置き換えたプロジェクトに戻して再起動する（もう一度押すと元に戻る） |

- インストールの前に検査します。**画面の大きさが違うプロジェクト、`--check` で問題が出るプロジェクト、壊れたファイルは
  インストールせず、今のプロジェクトは変わりません。**
- 装置が持っているもの（`logs/`、`pki/`、`project.local.json`）は、インストールしても残ります。
- 置き換える前のプロジェクトは、プロジェクトのフォルダーの隣に `<フォルダー名>.previous.hmlproj` として 1 つ残します。
- USB メモリは、Linux では USB の記憶装置と、差し込み口の SD カードなど（`lsblk` で取り外せるもの）
  のうちマウントされたものを一覧に出します。内蔵の eMMC、NVMe、SATA の記憶装置と、システムが動いている記憶装置は、
  どこにマウントされていても出しません（`lsblk` がないときは `/media`、`/run/media`、`/mnt`
  の下にマウントされたもの）。Windows では取り外し可能なドライブを一覧に出します。環境変数 `HML_TRANSFER_DIR`
  にフォルダーを入れると、そのフォルダーも一覧に出ます（PC での確認や、決まった場所にマウントする装置用）。
- **デスクトップのない Linux（Raspberry Pi OS Lite など）は USB メモリを自動でマウントしません。** ランタイムが、挿された
  USB メモリを udisks（`udisksctl mount`）でマウントします（Storage ページを開いている間、挿したことにも気づきます）。
  サービスとして動くランタイムにはその権限がないので、装置で一度だけ次を実行します（`plugdev` グループのユーザーに、
  マウントとアンマウントを許す polkit のルール）:

  ```sh
  sudo install -m 644 ~/hml/tools/rpi/hml-usb.rules /etc/polkit-1/rules.d/50-hml-usb.rules
  ```

  入っていないと、ページに「The USB memory ... is there, but the runtime may not mount it」と出ます。
- 操作は操作ログに残り、システム設定全体と同じく `users.system_level` で守られます。

### 鍵の管理（Keys ページ）

デザイナーからのデプロイは SSH の鍵でログインします。Keys ページでは、この装置にログインできる鍵
（ランタイムを実行しているユーザーの `~/.ssh/authorized_keys`）を、装置の画面から管理できます。
新しい PC からデプロイしたいときや、鍵をなくしたときに、SSH で入らなくても鍵を登録できます。

**新しい鍵を登録する**

1. 装置の画面で システム設定の「SSH の鍵」 を開き、**鍵の受け付け** をオンにします（鍵管理モード）。
   画面に、この装置の IP アドレスとポート番号が表示されます。
2. PC のデザイナーで Deploy ダイアログを開き、private key の右の **Register…** を押します。
   private key が空（またはファイルがない）ときは、新しい鍵（`~/.ssh/hml_deploy_ed25519`）を作ります。
   デザイナーに、送った鍵のフィンガープリント（`SHA256:...`）が表示されます。
3. 装置の画面に、送信元のアドレス、鍵のフィンガープリント、コメントが表示されます。
   **デザイナーに表示されたフィンガープリントと同じことを確かめてから** Accept を押します。Reject で拒否できます。

- 鍵管理モードがオフのあいだは、受付用のポートは閉じていて、外部から鍵を送ることはできません。
  モードは 5 分で自動的にオフになります（ランタイムを再起動したときもオフに戻ります）。
- 送られてきた鍵は、画面で Accept を押すまで登録されません。別の画面を表示していても、鍵が届くと Keys ページに切り替わります。
  2 分以内に答えなければ、その申し出は取り消されます。
- 受け付けるのは、形式の正しい公開鍵（ed25519 / rsa / ecdsa）だけです。
- 通信は暗号化していません（公開鍵は秘密の情報ではありません）。他人の鍵を登録してしまわないことは、
  画面でのフィンガープリントの確認が保証します。

**登録済みの鍵を削除する**

登録済みの鍵が、種類、フィンガープリント、コメントで一覧表示されます（8 個まで）。Delete を押すと確認が出て、
もう一度 Delete で削除します。最後の 1 個も削除できますが、新しい鍵を登録するまで鍵でのログイン（デプロイ）はできなくなります。
`authorized_keys` のコメント行や、オプション付きの行（`command="..."` など）は、そのまま残します。

```json
"key_management": { "enabled": true, "port": 4855, "file": "" }
```

| キー      | 既定値                                    | 内容                                                                  |
| --------- | ----------------------------------------- | --------------------------------------------------------------------- |
| `enabled` | fbdev / drm では `true`、SDL では `false` | Keys ページを出すかどうか（PC では開発者自身の鍵ファイルを編集してしまうので既定でオフ） |
| `port`    | `4855`                                    | 鍵管理モードのあいだだけ開く TCP ポート                               |
| `file`    | `~/.ssh/authorized_keys`                  | 管理する鍵ファイル: project.json からの相対パスで、プロジェクトのフォルダーの中（それ以外の名前は既定のファイル） |

コマンドラインからは `hml_designer --send-key <ホスト> [--key <秘密鍵>] [--key-port 4855]` で鍵を送れます。

ページを追加するには `src/system_settings.hpp` の `SettingsPage`（`id` / `title` / `fields()` / `apply()`）を
実装して `register_builtin_pages()` で登録するだけで、画面とタグは自動で作られます。フィールド型は
Text / Number / Bool / Select / Info。フォーム以外の画面が必要なページは、`custom_rows()`（ウィジェットを自分で並べる）、
`command()`（`{ "action": "call", "fn": "system.do", "arg": "<page>:<command>" }` で呼ばれる）、`poll()`（定期的に呼ばれる）を
実装します（例: `src/system_keys.cpp`）。

## 画面 JSON

```json
{
  "name": "main",
  "style": { "bg_color": "#141a22" },
  "children": [
    {
      "type": "label",
      "x": 20,
      "y": 20,
      "text": "Temperature",
      "style": { "font": 24, "text_color": "#fff" }
    },
    {
      "type": "label",
      "x": 20,
      "y": 60,
      "bind": { "text": { "tag": "temp", "format": "%.1f C" } }
    },
    { "type": "slider", "x": 20, "y": 120, "w": 300, "bind": "speed" },
    { "type": "switch", "x": 20, "y": 160, "bind": "run" },
    {
      "type": "button",
      "x": 20,
      "y": 200,
      "text": "Settings",
      "on_click": {
        "action": "goto",
        "screen": "settings",
        "anim": "slide_left"
      }
    }
  ]
}
```

### テンプレート画面（`template`）

ヘッダーやナビゲーションのように、どの画面にも同じものを 1 か所に置いて、直すのも 1 か所で済ませる仕組みです。
画面に `"template": "<別の画面の名前>"` を書くと、**その画面の部品が先に置かれ、自分の部品がその上に載ります**。

```json
// screens/frame.json: 土台になる画面（ふつうの画面と同じ書き方）
{ "name": "frame", "scrollable": false, "style": { "bg_color": "#101820" }, "children": [
  { "type": "label", "x": 10, "y": 8, "text": "${title}", "style": { "font": 20 } },
  { "type": "button", "x": 4, "y": 272, "w": 112, "h": 44, "text": "Home", "on_click": { "action": "goto", "screen": "home" } } ] }

// screens/pump.json: 土台の上に作る画面
{ "name": "pump", "template": "frame", "template_args": { "title": "ポンプ 2" }, "children": [
  { "type": "label", "x": 16, "y": 60, "bind": { "text": { "tag": "temp", "format": "%.1f C" } } } ] }
```

- テンプレートの文字の中の `${名前}` は、使う側の画面の `template_args` の値に置き換わります（`${screen}` は画面の名前。
  渡されなかったものは空になります）。置き換わるのはテンプレートの部品だけで、画面自身の部品の文字はそのままです。
- テンプレートの `style`、`scrollable`、`flex` などの画面そのものの設定も引き継ぎ、画面側に同じ設定があればそちらが優先です。
- テンプレートはふつうの画面なので、タグの接続もボタンの動作も、使う画面ごとに動きます。テンプレート自身を表示することもできます
  （そのときは `${...}` がそのまま出ます）。テンプレートの上にさらにテンプレートを重ねられます（8 段まで）。
- テンプレートのメニューで今の画面を示せます: タグ `sys.screen` は表示中の画面の名前（ポップアップでは変わりません）なので、ボタンに
  `"bg_color": { "tag": "sys.screen", "map": { "trend": "#26c6da", "default": "#192538" } }`（下線なら `"visible": { "tag": "sys.screen", "eq": "trend" }`）を書きます。
- ないテンプレート、ポップアップ、自分自身、輪になった指定は使わず、その画面は自分の部品だけで作ります（ログに警告、`--check` が見つけます）。
  `--check` は、テンプレートが求める `${名前}` を画面が渡していないとき、使われない値を渡しているときも知らせます。
- デザイナー: 画面のプロパティの「テンプレート」で選び、「テンプレートに渡す文字」に題名などを入れます。キャンバスにはテンプレートの
  部品が薄く表示されます（その画面では選択も移動もできません。ダブルクリックするか右クリック >「テンプレートを開く」で、その部品を選んだままテンプレートの画面が開きます）。Screens タブで、
  「+ 画面を追加」の横のリストからテンプレートを選んで、新しい画面を作れます。
- 部品は画面ごとに作られるので、メモリーと構築の時間は画面の数だけ増えます（51 画面、2090 部品の構築は PC で 0.14 秒）。

### ウィジェット `type`

| type                  | 固有プロパティ                                                                                                            |
| --------------------- | ------------------------------------------------------------------------------------------------------------------------- |
| `panel` (`container`) | `children`, `flex`, `overflow` （下記「パネルからはみ出した部品を表示する」） |
| `label`               | `text`, `long_mode` (`wrap`/`dots`/`scroll`（`circular` も同じ）/`clip`)                                                                       |
| `button`              | `text`, `checkable`, `style_label`                                                                                        |
| `switch` / `checkbox` | `checked`, (`text`)                                                                                                       |
| `slider` / `bar`      | `min`, `max`, `value`。スライダーは `write_on`（下記）                                                                      |
| `arc`                 | `min`, `max`, `value`, `start_angle`, `end_angle`, `rotation`, `adjustable`, `write_on`                                   |
| `xy_chart`            | XY グラフ: `x_tag`, `y_tag`, `x_min`, `x_max`, `y_min`, `y_max`, `points`, `sample_ms`, `refresh_ms`, `mode`, `clear_tag`, `series`（下記「XY グラフ」） |
| `table`               | 表: `columns`, `rows`, `header`（下記「表」）                                                                             |
| `datetime_input`      | 日付と時刻の入力: `mode`, `seconds`, `year_min`, `year_max`（下記「日付と時刻の入力」）                                    |
| `meter`               | 針のメーター: `min`, `max`, `angle`, `ticks`, `major_every`, `decimals`, `unit`, `show_value`, `needle_color`, `zones`（下記「メーター」） |
| `led`                 | `color`, `on`                                                                                                             |
| `dropdown` / `roller` | `options` (配列), `selected`, (`visible_rows`, `infinite`)。バインドした値がどの選択肢でもないときは `? (7)` と表示し、選択肢としては見せない                                                                |
| `textarea`            | `text`, `placeholder`, `one_line`, `password`, `max_length`, `accepted_chars`。変わるたびに（キーごとに）タグを書くので、PLC のタグには `"input": true` の `text_display` / `numeric_display` を使う（`--check` が助言する） |
| `numeric_display`     | 数値表示器: `input`, `decimals`, `format`, `unit`, `min`, `max`, `placeholder`, `accepted_chars`（下記「データ表示器」）  |
| `text_display`        | 文字列表示器: `input`, `text`, `placeholder`, `max_length`, `accepted_chars`, `one_line`                                   |
| `password_display`    | パスワード入力器（常に伏せ字）: `input` (既定 true), `placeholder`, `max_length`, `accepted_chars`                         |
| `image`               | 画像: `src`（project.json からの相対パス。PNG / JPEG / BMP / GIF / SVG）, `fit`, `zoom`, `rotation`（下記「画像」）            |
| `chart`               | `chart_type` (`line`/`bar`), `points`, `min`, `max`（小数も可）, `sample_ms`, `hdiv`, `vdiv`, `series: [{ "tag", "color", "scale" }]`、`update_mode`（`shift`: 新しい点が古い点を左へ押し出す（既定）/ `circular`: 左端から最も古い点に上書きしていく）、`no_points`（折れ線: `true`（既定）は線だけ、`false` は値ごとに点も描く）。軸に数字は出ないので、横に `label` を置く |
| `spinner`             | `time`, `angle`                                                                                                           |
| `keyboard`            | textarea / 入力可能な表示器のタップ時に表示される（`numeric_display` ではテンキー）。そうした欄があって `keyboard` のない画面には自動で付く（デザイナーのパレットと同じく、下端に画面の幅いっぱい、高さ 45 %）。ほかの場所や大きさにしたいときは画面に 1 つ置く。ポップアップには自動で付かないので、入力欄のあるポップアップには `keyboard` を置く。「確定（OK）」で確定する。キーボードの内側（下に置いたキーボードなら上、上に置いたなら下）の帯に、入力中の欄の名前（欄のとなりのラベル）、入力中の値の箱（開いたとき値は選択済み。パスワードは `*`。`numeric_display` の `unit` は箱の中ではなく右横に出て、打つのは数字だけ）、押すと入力を捨てて閉じる ✕ が出る。帯の 2 行目は範囲（「範囲 20 - 120」）で、OK が値を断ったとき（範囲外、数ではない、`int` への小数、空の欄）はその理由が赤で出る。キーボードは入力した値を選択したまま開いていて（次のキーで置き換わり、⌫ と矢印キーでは直せる）、欄の `on_ready` の動作は動かず、次のキーで赤が消え、✕ かキーボードの外を押すと捨てる。帯の高さは約 64 px（入力欄のフォントが大きいともっと高い）で、キーボードの `h` に足される。テンキーは `1 2 3 ⌫ / 4 5 6 Clear / 7 8 9 OK / +/- 0 . OK`（OK は 2 行分の高さ）、文字キーボードの最下段は `◀ space ▶ OK`。⇧ は 1 回で次の 1 文字だけ大文字、400 ms 以内に 2 回押すと大文字固定で、3 回目で解除する。開くときは必ず小文字。System の画面がドイツ語のときは文字の並びが QWERTZ（y と z が入れ替わる）、ほかは QWERTY。フォントにアクセント付きの文字があれば（後述の欧州の言語のフォント）、◀ の左の äé キーでアクセント付きの文字（ä ö ü ß à é ñ ø œ € など）を打てる。キーボードが開いている間、隅のバッジは隠れる。開いている間、画面のほかの部分は少し暗くなり、押しても働かない: キーボードの外を押すと ✕ と同じように閉じ（入力は破棄。何か入力していたら赤い注記が出る）、その押しはそこで終わる。押したことも離したことも下のボタンには伝わらないので、閉じるための押しで「運転」「停止」や、押している間だけ ON のボタンが動くことはない。ほかの入力欄だけは押せて、入力がその欄へ移る。ポップアップ（箱の外を押したときも）、システム設定のページ、`recipe_table` が値のために開く欄でも同じ。`bottom_mid` / `top_mid` 配置なら、入力欄を隠す場合でもその端に出る（避けて反対側へ動くことはない）。キーの大きさは `h` と `style_items: { "font": 18 }`、`style: { "pad", "pad_gap" }` で調整。大きな画面でも指に要る以上には大きくならない: 文字は最大 1000 x 340、テンキーは最大 480 x 320（130 dpi のとき。それより高い `dpi` では `dpi` / 130 倍）。画面より細いキーボードは、入力中の欄のすぐ横（右、無理なら左、それも無理なら下か上）に開き、値と帯とキーが一か所に並ぶ。ただし、ボタン、スイッチ、ほかの入力欄、動作のある部品、アラーム（`alarm_list`、`alarm_banner`）の上には開かない。どこに開いても何かを覆うときと、画面と同じ幅のキーボードは、画面に置いた端に出る。装置につないだキーボード（PC ではその PC のキーボード）で打てるのは入力欄だけで、Tab で移るのも入力欄の間だけ。ボタン、スイッチ、動作のある部品には移らないので、Enter の押し間違いで機械が動くことはない |
| `shape`               | `shape`（`rect` / `ellipse` / `polygon` / `pie`）、`fill`、`stroke`、`stroke_width`、`rx`、`points`、`value` / `min` / `max`（液面）（下の「図形（`shape`）」を参照） |
| `line`                | `points: [[x,y], ...]`、`stroke`、`stroke_width`、`stroke_dasharray`、`stroke_linecap`、`marker_end`（下の「図形（`shape`）」を参照） |
| `comm_badge`          | ランタイムの「通信できません」「送れなかった」のバッジを、この画面のどこに出すかを決めます。問題がないときは空です。機器と通信できないあいだは、たたんだ記号をこの中に描き、開いた行をその下に出します（画面の下の端にあるときは上に出します）。右上の角の部品の上には重なりません。置き場所は画面上部の帯が向いています: `{ "type": "comm_badge", "align": "top_right", "x": -120, "w": 56, "h": 44 }`（既定 56 x 44）。開いた行は 6 秒で自分でたたみます。記号を押すとまた出ます。たたんだ行がひとりでに開くのは、新しい問題が起きたときだけです（`comm_warning_reopen_min` では開きません。置き場所の記号が問題を示し続けます）。隠れているとき、スクロールで見えないとき、ポップアップの下になったとき、見えている部分が 24 x 24 px より小さいときは、置き場所になりません。そのときバッジは角に出ます。置いていない画面のバッジは、いままでどおり角に出ます |

#### スライダーとアークがタグに書くとき (`write_on`)

タグにつないだ `slider` と `arc` は、**指を離した位置の値**を 1 回だけ書きます（`"write_on": "release"`、既定）。
動かしている途中は書かないので、速度や弁の開度が、誰も選んでいない値を通りません。アークは触れた位置へすぐ動きます
（0〜100 のアークの上端をタップすると 50 を書く）。キーとエンコーダーでは 1 段ごとに書きます。押したまま画面が変わった
スライダーは何も書きません。`"write_on": "change"` は、0.16.0 までと同じく途中の値も全部書きます（1 回のドラッグで約 20 回）。
指に合わせて動かしたい調光や寸動に使います。スライダーはつまみで動かします。棒のほかの所に触れても、値は変わりません。細いスライダーは、棒の周りも含めて 9.4 mm（130 dpi で 48 px）の幅でつかめます。ただし、ほかの押せる部品がある所とパネルの外は除きます。

#### パネルからはみ出した部品を表示する (`overflow`)

パネルは子をその縁で切ります。`"overflow": N`（px、1〜1024）を付けると、パネルの周り N px まで子を表示します。角に付けるバッジや、はみ出したハンドルなどに使います。

```json
{ "type": "panel", "x": 40, "y": 40, "w": 200, "h": 80, "overflow": 24, "style": { "pad": 0 }, "children": [
  { "type": "button", "x": 160, "y": 10, "w": 60, "h": 40, "text": "Go" } ] }
```

- パネルの外 N px までは、子が描かれ、**押すこともできます**。N より外は描かれず、押せません。
- N が大きいほど、パネルが変わるたびに描き直す範囲が広くなります。はみ出す分だけにしてください。
- このパネルはスクロールしません（ランタイムがスクロールを切ります）。`overflow` と `"scrollable": true` を両方書くと `--check` の問題、
  N より外に出る子（`x` `y` `w` `h`、または `x` / `y` の `animate` で動く先）は助言です。デザイナーのキャンバスも同じように表示します。

#### データ表示器 (`numeric_display` / `text_display` / `password_display`)

タグの値を 1 行の枠内に表示する、用途を限定したウィジェットです。既定では表示専用（クリック不可、カーソルなし）で、
`"input": true` にすると入力欄になります（`password_display` は既定で入力可）。

```json
{ "type": "numeric_display", "bind": "setpoint", "decimals": 1, "unit": " rpm",
  "input": true, "min": 0, "max": 100 },
{ "type": "numeric_display", "bind": { "value": { "tag": "pressure", "scale": 10 } }, "format": "%04d" },
{ "type": "text_display", "bind": "operator", "input": true, "max_length": 16 },
{ "type": "password_display", "bind": "pin", "max_length": 4, "accepted_chars": "0123456789" }
```

| プロパティ | 意味 |
|---|---|
| `input` | true で入力可。タップすると現在値が全選択され、最初のキー入力で置き換わる。**タグへ書き込むのはキーボードの OK / Enter だけ**。キャンセル、キーボードの外を押したとき、またはフォーカスが外れたときは元の値に戻り、何も書かない（何か入力していたら赤い注記「書きませんでした: OK で確定してください」）。**何も入力せずに OK を押しても何も書かない**（欄は表示用に整えた値 - `decimals: 1` なら 0.15 のタグは `0.1` - で、タグの値そのものではない）。操作ログにも残らない。入力は数値全体であること（`-`、`.`、`1.2.3` は書かない:「書きませんでした: 数値ではありません」）。整数（`int`）のタグに小数を入力しても四捨五入はせず、書かない（「書きませんでした: 整数だけです」）。`textarea` と違い 1 文字ごとには書き込まない |
| `decimals` / `format` / `unit` | 数値の表示形式。`decimals: 1` は `%.1f` と同じ。`format` を書くとそちらを優先。`unit` は末尾に付加（例 `" rpm"`）。`bind` 側の `format` があればそれが最優先。どれもなければ値そのものを表示: `int` のタグは全部の桁、`float` は丸めない（→ `tags` の「数値を文字にする形」）。`decimals` / `format` が決めるのは表示だけで、書き込む値ではない |
| `min` / `max` | 入力値の範囲。範囲外の入力は丸められ、丸めた値が表示に反映される（タグ側の `min`/`max` も別途適用） |
| `accepted_chars` | 入力できる文字。`numeric_display` の既定は `0123456789.-+`。数字と `.` `-` `+` だけを受け付ける入力欄は、文字列の入力欄でも数字のキーパッドが出る（暗証番号など） |

短縮形 `"bind": "tag"` は `numeric_display` では `value`、`text_display` / `password_display` では `text` に結び付きます。

#### 画像 (`image`、背景画像)

```json
{ "type": "image", "src": "assets/logo.png" },
{ "type": "image", "w": 200, "h": 120, "src": "assets/pump.png", "fit": "contain" },
{ "type": "image", "bind": { "src": { "tag": "state", "map": { "0": "assets/off.png", "1": "assets/on.png", "default": "assets/err.png" } } } },
{ "type": "panel", "style": { "bg_image": "assets/plant.png", "bg_image_opa": 60 } }
```

| 形式 | できること |
| --- | --- |
| PNG | すべて（透過、`fit`、`zoom`、`rotation`） |
| JPEG（ベースライン）/ BMP | 元の大きさで表示するだけ（描くときに少しずつ読むので、拡大も回転もできません。メモリは少なくて済みます） |
| GIF | アニメーションとして再生（元の大きさ） |
| SVG | ベクター（ThorVG）で描くので、`zoom` や `rotation` でもぼやけません。大きさは `<svg>` タグの `width` / `height` です。ファイルは `<svg` か `<?xml` で始まり（BOM やコメントを前に置かない）、そのタグは最初の 512 バイトの中で閉じ、名前は小文字の `.svg` で終わる必要があります。外れると `--check` が知らせます。アニメーションと、独自のフォントの文字は描きません。パスの多い絵は、小さな機器では PNG より描くのに時間がかかります |

- `fit`（PNG）: `w` `h` の枠への合わせ方。`contain`（比率を保って全体）/ `stretch` / `tile`（敷き詰め）/ `center`。省くと元の大きさ。
- `bind` の `src`: `map` で値ごとのファイル（bool は `"true"` / `"false"`、その他は `"default"`。当てはまらない値のときは非表示）。
  文字列のタグにファイル名を入れても切り替えられます。
- 背景画像: `style`（や `style_pressed` など）の `bg_image`、`bg_image_opa`（0-100）、`bg_image_tiled`。
- **表示できるのはプロジェクトのフォルダーの中のファイルだけです**（絶対パスや `..`、`nul.png` や `aux/x.png` のような Windows のデバイス名は表示しません。タグで指定する場合も同じ）。
  壊れたファイル、1 枚で約 400 万ピクセルを超える画像は表示せず、警告を出します（PNG はメモリに 幅 × 高さ × 4 バイト展開されます）。
- デザイナーでは、画像のプロパティの「…」でファイルを選ぶと `assets/` にコピーされます。
- **プリセットのアイコン**: デザイナーには白い絵記号が 41 個付いています（設備: モーター、ポンプ、ファン、ヒーター、バルブ、タンク、コンベア、ミキサー、オーブン…、
  メニュー: ホーム、トレンド、レポート、アラーム、設定、ユーザー…）。大きさは 24 / 32 / 48 / 64 px。プロジェクト タブ > アイコン の「プリセットのアイコンを入れる」で
  `assets/icons/<大きさ>/<名前>.png` にコピーされます（一覧 `icons.txt`、全部の絵 `preview.png`）。色は `"style": { "image_recolor": "#36c98f" }` で付けます。
  `tools/icons/gen_icons.py` で描いたもので、自由に使えます（CC0）。

#### 図形（`shape`）

ThorVG で描く四角形、楕円、多角形、扇形です。プラント図（タンク、バルブ、記号）や割合の表示に使います。配管は `line` で描きます。

```json
{ "type": "shape", "shape": "rect", "x": 64, "y": 96, "w": 144, "h": 256, "rx": 8, "fill": "#2196f3", "empty_fill": "#1b2430",
  "stroke": "#9fb3c8", "stroke_width": 3, "min": 0, "max": 100, "bind": { "value": "lvl1" } },
{ "type": "shape", "shape": "polygon", "w": 60, "h": 60, "points": [[0,60],[30,0],[60,60]], "fill": "#ff9800" },
{ "type": "line", "points": [[208,224],[592,224]], "stroke": "#4caf50", "stroke_width": 6, "stroke_dasharray": [16,10], "marker_end": "arrow",
  "bind": { "stroke": { "tag": "alarm", "map": { "true": "#e53935", "default": "#4caf50" } } } }
```

| キー | 説明 |
| --- | --- |
| `shape` | `rect`（既定）/ `ellipse` / `polygon` / `pie` |
| `start_angle` / `end_angle` | `pie` のとき、枠に収まる楕円を `start_angle` から `end_angle` まで切り取った扇形。単位は度で、0 が右、時計回り（`arc` と同じ）。同じ角度（既定は 270 と 270 で、上から）なら楕円の全体。液面は `start_angle` からの扇形の割合になる（割合を円グラフで見せる） |
| `fill` / `stroke` | 塗りと輪郭の色。省くと、塗りなし、輪郭はテーマの色。**`#rgb` / `#rrggbb` だけ**で、`#rrggbbaa` は `--check` が問題にする |
| `empty_fill` | 液面（下の `value`）があるとき、液面より上の色。省くか `"none"` なら何も描かない |
| `stroke_width` | 輪郭の太さ（既定 1。`line` は 2）。0 なら輪郭を描かない |
| `stroke_dasharray` | 破線 `[線, 空き, ...]`。どの向きの線にも使える |
| `stroke_linejoin` / `stroke_linecap` | `shape` と `line` の角の形: `miter`（既定）、`round`、`bevel`。`line` の端の形: `butt`（既定）、`round`、`square` |
| `rx` / `ry` | `rect` の角の半径。**輪郭の中心線**の半径なので（SVG と同じ）、外側の角の半径は `rx` + `stroke_width` / 2 ほどになる。`ry` を省くと `rx` と同じ |
| `points` | `polygon` の頂点 `[[x, y], ...]`。ウィジェットの左上が原点。`w` / `h` の外の点も書いたとおりに描くが、タップとデザイナーの枠が及ぶのは `w` × `h` だけ（`--check` が知らせる） |
| `value` / `min` / `max` | **液面**: `value`（タグに結ぶ）があると、その高さまでが `fill`、上が `empty_fill`（既定は何も描かない）。高さに対する割合であって、体積ではない。箱でないタンクは、タグの側で換算する |
| `fill_from` | 液面がどちらの辺から満ちるか。`bottom`（既定）、`top`、`left`、`right`。左か右からなら、液面は幅に対する割合になる（横置きのタンク、進み具合を表す図形） |

- `line` も同じ `stroke` 系のキーと、`marker_start` / `marker_end`（`"arrow"`）を取る。`line` の `points` は自分の `x` / `y` からの相対で、`marker_end` の矢じりは端に 1 つだけ付く（線に沿って繰り返さない）。
- `bind` の `fill` / `stroke`: タグと `map` で色を切り替える（下の `bind` を参照）。
- `shape` に書いた `style` の `bg_*` / `border_*` / `outline_*` / `shadow_*` / `radius` は、図形ではなく、図形の後ろのウィジェットの箱に効く（`--check` が知らせる）。
- デザイナーのパレットは見えるように青い四角と濃い輪郭を置くが、ランタイムの既定は塗りなしとテーマの輪郭。`fill` と `stroke` は書き出す（スキルはそうする）。

### 共通プロパティ

| キー                                                                    | 説明                                                                                                                                                                                |
| ----------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `x`, `y`                                                                | 位置（`align` 指定時はそこからのオフセット）                                                                                                                                        |
| `w`, `h`                                                                | 数値 (px) / `"50%"` / `"content"` / `"full"`                                                                                                                                        |
| `align`                                                                 | `center`, `top_left`, `top_mid`, `top_right`, `left_mid`, `right_mid`, `bottom_left`, `bottom_mid`, `bottom_right`                                                                  |
| `pivot_x`, `pivot_y`                                                    | 回転と拡大の軸: 数値（左端 / 上端からの px）か `"50%"`。既定は中心。`image` の `rotation` / `zoom`（画像の上で測る）と、`animate` の `rotation` / `zoom` に効きます |
| `hidden`, `disabled`, `checked`, `clickable`, `scrollable`, `checkable` | フラグ / 状態                                                                                                                                                                       |
| `level`, `level_deny`                                                   | 操作に必要なユーザーレベルと、足りないときの扱い（`disable` / `hide` / `login`）→「ユーザー管理」                          |
| `scrollbar`                                                             | `off` / `on` / `auto` / `active`                                                                                                                                                    |
| `flex`                                                                  | `row` / `column` / `row_wrap` / `column_wrap`。`flex_main` / `flex_cross` / `flex_track` に `start`/`center`/`end`/`space_between`/`space_around`/`space_evenly`                    |
| `flex_grow`                                                             | flex 子要素の伸長率                                                                                                                                                                 |
| `style`                                                                 | 下記スタイル。`style_pressed`, `style_checked`, `style_disabled`, `style_focused`, `style_indicator`, `style_indicator_checked`, `style_knob`, `style_items`, `style_selected` も可 |

### `style` のプロパティ

`bg_color`, `bg_opa` (0-100), `bg_grad_color`, `bg_grad_dir` (`hor`/`ver`), `border_color`, `border_width`,
`border_opa`, `outline_width`, `outline_color`, `radius`, `shadow_width`, `shadow_color`, `shadow_opa`,
`text_color`, `text_opa`, `text_align` (`left`/`center`/`right`), `text_letter_space`, `text_line_space`,
`bg_image`, `bg_image_opa`, `bg_image_tiled`,
`font` (12/14/16/18/20/24/28/32/40/48。`font.file` があれば 6～200 の好きな大きさ), `pad`, `pad_left/right/top/bottom`, `pad_row`, `pad_column`, `pad_gap`,
`margin`, `opa`, `line_color`, `line_width`, `line_rounded`, `arc_color`, `arc_width`, `arc_rounded`,
`image_recolor`, `width`, `height`, `max_height`

`max_height`: 高さが `"content"` の部品は、中身に合わせてこの高さまで伸び、それを超えるとスクロールします（小さな画面での長い文など）。

色は `#rgb` / `#rrggbb` またはパレット名 (`red`, `blue`, `green`, `orange`, `grey`, `teal`, ... , `white`, `black`)。

### `bind` — タグとウィジェットの接続

短縮形 `"bind": "tagname"` は、ウィジェットに自然なプロパティへ結び付けます
（switch/checkbox/button → `checked`、slider/arc/dropdown/roller/bar/numeric_display → `value`、label/textarea/text_display/password_display → `text`、led → `on`）。
入力系ウィジェットは自動的に双方向になります。

オブジェクト形式では複数のプロパティを指定できます。

```json
"bind": {
  "text":       { "tag": "temp", "format": "%.1f C" },
  "text":       { "tag": "state", "map": { "0": "@stopped", "1": "@running", "default": "?" } },
  "value":      { "tag": "pressure", "scale": 10 },
  "checked":    "run",
  "on":         "run",
  "visible":    { "tag": "alarm", "eq": 2 },
  "visible":    { "tag": "temp", "gt": { "tag": "temp_hi" } },
  "hidden":     "maintenance",
  "enabled":    { "tag": "auto_mode", "invert": true },
  "bg_color":   { "tag": "alarm", "map": { "0": "#2e7d32", "1": "#f9a825", "2": "#c62828", "default": "#555" } },
  "text_color": { "tag": "plc_online", "map": { "true": "#4caf50", "default": "#78909c" } },
  "border_color": { "tag": "state", "map": { "1": "#36c98f", "2": "#f06464", "default": "#3b4a5e" } },
  "image_recolor": { "tag": "state", "map": { "1": "#36c98f", "2": "#f06464", "default": "#91a0b4" } },
  "fill":       { "tag": "state", "map": { "0": "#546e7a", "1": "#4caf50", "default": "#c62828" } },
  "stroke":     { "tag": "alarm", "map": { "true": "#e53935", "default": "#4caf50" } },
  "x":          { "tag": "conveyor_pos", "scale": 3, "offset": 40 },
  "rotation":   { "tag": "valve_open", "scale": 0.9 },
  "options":    "option_list_tag",
  "src":        "image_path_tag"
}
```

| キー                                    | 意味                                                                                                                                        |
| --------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------- |
| `format`                                | printf 形式（変換指定子は 1 つ）。`%d` `%x` → 整数、`%f` `%g` → 実数、`%s` → 文字列。`%%` で `%`                                            |
| `scale` / `offset`                      | ウィジェット値 = タグ値 × scale + offset（双方向時は逆変換）                                                                                |
| `invert`                                | 真偽を反転                                                                                                                                  |
| `eq` / `ne` / `gt` / `lt` / `ge` / `le` | 条件付き真偽（`visible`, `enabled`, `checked`, `on` で使用）。比較対象は定数か、`{ "tag": "temp_hi" }` のように別のタグ（どちらのタグが変わっても再評価）。`checked` に `eq` を付けると、ON 時にその値をタグへ書く（ラジオボタン的動作） |
| `map`                                   | 値 → 色（`bg_color`、`text_color`、`border_color`（太さは style で決める）、`image_recolor`（`image`: 白いアイコンがその色になる）、`fill` / `stroke`（`shape` / `line`。`"none"` なら塗らない））、または 値 → 文字（`text`。`@ID` は訳される）のマップ。数値のキー（`true` / `false` = 1 / 0）はその数値に当たり、どのキーも、その文字を持つ文字列のタグに当たる（`"main"`）。`default` でその他。`text` で当たるキーも `default` もなければ、値を `format` で出す。色で当たるキーも `default` もなければ、ウィジェット自身の色に戻る（前の値の色のままにはしない）。状態のタグには `default` を書く（`--check` が知らせる） |
| `part`                                  | `bg_color` の対象パート: `main` (既定) / `indicator` / `knob`                                                                               |
| `two_way`                               | 双方向の明示的な ON/OFF                                                                                                                     |
| `x` / `y` / `rotation`（種類）          | 値で位置（px。部品の `x` / `y` と同じ）や向き（度。時計回り。`pivot_x` / `pivot_y` が中心、なければ部品の中央）を変える。タグ × `scale` + `offset`。開度 0〜100 % のバルブは `"scale": 0.9` で 0〜90° 回る。数でない値のときは今の位置のまま。どの部品にも使え、デザイナーでは試しの値で確かめられる |

### アニメーション (`animate`)

部品を点滅させる、回す、動かす、色を変える、絵をコマ送りする、といった動きを付けます。どの部品にも書けます（1 つ、または配列）。

```json
{ "type": "label", "text": "ALARM", "animate": { "preset": "blink", "when": "alarm_active" } },
{ "type": "image", "src": "assets/fan.png", "animate": { "preset": "spin", "time": 1500, "when": "run" } },
{ "type": "panel", "w": 24, "h": 24, "animate": { "prop": "x", "from": 100, "to": 400, "time": 2000, "when": { "tag": "flow", "gt": 0 } } },
{ "type": "image", "src": "assets/c1.png", "animate": { "prop": "frames", "files": ["assets/c1.png", "assets/c2.png", "assets/c3.png"], "time": 600 } }
```

| キー | 意味 |
| --- | --- |
| `preset` | `blink`（1 秒周期の点滅）/ `pulse`（ゆっくりした明滅）/ `spin`（1 回転 2 秒）。ほかのキーで上書きできる |
| `prop` | `opa`（0-100）/ `x` `y` `w` `h`（px）/ `rotation`（度）/ `zoom`（1 = 元の大きさ）/ `bg_color` `text_color` / `frames`（`image`: `files` の絵を順に表示） |
| `from` / `to` | 両端の値（`from` を省くと今の値） |
| `time` / `delay` | 片道の時間と、始まるまでの時間（ミリ秒。`time` の既定は 1000。`frames` では一巡の時間） |
| `playback` / `repeat` | 往復する / 回数（省くとずっと） |
| `path` | `linear`（既定）/ `ease_in` / `ease_out` / `ease_in_out` / `step` |
| `when` | タグ名か条件（`bind` と同じ書き方）。**成り立つ間だけ動き、止まると部品は元に戻ります** |

- 動くのは、その画面（ポップアップ）が表示されている間だけです。見えていない画面のアニメーションは止まっていて、負荷になりません。
- **1 秒に 3 回より速い点滅はできません**（光に敏感な人への配慮。`opa` と色のアニメーションは、その速さまで遅くして警告を出します）。
- `rotation` と `zoom` は `image`（PNG）なら軽く、ほかの部品では描画が重くなります。
- 回転と拡大の軸は部品の中心か、部品の `pivot_x` / `pivot_y` です（針を根元で回す: `"pivot_x": "50%", "pivot_y": 92`）。
- 確認: `hml_runtime project.json --check --render main,a.png --at 600` で、表示からおよそ 600 ms 後の絵を描けます。
- デザイナーでは、プロパティの「アニメーション」で、アニメーションごとのカードに設定します。動かすもの（点滅、ゆっくり明滅、回転、
  薄くする、移動、幅と高さ、回す、拡大縮小、色、絵のコマ送り）を選ぶと、その設定だけが出ます（開始と終了と単位、時間、往復、動き方、
  回数、待ち）。「動く条件」はタグと比較（bind と同じ）で選びます。JSON もカードの下に閉じて残してあります。キャンバスでは再生されないので、
  プレビュー / 実行で確かめます。

### アクション

イベント: `on_click`, `on_press`, `on_release`, `on_long_press`, `on_long_press_repeat`, `on_change`, `on_ready`。ボタンを押し続けている間、`on_long_press_repeat` は PLC のタグの次の `inc` / `dec` / `toggle` を、前のものが終わって（読んで書いて）から出します: 応答の遅い機器でも、離したときに見えていた値のあたりで止まり、そのとき残っている要求は 1 つまでです。別々に押した回数は全部数えます（下の「inc / dec / toggle」）。
値は単一オブジェクトか配列（順に実行）。

**書き込みの順序。** 1 つのアクション列の書き込みは、書いた順に機器へ届きます。`[ set sp 42, set go true ]` なら設定値、次に起動です。スクリプト、レシピの項目（`items` の順）、データ転送も同じで、`tags` に並べた順ではなく、書いた順です（0.10.0 までは `tags` の順に送っていたため、起動のビットを先に並べると「設定値を書いてから起動」が古い設定値で起動しました）。これはドライバーごとに守られます。ドライバーの待ち行列は順序を保ちます。2 つのドライバーの間（設定値はある PLC、起動は別の PLC や MQTT）では順序を約束できません。ドライバーはそれぞれ自分の接続で、自分のペースで送るためです。ハンドシェイクは 1 つのドライバーの中で行ってください。ドライバーに渡る前に 2 回書いたタグ（1 つのアクション列で 2 回、1 回のスクリプトの中）は、最後の値で 1 回だけ、その最後の書き込みの位置で送られます。`set go 1`、`set go 0` はパルスになりません。数ミリ秒の ON は、どのみち PLC のスキャンで見落とされます。パルスが要るときは、ビットを立てて PLC のプログラムに落とさせるか、`on_press` で 1、`on_release` で 0 を書きます。1 つのアクション列で同じタグを 2 回 `set` すると `--check` が助言します（助言なので、そのプロジェクトは動き、装置にも入ります）。

**inc / dec / toggle。** PLC が読み書きするタグ（Modbus TCP / RTU / ASCII、SLMP、FINS、S7、EtherNet/IP の `rw` の行、OPC UA クライアントの `rw` のノード）では、読んで、計算して、書きます: 1 回押すごとに、ドライバーの待ち行列の 1 つの要求になり、ほかの書き込みと合わせて押した順に並びます。順番が来ると、ドライバーはそのアドレスを PLC から読み、読んだ値から計算し（`inc` / `dec` はこれまでどおりタグの `min` / `max` で止まります。`toggle` は 0 と 1 を入れ替えます）、書きます。次の読み出しの前に 3 回押すと 3 増えます。`set 100` のあと `inc` は 101 を書き、`inc` のあと `set 100` は 100 のままです（1 つのアクション列の中でも同じで、`[set 5, inc, set 7]` は 5 を書き、5 を読んで 6 を書き、次に 7 を書きます。`inc` のあとの `set` が前の `set` の代わりになることはありません）。押した操作をまとめることはありません。読んだ値は、読み出しと同じようにタグの値になります。読み込みか書き込みが断られたら、その操作は書かず、バッジで知らせます（「書き込めませんでした: <タグ> (機器が拒否)」）。次に押したときは新しく読みます。時間切れや、ありえない返事のときは、ほかの要求と同じく接続し直します: 待っていた操作は捨てて知らせ（「書き込めませんでした: <タグ> (応答なし)」）、あとで送り直すことはありません。`inc` を 2 回送ると 2 回数えてしまうからです。シリアルの線で黙っているユニット: その操作だけバッジで知らせてやめ、線は開き直しません。直近の読み込みに返事がなかったユニット（読み込みの間をあけて休んでいる間も）には何も聞きません: 押した操作はすぐ断ってバッジで知らせ（「書き込めませんでした: <タグ> (応答なし)」）、読みも書きもせず、待ち時間も足しません（シリアルの線では、時間切れになった読み込みの返事が遅れて届き、押した操作の読み込みと取り違えて、誰も選んでいない値を書いてしまうからです）。そのユニットが周期の読み込みに答えたら、`inc` / `dec` / `toggle` はまた送ります。PLC が読み返さないタグ（`"access": "wo"`）と MQTT の `subscribe` のタグは PLC の値から数えられないので、`inc` / `dec` / `toggle` は断り（「書き込めませんでした: <タグ> (書き込めないタグ)」）、`--check` が名前を挙げます。こうしたタグは `set` で書いてください。HMI のタグは、持っている値からその場で数えます。約束するのは、このランタイムが操作を受け付けた順番までです。読んでから書くまでの間に別の HMI や PLC のプログラムが値を変えても、それは見えません。複数のパネルのすべての操作を数える必要があるカウンターは PLC 側に作ってください（HMI はビットを立て、PLC が 1 を足す）。OPC UA クライアント: ゲートウェイのサーバーは、書いた直後に古い値を返すことがあります（レビュー Q5B-4）。これはこの約束の範囲外です。（0.13.0 までは最後に読んだ値から数えていたため、次の読み出しの前に 2 回押すと同じ値を書き、+2 ではなく +1 でした。）

```json
"on_click": [
  { "action": "set",    "tag": "run", "value": false },
  { "action": "toggle", "tag": "lamp" },
  { "action": "inc",    "tag": "speed", "by": 10 },
  { "action": "dec",    "tag": "speed", "by": 10 },
  { "action": "goto",   "screen": "settings", "anim": "slide_left" },
  { "action": "back" },
  { "action": "popup",  "screen": "temp_detail", "set": { "detail_unit": 2 } },
  { "action": "close" },
  { "action": "reload" },
  { "action": "exit" },
  { "action": "restart" },
  { "action": "system" },
  { "action": "login" },
  { "action": "logout" },
  { "action": "call", "fn": "system.apply", "arg": "network" },
  { "action": "script", "code": "if tag.temp > tag.temp_hi then tag.run = false end" },
  { "action": "script", "name": "reset_counters" }
]
```

`script` は Lua スクリプトを実行します。`code` にその場で書くか、`name` で project.json の `scripts` に
定義したスクリプトを呼びます（下記「スクリプト (Lua)」）。

`login` はログイン画面を開き、`logout` はログアウトします（→「ユーザー管理」）。

`system` は組み込みのシステム設定画面（下記）を開きます。`call` はランタイムに登録された名前付きアクションを呼びます。
いくつかの関数はランタイムの内部用で、プロジェクトからは使えません: `user.key`、`user.select`、`user.cancel`（ログイン画面の
キー。プロジェクトから呼ぶと断られる）、`system.refresh`、`system.leave`（システム設定画面）。`--check` は問題として知らせ、
デザイナーの候補にもありません。`lang.set`、`user.login`、`user.logout` は動作 `language`、`login`、`logout` と同じです。
今も動きますが、`--check` はその動作を使うよう助言し、デザイナーの候補は動作だけです。

`restart` は Raspberry Pi（fbdev / drm バックエンド）では OS を再起動し、PC（SDL バックエンド）ではアプリを
再起動します。`"what": "app"` / `"system"` で明示もできます。OS の再起動は `systemctl reboot` を `sudo -n`
経由で呼ぶので、サービスを一般ユーザーで動かしている Pi では一度だけ次を実行してパスワードなしで許可してください
（許可がない場合はアプリの再起動にフォールバックします）。

```
sudo ./tools/rpi/install_service.sh --sudoers
```

`anim`: `none` / `fade` / `slide_left` / `slide_right` / `slide_top` / `slide_bottom` / `over_left` / `over_right`

#### ポップアップ（`popup` / `close`）

画面ファイルに `"popup": true` を書くと、その画面は今の画面の上に重ねて開く**ポップアップ**になります
（画面として切り替わることはありません。`goto` で指定しても開くだけです）。

```json
{ "name": "temp_detail", "popup": true, "w": 420, "h": 260, "dim": true, "level": 0,
  "style": { "bg_color": "#1f2a38", "radius": 10 },
  "children": [ ...,  { "type": "button", "text": "Close", "on_click": { "action": "close" } } ] }
```

- 大きさと位置は部品と同じ `w` `h` `x` `y` `align`（既定: 60 % × 60 %、中央）。`dim: false` で下の画面を暗くしない。
- 開いている間、下の画面には触れません（モーダル）。ポップアップからさらにポップアップを開けます（上に重なる）。
- 閉じるのは `close`（いちばん上のもの。`"screen"` で名前を指定もできる）、`back`（ポップアップの中ではそれを閉じる）、
  画面の切り替え（`goto` / `back` / ログイン画面）です。
- `popup` の `"set": { "タグ": 値 }` は、開く前にタグへ書き込みます。どの装置の詳細かを渡すのに使います（機器と通信できないタグには、`set` と同じく書きません）
  （ポップアップの中の部品はそのタグや、それをもとにスクリプトで用意したタグを表示する）。デザイナーでは、動作の下にタグ 1 つにつき 1 行（タグと値）で書きます。
- `level` は画面と同じで、足りなければログイン画面が出て、ポップアップは開きません。
- 一度作ったポップアップは閉じても残して使い回すので、何度開閉してもメモリは増えません。閉じている間は部品を更新せず、
  開いたときに最新の値にします。

## スクリプト (Lua)

固定のアクション（`set` / `inc` / `goto` …）では書けない条件分岐や計算は、Lua 5.4 のスクリプトで書けます。
project.json の `scripts` に定義し、`trigger` で実行のタイミングを選びます。

```json
"scripts": [
  { "name": "init",       "trigger": "startup",  "code": "total = 0" },
  { "name": "totalizer",  "trigger": "interval", "interval_ms": 1000,
    "code": "if tag.run then total = total + tag.flow / 3600  tag.total = total end" },
  { "name": "temp_alarm", "trigger": "tag", "tags": ["temp", "temp_hi"],
    "code": ["local high = tag.temp > tag.temp_hi",
             "if high and not tag.alarm then log('temperature high: ' .. tag.temp) end",
             "tag.alarm = high"] },
  { "name": "enter_setup", "trigger": "screen_show", "screen": "settings", "code": "tag.pin = ''" },
  { "name": "reset_counters", "code": "total = 0  tag.total = 0" },
  { "name": "recipes", "trigger": "startup", "file": "scripts/recipes.lua" }
]
```

| `trigger`                     | 実行されるとき                                                                                                   |
| ----------------------------- | ---------------------------------------------------------------------------------------------------------------- |
| `startup`                     | 起動時に 1 回（最初の画面を表示する前、定義順）。共通の関数や変数の定義に使う                                    |
| `interval`                    | `interval_ms` ミリ秒ごと（既定 1000、最小 10）                                                                   |
| `tag`                         | `tags`（配列）のどれかの値が変わったとき。`event.tag` / `event.value` で変化したタグが分かる                     |
| `screen_show` / `screen_hide` | 画面が表示された / 別の画面に切り替わったとき。`screen` で画面を限定（省略時はすべての画面）。`event.screen` に画面名 |
| `manual`（既定）              | 自動では実行しない。`{ "action": "script", "name": "..." }` や Lua の `run("...")` から呼ぶ                      |

- コードは `code`（文字列、または行の配列）か `file`（project.json からの相対パスの `.lua` ファイル）で指定します。
  `"enabled": false` で無効化できます。
- スクリプトは画面と同じくメインスレッドで実行されます。全スクリプトが 1 つの Lua ステートを共有するので、
  `startup` で定義したグローバル変数や関数を他のスクリプトから使えます。
- ホットリロード（F5 / `SIGHUP`）でスクリプトも読み直されます。Lua のグローバル変数は初期化され、`startup`
  スクリプトがもう一度実行されます（タグの値は維持されます）。
- エラー（文法エラー、未定義のタグ、タグが受け取らない値など）はログに `[hml ERROR] script '<name>': <name>:<行>: ...` と出力され、
  そのスクリプトの実行だけが中断されます。500 ms を超えて動き続けるスクリプト（無限ループなど）も打ち切られます。これは `pcall` やコルーチンでは受け止められません。検索（`string.find` など）が扱えるのは 1 MB までの文字列と 1024 バイトまでのパターンで、ファイナライザー（`__gc`）は使えません。
  スクリプトが使えるメモリにも上限があります（プロジェクトのスクリプト全体で 32 MB）。それを超えて確保しようとした
  スクリプト（伸び続ける文字列や表など）は "not enough memory" で失敗し、ランタイムとほかのスクリプトは動き続けます。
- `tag` トリガーのスクリプトが自分で書いたタグの変化では、自分自身は再実行されません（他のスクリプトは実行されます）。
- **スクリプトは、自分が書いた値を 1 回の実行の間だけ読み返します。** PLC が読むタグは次の読み出しまで変わりませんが、同じ実行の中で `tag.x = 5` のあと `tag.x` を読むと 5 です: 書いたとおりの値（`int` タグに `true` を書くと `1`）、何度か書けば最後の値、機器に渡した書き込みだけ（断られた書き込み - エラー、接続がない、まだ読んでいない - は残しません）。続くのは 1 回の実行の間です（1 つのトリガーの実行。その途中で動かしたスクリプトも含む）: 次の実行も、エラーや時間切れで終わった後の実行も、タグを読み直します。後の実行で再開したコルーチンは、その実行の書き込みを見ます。1 つのアクション列も 1 回の実行です: 列の中のスクリプトは、列でその前の `set` が書いた値を読むので、`[set d=5, スクリプト tag.d = tag.d + 10, inc d]` は 16 を書きます（0.14.0 までは、スクリプトが読んだ値に 10 を足したので、PLC が 0 なら 11 でした）。その前の `inc` / `dec` / `toggle` の結果は PLC を読んだときに初めて計算されるので、スクリプトはタグの値を読みます。これはトランザクションではなく、PLC が値を受け取ったという意味でもありません: タグ自体は変わりません - 画面、アラーム、ログ、データログ、MQTT と OPC UA は、次の読み出しまで PLC から読んだ値を表示し続けます。HMI のタグと `"wo"` の行は、もともと書いた値を持っています。

### Lua から使えるもの

| API                                   | 内容                                                                                                    |
| ------------------------------------- | ------------------------------------------------------------------------------------------------------- |
| `tag.name` / `tag["sys.about.host"]`  | タグの読み書き。bool タグは `true` / `false`、int は整数、float は実数、string は文字列。書き込みはほかの書き込みと同じに確かめ、タグが受け取らないときはエラー: `min` / `max` の外（範囲に丸めない）、`int` への小数（四捨五入しない）、数値でない文字列、`true` `false` `on` `off` `1` `0`（大文字小文字は問わない）でない文字列、ランタイムが報告するタグ。機器が今は受け取れないとき（接続がない、まだ読んでいない、読み取り専用の行、`write_ranges` の外、アドレスに収まらない値）も書かないが、エラーにはしない: タグは値を変えず、ログにタグごとに 1 回、画面に「書き込めませんでした」の印。未定義のタグはエラー |
| `goto_screen("name" [, "anim"])`      | 画面を切り替える（`anim` 省略時は `fade`）。画面がなければ `false` を返す                               |
| `back()` / `current_screen()`         | 前の画面に戻る / 表示中の画面名                                                                         |
| `run("name")`                         | 別のスクリプトを実行                                                                                    |
| `call("fn" [, "arg"])`                | `call` アクションと同じ（ランタイムに登録された名前付きアクション）                                     |
| `log(...)` / `print(...)`             | ログに出力（`[hml INFO ] [script] ...`）                                                                |
| `warn(...)`                           | 警告としてログに出力（`[hml WARN ] [script] ...`）                                                      |
| `millis()`                            | 起動からの経過ミリ秒                                                                                    |
| `tag_ok("name")`                      | タグの値が今の値なら `true`: 機器とつながっていて読み終わっていて、値があり、古くない。`from` に書いた元のタグも同じ。HMI のタグは `true`。スクリプトが自分で判断するときに使う（`if tag_ok("temp") then ... end`） |
| `os.time()` / `os.date(fmt)` / `os.clock()` | 時刻（`os.date("%H:%M:%S")` など）                                                                |
| `event`                               | 実行のきっかけ: `event.trigger`（`startup` / `interval` / `tag` / `screen_show` / `screen_hide` / `action`）、`event.tag`、`event.value`、`event.screen` |
| 標準ライブラリ                        | `string` / `table` / `math` / `utf8` / `coroutine` と基本関数。ファイルとプロセスの操作（`io`、`os.execute`、`require`、`load` など）は使えません |

bool タグは Lua の真偽値です。`if tag.run then` と書いてください（`tag.run == 1` は常に偽になります）。

デモプロジェクトの `auto_speed` スクリプト（Auto mode かつ Run のとき、温度に応じて速度設定値を動かす）が例です。

## ロギング

変数（タグ値）、アラーム、オペレーターの操作を記録できます。どれも project.json に設定を書いたものだけが
有効になり、それぞれ別の SQLite データベース（`logs/` フォルダ）に記録され、CSV で取り出せます。
ランタイム自身のメッセージ（スクリプトのエラーなど）の記録は、次の「システムログ」です。

共通の設定キー:

| キー             | 既定値                                   | 内容                                         |
| ---------------- | ---------------------------------------- | -------------------------------------------- |
| `enabled`        | `true`                                   | `false` で設定を残したまま記録を止める（アラームの監視と表示は続く） |
| `path`           | `logs/data.db` / `alarm.db` / `operation.db` | データベースファイル（project.json からの相対） |
| `retention_days` | `30`                                     | これより古い行を削除（`0` = 無期限）         |
| `max_rows`       | 変数 `1000000`、ほかは `100000`          | これを超えたら古い行から削除（`0` = 無制限）。1000 以上。小さい数は 1000 にし、`--check` が知らせます |
| `max_size_mb`    | `1000`                                   | データベースの容量（MB）がこれを超えたら古い行から削除（`0` = 無制限）。1 行に多くのタグを入れるグループは行が大きくなるので、行数だけでは容量を抑えられない |
| `commit_s`       | `5`（データログ）、`1`（アラームと操作ログ） | ファイルに書く間隔（秒、1〜60）。1 秒ごとだと、5 タグのデータログで SD カードに 1 日約 1.4 GB 書いていました |

書き込みは `commit_s` 秒ごと（既定はデータログ 5 秒、アラームと操作ログ 1 秒。SD カードへの書き込みを減らすため）にバックグラウンドでまとめて行います（電源断で、まだ書いていない分が
失われることがあります）。ファイルにしばらく書けないとき（使用中、容量不足、読み取り専用になった SD カード）は、行をメモリーに残して、
書けるようになってから書きます。どちらもシステムログに出ます。
設定の変更はランタイムの再起動で反映されます。

### 変数ロギング (`data_log`)

タグをグループにまとめ、グループごとに記録のタイミングを決めます。1 回の記録（サンプル）には、その時点の
グループ内の全タグの値が入ります。

```json
"data_log": {
  "groups": [
    { "name": "process", "trigger": "interval", "interval_ms": 1000, "tags": ["temp", "pressure", "level"] },
    { "name": "state",   "trigger": "change", "tags": ["run", "mode"] },
    { "name": "batch",   "trigger": "tag", "trigger_tag": "batch_done", "tags": ["total", "recipe"] },
    { "name": "report",  "trigger": "manual", "tags": ["total"] }
  ]
}
```

| `trigger`          | 記録されるとき                                                                                   |
| ------------------ | ------------------------------------------------------------------------------------------------ |
| `interval`（既定） | `interval_ms` ミリ秒ごと（既定 1000、最小 100）                                                  |
| `change`           | グループ内のタグのどれかが変化したとき。`interval_ms` を付けると、その時間内は 1 回にまとめる    |
| `tag`              | `trigger_tag` がオフ（0 / 空）からオン（0 以外）になったとき                                     |
| `manual`           | `{ "action": "call", "fn": "data_log.sample", "arg": "report" }`（Lua: `call("data_log.sample", "report")`）で記録 |

CSV はグループごとに、時刻 + タグごとの列になります（bool は 1 / 0）。どのログの CSV（データ、アラーム、操作、システム）も、最後の列は `utc_offset` で、その行の現地時刻の UTC との差（`UTC+09:00`）です。夏時間が終わるときに 2 回来る 1 時間を、この列で見分けられます。

```
hml_runtime --export-data-log process.csv projects/demo/project.json --group process
```

画面からは `{ "action": "call", "fn": "data_log.export", "arg": "process" }`（`arg` は `グループ` または
`グループ,出力先`。出力先を省くとデータベースと同じフォルダ、`arg` が空なら全グループ）。
出力先（ここと `alarm_log.export` / `operation_log.export` / `system_log.export`、`recipe.export` / `recipe.import`）は、プロジェクトのフォルダーの中の
`.csv`（`exports/day.csv`）か、USB メモリーの中だけです。それ以外は断り、`security.log` に残します（プロジェクトが装置自身の
ファイルを上書きできないように）。`recipes.path` はプロジェクトの中のフォルダーです。`--check` では何も書き出しません。どの CSV でも、`=` `+` `-` `@` で始まるセル（数値を除く）には先頭に `'` を付けます。プロジェクトが指すファイル（フォント、スプラッシュ、画面、証明書）はプロジェクトのフォルダーの中だけです（絶対パスと `..` は使えません。Windows のデバイス名 - `con.json`、`nul.txt`、`aux/x.png`、`COM1` など - も、どの OS でも使えません。Linux で作ったプロジェクトを Windows へデプロイすることがあるためです）。`display.width` / `height` は 1 から 8192、ウィジェットの入れ子は 64 段までです。

画面、スケジュール、スクリプトから始めた書き出し（`upload.run` のファイル、アラーム集計、USB メモリーへのバックアップも）は、画面の
横で動きます。ファイルを書いている間も、HMI は描画と操作を続けます（100 万行のデータログで 15 秒ほど）。
複数を始めると 1 つずつ順に書きます。同じファイルは、待っている間も書いている間も 2 度目を始めません。待てるのは 32 個までです（ログの送信は、ファイルがいくつあっても 1 個と数えます）。受け付けなかったものはエラーです。`sys.export.error` が 1 になり、状態は `… 失敗 - すでに書き込み中です` / `待っている処理が多すぎます` になります。ファイルは
`<名前>.part` として書き、全部そろってから本来の名前になります。ランタイムの停止やディスクの満杯で、途中までのファイルは残りません（停電のあとは、ランタイムが名前を付けた書き出しの `.part` を次の起動時に消します）。中身は
書き出しを始めた時点の行です。タグ: `sys.export.busy`（動いているか待っている間 1）、`sys.export.status`（`データログ process: 書き込み中 …`、
続いて `… 86400 行を書き込みました` または `… 失敗 - <理由>`）、`sys.export.error`（書き出しやアップロードのうち、最後の実行が失敗したままの種類があれば 1。そのとき状態は、いちばん新しい結果の後ろにその種類を出します: `(書けなかったもの: Upload a)`）。ボタンの横に出してください。
中が壊れたログのデータベースは、起動のたびに（HMI の横で）、また読み取りに失敗したときに調べます。ファイルは
`<名前>.db.damaged-<時刻>` として残し、新しいものを始めます。データベースを読めない書き出しは失敗します（`--export-*` は 5 で終了。「0 行」とは書きません）。
消す行が多いログ（`max_rows` を下げた、長く止まっていた）は、最初の画面の前ではなく、HMI が動いている間に削ります。

#### 画面で見る: `trend`（トレンド履歴）

変数ロギングのグループを、時間の窓を指定して折れ線で表示します。

```json
{ "type": "trend", "group": "process", "w": "100%", "h": 300, "range_s": 3600,
  "tags": ["temp", { "tag": "pressure", "color": "#e91e63" }] }
```

| キー         | 内容                                                                             |
| ------------ | -------------------------------------------------------------------------------- |
| `group`      | 変数ロギングのグループ                                                           |
| `tags`       | 表示するタグ（省略時はグループの全タグ、8 本まで）。`{ "tag", "color", "label" }` で色と凡例の名前も指定（`label` は `texts` の `"@ID"` も可） |
| `legend`     | `false` で凡例を出さない（既定 `true`）。ボタンの横に収まらない凡例は、次の行に回る |
| `limits`     | グラフを横切る破線（上限と下限など、8 本まで）: `[{ "value": 80, "label": "上限", "color": "#ffc107" }]`。`label` を省略すると値を出す。縦軸が自動のときは線が入る範囲になる。`min` / `max` の外の線は描かない |
| `range_s`    | 表示する期間（既定 3600 秒）。`−` / `+` で 2 倍 / 半分（1 分〜1 年）              |
| `min` / `max`| 縦軸の範囲（省略時はデータに合わせる）                                           |
| `buckets`    | 横の点数（既定 200）。各点はその区間の最小値と最大値の 2 本の線になる              |
| `refresh_ms` | 「今」を表示している間の更新周期（既定 2000）                                     |

- 各点は時間の区間で、その区間の**最小値と最大値**を描くので、長い期間を表示しても短いピークが消えません。
- `◀` `▶` で半分ずつ移動、「Now」で最新に戻ります（最新を表示している間は自動で更新し、期間の後に「(更新中)」と出ます。2 つの言葉は `"labels": { "now", "live" }` で変えられ、`"live": ""` なら出しません）。グラフに触れると、
  その時刻の値（区間に幅があれば最小..最大）が出ます。
- 変数ロギングは、記録と同時に**1 分ごとの要約**（各タグの最小と最大と最後の値、テーブル `minute`）を書きます。
  1 区間が 1 分以上の長い期間はこの要約を読み、要約がまだない部分（今の 1 分と、以前のバージョンで記録した期間）
  だけ記録そのものを読みます。100 万件の記録でも数十 ms で描けます（要約がなければ数秒）。
- 読み出しは別スレッドで行うので、長い期間を表示しても画面は止まりません。
- デザイナーでは: 新しいトレンドの `tags` を入れて、その下の「このタグのロギンググループを作る」を押します。それを 1 秒ごとに記録するグループができ
  （`trend`、`trend2` …。いつどの間隔で記録するかは Logs タブで変えます）、変数ロギングがオンになり、`group` が設定されます。グループがまだ記録していないタグも、同じボタンで足せます。

#### 画面で見る: `bar_chart`（時間別の生産数）

変数ロギングのグループの 1 つのタグを、時計に合わせた時間の区切りごとに 1 本の棒で出します。1 時間ごとにカウンターがいくつ増えたか、シフトごとの最後の値、など。

```json
{ "type": "bar_chart", "w": 600, "h": 260, "group": "production", "tag": "production_count",
  "mode": "increase", "bucket_s": 3600, "bars": 12, "target": 60 }
```

| キー | 内容 |
| --- | --- |
| `group`、`tag` | 変数ロギングのグループと、それが記録しているタグ |
| `mode` | `increase`（既定）: 区切りごとにタグが増えた分（カウンター）。`value`: 区切りごとの最後の値 |
| `bucket_s` | 1 本 = この秒数（60〜86400、既定 3600）。時計に合わせて区切ります（ちょうどの時） |
| `bars` | 本数（1〜48）。右がいちばん新しい。既定 12、`start: "day"` なら 1 日分（1 時間なら 24 本） |
| `start` | `now`（既定）: 今までの最後の何本。`day`: 0 時から（1 時間 × 24 本 = 今日。これからの時間は空） |
| `max` | 目盛りの上（省くと、いちばん高い棒か目標の少し上） |
| `target`、`target_color` | この値に線を引きます（数値、または `{ "tag": "hourly_target" }`） |
| `color`、`decimals`、`show_values` | 棒の色、棒の上の数値（既定は小数 0 桁、表示する） |
| `label` | 棒の下の時刻。strftime の書式（既定: 1 時間なら `%H`、1 時間未満は `%H:%M`、1 日なら `%m/%d`） |
| `refresh_ms` | 表示している間、ログを読み直す間隔（既定 10000） |

- まだ終わっていない区切りの棒は薄く出ます。カウンターが戻ったとき（日やシフトが変わった）は、その区切りでは 0 から数え直します。
- 最初の棒は、その前の記録がなければ、区切りの中の最初の記録から数えます。
- カウンターは周期（`"trigger": "interval"`、1 分で十分）か変化で記録します。`--check --render` はログを読まないので、棒は空です。

### アラーム (`alarms`)

タグに対する条件を定義します。条件が成立したとき（発生 `raised`）、成立しなくなったとき（復帰 `cleared`）、
確認（アクノリッジ）されたとき（`acked`）に 1 行ずつ記録されます。

```json
"alarms": {
  "ack_level": 1,
  "items": [
    { "name": "temp_high", "tag": "temp", "condition": "gt", "value_tag": "temp_hi",
      "severity": "warning", "message": "Temperature high" },
    { "name": "level_low", "tag": "level", "condition": "lt", "value": 10, "message": "Tank level low" },
    { "name": "estop", "tag": "estop", "severity": "critical", "message": "Emergency stop" }
  ]
}
```

| キー                  | 内容                                                                                               |
| --------------------- | -------------------------------------------------------------------------------------------------- |
| `name` / `tag`        | アラーム名（一意）と、監視するタグ                                                                 |
| `condition`           | `true`（既定: タグがオン / 0 以外）、`false`、`eq` `ne` `gt` `lt` `ge` `le`（`==` `!=` `>` `<` `>=` `<=` も可） |
| `value` / `value_tag` | 比較する値。`value_tag` を書くと、別のタグの現在値と比較する（設定値タグをしきい値にできる）       |
| `severity`            | `warning`（既定）/ `critical` / `info` など。記録されるだけで、動作は変わらない                    |
| `equipment`           | アラームが属する設備や場所（`texts` の `"@ID"` も可）。`alarm_list` の `equipment` 列に出る |
| `message`             | 記録するメッセージ（省略時はアラーム名）                                                           |
| `ack`                 | `true`（既定）: 確認されるまで「発生中のアラーム」に残る。`false`: 復帰すれば消える（確認は不要）    |
| `delay_ms`, `clear_delay_ms` | 条件がこの時間続いてから発生、外れてこの時間たってから復帰（ms、既定 0）。しきい値の前後でばたつく信号のため |
| `deadband`            | 発生したあと、比較（`gt` `lt` `ge` `le`）はしきい値からこの幅だけ戻るまで復帰しません。`gt` 80 で `deadband` 2 なら 78 以下で復帰 |
| `suppress_tag`, `suppress_condition`, `suppress_value` | 抑制の条件。`suppress_tag` が条件（`condition` と同じ書き方）を満たす間は、このアラームを出さない（下の「抑制とシェルビング」） |
| `shelvable`           | `false`: 作業者がシェルビングできない（非常停止など）。既定 `true`（`"severity": "critical"` は `false`） |
| `ack_level`（全体）   | 確認に必要なユーザーレベル（既定 0 = 誰でも。ユーザー管理を使うとき）。足りなければログイン画面が出る |
| `shelve_level`（全体） | シェルビングに必要なユーザーレベル（既定 = `ack_level`） |
| `shelve_minutes`（全体） | 作業者が選べるシェルビングの時間（分。1〜1440。既定 `[30, 60, 480]`） |
| `shelve_reasons`（全体） | シェルビングのときに選ぶ理由（`texts` の `"@ID"` も可）。書くと、どれかを選ばないとシェルビングできない |
| `first_out`           | ファーストアウトのグループ名。同じグループで最初に出たアラームに印（`1ST`）が付く（下の「大量発生とファーストアウト」） |
| `procedure`           | 作業者ができる対処: `{ "steps": [ { "text", "image" } ], "contact" }`（下の「対処手順」） |
| `flood_count`, `flood_minutes`（全体） | `flood_minutes` 分（既定 10）のうちに `flood_count` 件（既定 10。0 = 見ない）出たら大量発生 |

- 状態（発生中か、確認済みか）は再起動しても残ります（データベースから読み戻します）。止まっている間に
  発生していたアラームは起動時刻で発生、止まっている間に消えたアラームは起動時刻で復帰として記録されます。
  状態が変わっていないアラームは記録し直しません。
- PLC のドライバーが読むタグのアラームは、PLC から最初の値が届くまで待ちます。
  届くまではタグは初期値のままなので、発生も復帰も記録しません（起動時に PLC がつながらなければ、
  止めたときの状態のままです）。それ以外のタグ（スクリプト、シミュレーション）は最大 10 秒待ちます。
- アラームのログ（`logs/alarm.db`）が壊れていたら `alarm.db.damaged-<時刻>` として残し、新しく作り直します。ログがまったく使えないときも、
  アラームの判定と表示は続けます（記録できない理由はシステムログに出ます）。
- 記録される列は、時刻、名前、`raised` / `cleared` / `acked`、重要度、メッセージ、そのときのタグ値、確認した人です。
  以前のバージョンで作ったデータベースには、開いたときに列が追加されます。
- 確認は操作ログにも記録されます（種別 `alarm`）。
- タグ: `sys.alarm.active`（発生中の数）、`sys.alarm.unacked`（未確認の数）、`sys.alarm.unchecked`（今は監視できないアラームの数: PLC がタグの値を返さない、またはその通信が切れている）、`sys.alarm.latest`（最初に見るべきアラームのメッセージ:
  いちばん重大なもの、その中では未確認のもの、その中ではいちばん新しいもの）、`sys.alarm.latest_severity`。
- 動作: `{ "action": "call", "fn": "alarm.ack", "arg": "<名前>" }`（`arg` 省略 = いちばん新しい未確認）、
  `{ "action": "call", "fn": "alarm.ack_all" }`、`{ "action": "call", "fn": "alarm.shelve", "arg": "<名前>" }`（シェルビングの画面を開く）。

#### 抑制とシェルビング

アラーム管理の規格（ISA-18.2 / IEC 62682）の、出すべきでないアラームを出さない仕組みです。

- **抑制（設計で決める）**: 装置の停止中や段取り中など、出ても意味のないアラームを条件で止めます。
  例: `"suppress_tag": "running", "suppress_condition": "eq", "suppress_value": 0` なら、止まっている間は「流量が低い」を出しません。抑制のタグに装置の値がないとき（アドレスを拒否された、ドライバーの通信が 3 秒以上切れている、起動してまだ読めていない）は抑制しません: `suppress_tag` がないものとしてアラームを出し、タグに値が戻るまで「監視できないアラーム」（`sys.alarm.unchecked`）に数えます。
- **シェルビング（作業者が決める）**: アラーム一覧の行を**長押し**すると、そのアラームを選んだ時間だけ出さないようにできます
  （理由を選ぶ設定もあります）。時間が来ると自動で戻り、条件が成り立っていれば新しいアラームとして出ます（確認が要ります）。
  シェルビング中の行を押すと「今すぐ戻す」を選べます。シェルビング中のアラームは一覧の下に灰色で残り、隠れません。
  再起動しても続きます。一覧の `shelve_on_hold: false` で長押しを止められます。シェルビングは、今からその長さより先には終わりません。時計が戻されたときは終わりの時刻も一緒に動かします（記録し、ログに出します）。終わりが今日でないときは、一覧に日付も出します。
- どちらも、出ていたアラームは復帰になります（シェルビングは、した人の確認も記録します）。抑制やシェルビングの間に条件が成り立った
  ことは `suppressed` として記録に残ります（成り立つたびに 1 行）。ほかに `shelved`（値は「戻る時刻 ms と理由」）、`unshelved`
  （人の名前がなければ時間切れ）を記録します。シェルビングと解除は操作ログにも残ります。
- 抑制中やシェルビング中のアラームは、発生中や未確認の数、バナー、音、メール、画面消灯からの復帰に数えません。
  タグ `sys.alarm.shelved` はシェルビング中の数です。
- 一覧の表示文字: `labels` の `shelved`（状態の列）、`shelved_event`、`unshelved_event`、`suppressed_event`、`flood_event`、`flood_end_event`（履歴）。

#### 大量発生とファーストアウト

- **大量発生（アラームフラッド）**: 決めた時間（`flood_minutes`、既定 10 分）のうちに決めた件数（`flood_count`、既定 10 件。ISA-18.2 で
  1 人の作業者が扱える目安）以上出ると、大量発生とみなします。確認の要らないアラーム（`"ack": false`。記録のためのお知らせ）は数えません。その間は:
  - アラーム一覧のいちばん上に赤い行「ALARM FLOOD: N alarms - most severe first」（`labels` の `flood`）が出て、
    **重い順、同じ重さなら古い順**に並びます。最初に出たものほど原因に近いからです。
    バナーも同じ順で、頭に印が付きます。
  - メールは、アラームごと（発生や復帰）ではなく、大量発生の始まり（`flood`）と終わり（`flood_end`）の 1 通ずつになります。
    この 2 通は、メールの重要度の絞り込みに関係なく送ります。
  - 記録に名前 `(flood)` で `flood`（値: 時間内の件数）と `flood_end`（値: 大量発生の間に出た件数）が残ります。
    タグ `sys.alarm.flood` が 1 になります。時間内の件数が半分を下回ると終わります。
- **ファーストアウト**: 1 台のポンプのトリップで、圧力、流量、温度のアラームが続けて出るような場合に、
  原因を見分けます。関係するアラームに同じ `first_out`（グループ名）を付けると、
  グループのアラームがひとつも出ていないときに最初に出たものに、状態の列で `1ST`（`labels` の `first_out`）
  の印が付きます。グループがすべて復帰して確認されると、次に出たものがまた最初になります。

#### 対処手順: アラームのときにすること

新人や夜勤の人が、保全の人を呼ぶ前にできることを、装置の画面で 1 ページに 1 手順ずつ出します:

```json
{ "name": "temp_high", "tag": "temp", "condition": "gt", "value_tag": "temp_hi", "message": "@alarm_temp_high",
  "procedure": { "steps": [ { "text": "@proc_valve", "image": "assets/procedures/valve_v3.png" },
                            { "text": "@proc_filter", "image": "assets/procedures/filter_f2.png" },
                            "10 分たっても下がらなければ、保全を呼んでください。" ],
                 "contact": "保全 内線 123" } }
```

- 1 つの手順は、文（`texts` の `"@ID"` も可）、プロジェクトの写真、またはその両方です。文字列だけなら文の手順です。20 手順まで。
- `alarm_list` と `alarm_banner` は、手順のあるアラームの行の右端に **手順** ボタンを出します（部品に
  `"procedure": false` で出さない）。押すと画面の上に手順が開きます: アラーム、「手順
  2 / 3」、文と横に写真（幅の狭い画面では下に）、どのページにも連絡先、**戻る** / **次へ**、
  最後のページで **終わった**。長い文はスクロールし、ボタンは 480x320 でも同じ場所に残ります。
- PNG は場所いっぱいに縦横比を保って大きくします。JPEG / BMP はそのままの大きさです（小さくしておいてください）。写真がないと、
  そのページにそう出ます。`--check` で先に見つかります。
- 操作ログに「procedure opened」「procedure done」が、ユーザーと一緒に残ります。
- ボタンから: `{ "action": "call", "fn": "alarm.procedure", "arg": "temp_high" }`（`""`: 手順のある、確認していない一番新しいアラーム）。
- デザイナーでは、アラームの表の行の **手順** ボタンで、手順を順に（文、写真は画像と同じ選び方）と連絡先を書きます。

#### 集計を画面に出す: `alarm_summary`

期間を選んで、アラームごとの**発生回数**と**発生していた時間の合計**を出す部品です（「何が一番多いか」「何で一番長く止まったか」）。
アラームのログから、その場で数えます。

```json
{ "type": "alarm_summary", "w": "100%", "h": 300, "days": 7, "sort": "count", "rows": 10 }
```

| キー         | 内容                                                                                          |
| ------------ | --------------------------------------------------------------------------------------------- |
| `days`       | 期間: 直近 N 日（既定 7、`0` = すべて）。部品の上のドロップダウンでも 24 時間 / 7 日 / 30 日 / すべて を選べる |
| `sort`       | `count`（回数の多い順。既定）/ `time`（時間の長い順）。部品の上でも選べる                      |
| `rows`       | 上位 N 件を出す（既定 10）                                                                    |
| `severity`   | この重要度だけ（省くとすべて）                                                                |
| `bars`       | 数字の横に棒を出す（いちばん大きい値に対する割合。既定 `true`）                               |
| `refresh_ms` | 表示中に数え直す間隔（既定 5000）。アラームの状態が変わったときは、すぐ数え直す                |
| `kpis`       | `true`: 一覧の上に、アラーム管理の数字を目安（ISA-18.2 / EEMUA 191）と並べて出す。目安を超えると赤（既定 `false`。下の表） |

`kpis` の数字（選んだ期間のもの。確認の要らないアラーム `"ack": false` は数えない）:

| 数字 | 目安 | 意味 |
|---|---|---|
| 1 日の件数 | 144 以下（10 分に 1 件） | 1 人の作業者が落ち着いて扱える数。288 を超えると扱いきれない |
| 10 分の最大 | 10 以下 | どの 10 分を取っても、これより多く出ていない |
| 大量発生 | 1% 未満 | 大量発生（`flood_count` 件以上。既定 10 件）があった 10 分間の割合 |
| ばたつき | 0 | 1 分のうちに 3 回以上出たアラームの数（不感帯や遅れの設定を見直す） |
| 出っぱなし | 5 以下 | 24 時間より長く出たままのアラームの数（意味のないアラームか、直されていない問題） |
| `labels`     | 部品の中の文字（書かなければシステム画面の言語で出る）: `empty` `alarm` `count` `time` `day` `week` `month` `all` `by_count` `by_time` |

- 1 行は、アラームのメッセージ、回数、時間（`時:分:秒`。24 時間を超えても時間のまま）、棒です。右上は、表示している全アラームの
  回数と時間の合計です。**いま発生中のアラームには印（⚠）が付き**、その時間は今も増えていきます。
- 重要度は左の色の帯で、発生中かどうかは印で示します（色だけには頼りません）。
- 読むだけの部品です。アラームの記録は変えません。数えるのは別スレッドなので、ログが大きくても画面は止まりません
  （10 万件の記録で約 10 ms。PC での計測）。
- **時間の数え方**: 「発生」から次の「復帰」までのうち、期間に入っている部分を足します。
  - 期間の前から続いているアラームは、時間には入り、回数には入りません。
  - 「復帰」の記録がないまま次の「発生」がある場合（電源断、ログの切り詰め）、前の発生は「そのログに最後に何かが書かれた時刻」で
    終わったものとします。それより長くは数えません。
  - 時計を戻したために「復帰」が「発生」より前になった区間は 0 とします。時間が負になることはありません。
  - **アラームが発生したまま装置の電源を切っていた時間は、発生していた時間に入ります**（次に起動して条件が解けていれば、その時刻に
    復帰が記録されるため）。夜間に電源を切る装置では、この分だけ長く出ます。
- CSV への書き出し: `{ "action": "call", "fn": "alarm.export_summary", "arg": "7" }`（引数は日数。空か `0` ですべて）。アラームの
  データベースと同じフォルダーに `alarm-summary-<日付-時刻>.csv` を書きます（列: `name,message,severity,count,active_s,longest_s,active_now`）。
  `=` `+` `-` `@` で始まる文字には先頭に `'` を付けるので、表計算ソフトで開いても式として実行されません。

#### 画面に出す: `alarm_list` と `alarm_banner`

```json
{ "type": "alarm_banner", "w": "100%", "h": 36 },
{ "type": "alarm_list", "w": "100%", "h": 200, "columns": ["time", "severity", "message", "state"] },
{ "type": "alarm_list", "w": "100%", "h": 200, "mode": "history", "rows": 10 }
```

| キー           | 内容                                                                                                   |
| -------------- | ------------------------------------------------------------------------------------------------------ |
| `mode`         | `current`（既定: 発生中か未確認のアラーム、新しい順）/ `history`（記録、新しい順。ページ送りと重要度の絞り込み付き） |
| `rows`         | `current`: 表示する最大行数（既定 50、超えた分は「+N more」）。`history`: 1 ページの行数（既定 20）     |
| `order`        | `current`: `newest`（既定: 新しい順）/ `severity`（重大な順、同じ重要度では新しい順。後から軽い警報が来ても、重大な警報が一番上に残る） |
| `row_height`   | 行の高さ（既定 40 px。指で押しやすい高さ）                                                             |
| `on_click`     | 一覧かその行をタップすると動く（アラーム画面への `goto` など）。確認や、一時停止の時間の選択になるタップでは動かない。移動だけに使う一覧には `"ack_on_tap": false` を書く |
| `columns`      | `time` / `severity` / `equipment` / `message` / `state` から選んで並べる（既定 `time, message, state`）。列はそろう: 各列はいちばん長い中身の幅になる |
| `ack_on_tap`   | `current`: 行をタップするとそのアラームを確認する（既定 `true`）。バナーでは既定 `false`               |
| `severity`     | その重要度だけ表示する                                                                                 |
| `days`         | `history`: 直近 N 日だけ（既定 0 = すべて）                                                            |
| `blink`        | バナー: 未確認の間点滅する（既定 `true`）                                                              |
| `labels`       | 表示文字の置き換え（書かなければシステム画面の言語 `system_language` で出る）: `unacked` `active` `cleared` `empty` `idle` `all` `more`（`%d` が件数。バナーでは書いたときだけ。書かなければ `(+2)`）`raised` `cleared_event` `acked_event`、列と絞り込みに出る重要度の語: `severity.critical`、`severity.warning` … |
| `colors`       | 色をプロジェクトの色の決まりに合わせる: `{ "critical": "#c62828", "warning": "#ef6c00", "info": …, "text": 色付きの行の文字, "cleared": 解除済みの行, "history": 履歴の行, "history_text": それらの文字 }`（バナーも重要度と `text` を使う） |

- 色は重要度（`critical` 赤 / `warning` 琥珀 / `info` 青、または `colors`）、状態は塗り方（未確認 = 塗りつぶし、確認済み = 薄く、
  復帰して未確認 = 灰色に色の帯）に加えて、文字とアイコンでも示します（色だけに頼らない）。
- バナーは、いちばん重大なアラーム（その中では未確認のもの、その中ではいちばん新しいもの）と、ほかの件数を出します。`on_click` に
  アラーム画面への `goto` などを書けます。
- 一覧は表示中の画面にあるときだけ描き直します（250 ms ごとに変化を確認）。
- 表示文字のフォントは Montserrat なので、`labels` で日本語を使う場合は日本語の字形を含むフォントが必要です
  （多言語対応 #22 で扱います）。

```
hml_runtime --export-alarm-log alarms.csv projects/demo/project.json
```

画面からは `{ "action": "call", "fn": "alarm_log.export" }`（`arg` で出力先を指定可）。

### レシピ (`recipes`)

品種ごとの設定値など、タグの値の組に名前を付けておき、まとめて書き込みます（ドライバーを通して PLC へ）。

```json
"recipes": {
  "level": 2,
  "verify_ms": 2000,
  "books": [
    { "name": "process", "items": ["speed_sp", "setpoint", "temp_lo", "temp_hi"],
      "recipes": [ { "name": "Standard", "values": { "speed_sp": 60, "setpoint": 50, "temp_lo": 20, "temp_hi": 30 } },
                   { "name": "Gentle",   "values": { "speed_sp": 35, "setpoint": 40, "temp_lo": 22, "temp_hi": 28 } } ] }
  ]
}
```

| キー         | 内容                                                                                                   |
| ------------ | ------------------------------------------------------------------------------------------------------ |
| `level`      | 装置でレシピの書き込み、保存、削除に必要なユーザーレベル（既定 0 = 誰でも。選ぶだけなら不要） |
| `verify_ms`  | 書き込んでからこの時間（ms）後に、書いたあとにドライバーが PLC から読んだ値と、書いた値を比べる（既定 2000、0 = 比べない） |
| `messages`   | `sys.recipe.status` の文言。プロジェクトの言語で書くか、`texts` の `"@ID"` で: `written` `written_checking` `checked` `differs` `not_checked` `saved` `deleted` `not_written` `not_saved` `not_deleted` `no_recipe` `unknown_book` `bad_name` `too_many`（`{name}` `{book}` `{error}` `{values}` `{count}` が埋まる）。書かなかったものは英語のまま |
| `books`      | レシピブック: `name`（1〜32 文字、`/ \ : * ? " < > | .` は不可）、`items`（タグ。`{ "tag": "temp_sp", "label": "温度", "unit": "°C" }` と書くと、レシピ表に「温度 (°C)」と出ます。`label` は `@ID` も可）、`recipes`（初期のレシピ） |

- **書き込み**: 先にすべての値を、型とタグの `min` / `max` で確かめます。1 つでも外れていれば何も書きません。今は書かれない項目が 1 つでもあるときも、何も書きません - ランタイムが知らせるタグ、その PLC の行が書かない（`"access": "ro"`、`write_ranges` の外）、そのアドレスに値が収まらない、その PLC がつながっていない、つないでからまだ読んでいない: `sys.recipe.status` に項目と理由が出ます（`recipe 'A' not written: 'temp_sp': 'plc' does not write it (not in write_ranges)`）。
  書いたあと `verify_ms` 経ったら値を比べ、PLC が受け付けなかった値があれば `sys.recipe.status` に出します。比べるのは、書いたあとに PLC から読んだ値だけです（全体を 2 回読むまで。最大であと 10 秒待ちます）。その間に通信が切れたときは「NOT checked: connection lost」と、確認できていない項目を出します（「written and checked」にはなりません）。PLC が戻ったら改めて比べ、届かなかった値を出します。項目は 1 つずつ書くので、PLC がその 1 つを断ると、PLC には前のレシピと新しいレシピの値が混ざって残ります。書き戻しはせず、知らせるだけです。比べた結果（一致した、違う値、確認できない）は、操作ログ（`kind` が `recipe`）にも残ります。画面の表示が次の操作で消えても、後から追えます。
- **装置での保存**: 装置で保存、変更、削除したレシピは、project.json の隣の `recipes/<ブック名>.json` に保存します
  （一時ファイルに書いてから置き換えるので、保存中に電源が切れても壊れません。形式は `{ "version": 1, "recipes": [...] }`）。
  このファイルができてからは、プロジェクトのレシピではなくこちらを使います。デプロイでは上書きされません（`logs/` と同じ）。
- **CSV**: 1 行に 1 レシピ（`name,<タグ>,<タグ>...`、UTF-8 BOM 付き）。表計算ソフトが数式と読むセル（`=` `+` `-` `@`
  で始まる文字）は先頭に `'` を付けて書き出します（CSV インジェクション対策）。取り込みは、列がブックの項目か、
  名前と値が正しいか、大きさ（4 MB まで）を確かめ、1 つでも問題があれば何も変えません。
- 書き込み、保存、削除、取り込み、書き出しは操作ログに記録します（種別 `recipe`）。
- タグ: `sys.recipe.status`（最後の操作の結果）、`sys.recipe.<ブック名>.selected`（一覧で選んでいるレシピ）、
  `sys.recipe.<ブック名>.written`（最後に書き込んだ、今使っているレシピ。書き込むまでは空。PLC のタグがあり `verify_ms` があるときは、確認が済んだときに入り、確認中と失敗したときは空）。
- 動作（`call`）: `recipe.select`（`"ブック,名前"`）、`recipe.write`（`"ブック[,名前]"`、省略時は選んでいるもの）、
  `recipe.save`（`"ブック,名前"`: 今のタグの値で保存）、`recipe.delete`、`recipe.export`（`"ブック[,ファイル]"`）、`recipe.import`（`"ブック,ファイル"`）。

#### 画面に出す: `recipe_table`

```json
{ "type": "recipe_table", "book": "process", "w": "100%", "h": 400 }
```

左にレシピの一覧、右に「項目、レシピの値、現在値」の表と、書き込み、現在値の読み込み、名前を付けて保存、削除の
ボタンが出ます。レシピの値と現在値が違うところは色と `*` で示します（書き込むと変わる値）。値をタップすると
その値を変えられます。書き込み、読み込み、削除は確認してから行い、`level` が足りなければログイン画面が出ます。
`labels` で表示文字を置き換えられます（`write` `read` `save_as` `delete` `item` `recipe` `current` `ok` `cancel` `name`
`confirm_write` `confirm_read` `confirm_delete`。`%s` はレシピ名。書き込みの前の確認は「Write '%s'?」）。

デザイナーでは「レシピ」タブ（Ctrl+7）でブックとレシピを表の形で編集でき、表計算ソフトとの取り込み / 書き出しもできます。
範囲外の値や存在しないブックは問題一覧に出ます。

### 操作ログ (`operation_log`)

オペレーターが画面で行った操作を記録します。

```json
"operation_log": { "user_tag": "operator" }
```

| 記録される操作（`kind`）        | 内容                                                                                          |
| ------------------------------- | --------------------------------------------------------------------------------------------- |
| `write`                         | スイッチ、スライダー、入力欄などからのタグ書き込みと、`set` / `toggle` / `inc` / `dec` アクション、ふつうの起動の `--set`。変更前と変更後の値 |
| `screen`                        | `goto` / `back` アクションによる画面切り替え                                                  |
| `script` / `call` / `system`    | イベントから実行したスクリプト、`call` アクション、`reload` / `exit` / `restart`              |

- ユーザー管理（`users`）を使っているときは、ログイン中のユーザー名が各行に入り、ログイン、ログアウト、
  ログイン失敗、ロックも `kind` = `user` の行として記録されます（`user_tag` は使われません）。
- `user_tag` に文字列タグ（ログイン中のオペレーター名など）を指定すると、その値が各行に記録されます。
  各行には、操作した画面の名前も入ります。
- 同じタグへの書き込みが 1 秒以内に続いたとき（スライダーのドラッグ、+ ボタンの連打）は 1 行にまとめ、
  最初の変更前の値と最後の変更後の値を記録します。
  書き込まれなかった書き込み（`(not written: ...)`）は同じ理由のものとだけまとめ、送った書き込みとはまとめません
  （PLC に届いた値と、拒否された書き込みは、それぞれ別の行になります）。
- パスワード入力欄に入力した内容は記録しません（`***` になります）。
- 値が変わらなかった書き込み、スクリプトの中でのタグ書き込み、ドライバー（PLC）からの変化、ネットワークからの書き込み（MQTT の指令、OPC UA クライアント）は記録しません。

```
hml_runtime --export-operation-log operations.csv projects/demo/project.json
```

画面からは `{ "action": "call", "fn": "operation_log.export" }`（`arg` で出力先を指定可）。

## XY グラフ: `xy_chart`

横軸と縦軸にそれぞれタグを取るグラフです（プレスの位置と荷重、バルブの開度と流量など）。一定の間隔か、値が変わった
ときに点を足し、古い点から捨てます。時間を横軸にするグラフは `chart` / `trend` を使います。

```json
{ "type": "xy_chart", "w": 300, "h": 240,
  "x_tag": "position", "x_min": 0, "x_max": 100,
  "y_tag": "force",    "y_min": 0, "y_max": 50,
  "points": 200, "sample_ms": 100, "clear_tag": "cycle_start" }
```

| キー                              | 内容                                                                                       |
| --------------------------------- | ------------------------------------------------------------------------------------------ |
| `x_tag` / `y_tag`                 | 横軸と縦軸のタグ（`x` `y` は部品の位置なので、軸のキーは `x_tag` `x_min` … と書く）        |
| `x_min` `x_max` `y_min` `y_max`   | 軸の範囲（既定 0 〜 100）。軸の両端に数字が出る                                            |
| `points`                          | 残す点の数（2 〜 2000、既定 200）                                                          |
| `sample_ms`                       | 点を取る間隔（20 以上、既定 100）。`0` は「x か y が変わったとき」                         |
| `refresh_ms`                      | グラフを描き直す間隔の下限（50 以上、既定 250）                                            |
| `mode`                            | `line`（来た順に線でつなぐ。既定）/ `dots`（点だけ）                                       |
| `color`、`hdiv` / `vdiv`、`decimals` | 線の色、格子の線の数、軸の数字の小数の桁                                                |
| `clear_tag`                       | このタグが真（0 以外）になった瞬間に、曲線を消して描き直す（1 サイクルごとの波形に使う）   |
| `series`                          | 2 本目以降の曲線: `[ { "x_tag", "y_tag", "color" } ]`（全部で 4 本まで。軸は共通）         |

- デザイナーでは、2 本目以降の曲線（`series`）を部品の設定の一覧で足し引きできます（横軸のタグ、縦軸のタグ、色）。
- 数値でない値（通信前の NaN など）は点になりません。範囲の外の点は、グラフの端に描かれます（値そのものは保持します）。
- 点は、別の画面を表示している間も取り続けます（戻ったときに曲線が出ています）。描画は画面を表示している間だけです。
- **負荷に注意してください。** このグラフは、点が増えるたびに全部の線を描き直します。Raspberry Pi 4（480x320、グラフ 300x264、
  曲線 2 本、1 秒に 20 点）での計測:

  | 点の数（1 本あたり） | ランタイムの CPU 使用率 |
  | -------------------- | ----------------------- |
  | 300                  | 5 〜 8 %                |
  | 2000                 | 25 〜 32 %              |

  描き直しを 1 秒に 4 回（`refresh_ms` 250）にまとめた結果です（点ごとに描き直していた最初の実装では、300 点で約 30 %、
  5000 点でほぼ 100 % でした）。小さな装置では `points` を数百にするか、`refresh_ms` を大きくしてください。

## 表: `table`

文字とタグの値を、行と列に並べて見せる部品です。タグを指定したセルは、そのタグに追従します。表示だけです。

```json
{ "type": "table", "w": "100%", "h": 200,
  "columns": [ "機械", { "title": "生産数", "width": 90, "align": "right" }, { "title": "状態", "align": "center" } ],
  "rows": [ [ "投入", { "tag": "m1_count" }, { "tag": "m1_state", "map": { "0": "停止", "1": "運転", "default": "?" } } ],
            [ "加工", { "tag": "m2_count", "format": "%d 個" }, { "tag": "m2_state", "map": { "0": "停止", "1": "運転" } } ] ] }
```

| キー      | 内容                                                                                                                  |
| --------- | --------------------------------------------------------------------------------------------------------------------- |
| `columns` | 列の配列。見出しの文字か、`{ "title", "width"（px。書かない列は残りを分け合う）, "align"（`left` / `center` / `right`）}` |
| `rows`    | 行の配列。1 行はセルの配列。セルは文字か数値か、`{ "tag", "format", "map" }`                                          |
| `header`  | 見出しの行を出す（既定 `true`）                                                                                       |

- セルの `format` は、ほかの部品の `format` と同じ printf 形式（`"%.1f °C"`）。`map` は値ごとの文字で、キーは数値として
  比べ（`"1"` は 1 にも `true` にも合う）、数値でなければ値の文字と比べます。どれにも合わなければ `default`、
  `default` もなければ値そのものを出します。
- 文字には `@ID`（多言語テキスト）が使えます。見出し、固定のセル、`map` の文字のどれでも使えます。
- 行が多いと表の中でスクロールします。上限は 2000 行、32 列です（超えた分は出さず、システムログに警告を残します）。 250 ms ごとに更新するのは見えている行だけです。スクロールで見えた行は、その時点でタグの値を表示します。`--check` とデザイナーは、画面を開く時間にセルの数も数えます。
- タグのセルは、画面が表示されている間、1 秒に 4 回見直し、文字が変わったセルだけを描き直します
  （1000 行と 2000 セルで、変化なしの見直し 1 ms、全セル変化 4 ms。PC での計測）。
- タグの文字列に含まれる改行、制御文字、壊れた UTF-8 は置き換えて 1 行で出し、200 文字で切ります。
- セルを画面から書き換えることはできません（入力は `numeric_display` / `text_display` を使います）。
- **デザイナーでの編集**: 列は部品の設定の「表示する列」で、見出し、幅、配置を 1 行ずつ編集します。セルは「セルを編集…」で開く表に
  1 セル 1 行の文字で書きます: 文字はそのまま、タグは `{count}`、書式つきは `{temp|%.1f C}`、値ごとの文字は
  `{state|0=停止,1=運転,*=?}`（`*` は `default`）。この書き方で表せないセル（`map` の文字に `,` や `|` を含むなど）は、
  そのまま残して表では編集できない状態で出します。

## 日付と時刻の入力: `datetime_input`

年、月、日、時、分（と秒）のローラーを並べた入力部品です。キーボードは要りません。存在する日付しか選べません
（日のローラーは、月と年に合わせて 28 / 29 / 30 / 31 日になります）。

```json
{ "type": "datetime_input", "bind": "start_at" },
{ "type": "datetime_input", "bind": "work_day", "mode": "date" },
{ "type": "datetime_input", "bind": "alarm_time", "mode": "time", "seconds": true }
```

| キー                    | 内容                                                                              |
| ----------------------- | --------------------------------------------------------------------------------- |
| `bind`                  | 値のタグ（文字列か数値）                                                          |
| `mode`                  | `datetime`（既定）/ `date` / `time`                                               |
| `seconds`               | 秒のローラーも出す（既定 `false`）                                                |
| `year_min` / `year_max` | 年のローラーの範囲（既定 2020 〜 2040）。タグの値が範囲の外なら、その年まで広がる |

タグに入る値:

| タグの型      | `datetime`                              | `date`                     | `time`                  |
| ------------- | --------------------------------------- | -------------------------- | ----------------------- |
| 文字列        | `2026-11-21 13:05`（秒ありは `:09` まで） | `2026-11-21`               | `13:05`（`13:05:09`）   |
| 整数 / 実数   | Unix 時刻（秒）。装置の現地時刻で解釈   | その日の 0 時の Unix 時刻  | 0 時からの秒数          |

- 書き込むのは回した部分だけです: ローラーのない部分はタグの値のままです（`seconds` なしのときの秒、`"mode": "date"` で表示しているタグの時刻。日付だけのタグ、まだ値を入れていないタグは 0 時のままです。文字列には、もとにあったときだけ秒や時刻を付けます）。ローラーに触れただけで回さなければ、何も書き込みません。 数値タグが 0 のときは（`datetime` と `date` モード）、まだ設定されていないものとして扱います。ローラーはどのタイムゾーンでも今の日時を表示し、最初にローラーを回したとき、表示中の日時を書き込みます（日付は 0:00）。
- ローラーが止まった時点でタグに書き込みます。書き込みは、ほかの部品と同じくドライバーと操作ログを通り、タグのドライバーの通信が切れている間は断ります（ローラーはタグの値に戻り、印に「書き込めませんでした」と出ます）。数値のタグの `min` / `max` の外になる日時は書き込みません。ローラーはタグの値に戻り、赤い注記で範囲を示します（「書きませんでした: 範囲の外です」）。
- **`level` を付けると、レベルの足りないユーザーは回しても元に戻り、何も書き込まれません**（部品を入れたパネルに付けても同じ）。
- タグが別の所（スクリプト、PLC、別の画面）で変わると、ローラーも追従します。同じタグに複数の入力部品をつないでも、
  操作したローラーの分だけが反映され、ほかの部分は最新の値のままです。
- タグの値が日付として読めないとき（空、別の書式）は、ローラーは今の時刻を示し、操作するまで何も書き込みません。
- 大きさ: 日付 + 時刻で幅約 350 px、秒つきで約 420 px、高さ約 110 px。480 px の画面に収まります。
- 夏時間のある地域では、数値タグ（Unix 時刻）への変換は OS のタイムゾーン設定に従います。日本（夏時間なし）以外の
  切り替わりの時刻は確認していません。

## メーター: `meter`

丸い目盛りと針で値を見せる部品です。目盛りの数字、色を付けた区間、針、値の数字を持ちます。表示だけで、触っても値は変わりません。

```json
{ "type": "meter", "w": 200, "h": 200, "bind": "temp", "min": 0, "max": 100, "decimals": 1, "unit": "°C",
  "zones": [ { "from": 60, "to": 80, "color": "#ffb300" }, { "from": 80, "to": 100, "color": "#e53935" } ] }
```

| キー           | 内容                                                                                         |
| -------------- | -------------------------------------------------------------------------------------------- |
| `bind`         | 値のタグ（`"bind": "temp"`。`{ "value": { "tag": "rpm", "scale": 0.001 } }` の形も使える）     |
| `min` / `max`  | 目盛りの範囲（既定 0 〜 100）。小数の範囲（0 〜 1.5 など）や負の範囲も使える                  |
| `angle`        | 目盛りが回る角度（90 〜 360、既定 270）。開いた側が下になる                                   |
| `ticks`        | 目盛りの線の数（2 〜 101、既定 21）                                                           |
| `major_every`  | 何本ごとに長い線と数字を付けるか（既定 5）                                                    |
| `decimals`     | 目盛りの数字と値の小数の桁（0 〜 3）                                                          |
| `unit`         | 値の後ろに付ける単位                                                                          |
| `show_value`   | 値を数字でも出す（既定 `true`）                                                               |
| `needle_color` | 針の色                                                                                        |
| `zones`        | 色を付ける区間の配列: `{ "from", "to", "color" }`（8 つまで）                                 |

- **針は目盛りの端で止まり、数字は実際の値を出します。** 範囲の外の値（100 までの目盛りで 150）も、数字で正しく読めます。
  数値でない値（通信前など）は、針が始点、数字が `---` になります。
- 区間の色の意味は、目盛りの上の位置（どこからどこまで）と値の数字でも分かります。色だけには頼りません。
- 部品の中で、目盛りは幅と高さの短いほうに合わせた正方形になります。**一辺が 140 px より小さいと、目盛りの数字は出ません**
  （線と値の数字は出ます）。数字を読ませたいメーターは 160 px 以上にしてください。
- 文字の大きさと色は、ほかの部品と同じく `style`（`font`、`text_color`）で決めます。
- デザイナーでは、色を付ける区間（`zones`）を部品の設定の一覧で足し引きできます（開始、終了、色）。
- 負荷の目安: メーター 12 個が毎フレーム変わる画面で、1 フレーム約 1 ms（PC、320x240、ソフトウェア描画）。

## ログを画面に出す: `log_view`

システムログ、操作ログ、変数ロギング（データログ）のグループを、装置の画面で表として見る部品です。新しい行が上で、
ページを送って古い行を見ます。CSV に書き出して PC で見なくても、その場で確かめられます。

```json
{ "type": "log_view", "w": "100%", "h": 300, "source": "system" },
{ "type": "log_view", "w": "100%", "h": 300, "source": "operation", "columns": ["time", "user", "target", "old", "new"], "days": 7 },
{ "type": "log_view", "w": "100%", "h": 300, "source": "data", "group": "process", "rows": 8 }
```

| キー         | 内容                                                                                                   |
| ------------ | ------------------------------------------------------------------------------------------------------ |
| `source`     | `system`（既定）/ `operation` / `data`                                                                  |
| `group`      | `data` のとき: 変数ロギングのグループ名                                                                 |
| `columns`    | 出す列と順番。`system`: `time` `level` `source` `message` `count`、`operation`: `time` `user` `screen` `kind` `target` `old` `new`、`data`: `time` とグループのタグ名。省くと、よく使う列 |
| `rows`       | 1 ページの行数（既定 10）                                                                               |
| `days`       | 直近 N 日だけ（既定 0 = すべて）                                                                        |
| `min_level`  | `system` のとき: `info`（既定）/ `warn` / `error`。部品の上のドロップダウンでも選べる（`"filter": false` で消す） |
| `filter_tag` | 文字列タグの名前。その文字を含む行だけを出す（`system` はメッセージ、`operation` はどの列でも）。画面に `text_display`（`"input": true`）を置いて、そのタグに結び付ける |
| `refresh_ms` | 先頭のページを読み直す間隔（既定 2000、0 = 画面を出したときだけ）                                       |
| `widths`     | 列の幅（px）。`{ "time": 150 }`。書かない列は残りを分け合う                                             |
| `labels`     | `empty`（行がないときの文字）と、列の見出し（`"message": "内容"` など）                                 |

- **読むだけの部品です。** 画面からログを消したり書き換えたりはできません。
- デザイナーでは、列ごとの見出し（`labels`）と幅（`widths`）を、いま出している列の一覧に 1 つずつ入力できます。
- **誰が見られるか**は、ほかの部品と同じく `level`（部品または画面）で決めます。操作ログのように見せる相手を限りたい
  ログは、`"level": 2` を付けた画面に置いてください。
- ログは別スレッドで読みます。10 万行のログでも、画面の動きは止まりません（10 万行の操作ログで、PC: 1 ページ 4 ms、後ろのページ 7 ms、
  文字での絞り込み 17 ms。Raspberry Pi 4 の SD カード: 34 ms、56 ms、373 ms）。表示中でない画面の部品は何も読みません。
- 幅が狭いとき（480 px の画面など）は、列を減らして横に収めます: `system` は `time` `level` `message`、`operation` は `time` `user` `target` `new`
  （`columns` を書けばそのとおりに出し、収まらない分は表の中で横にスクロールします）。
- `operation` で `kind` の列がないときは、行は何をしたかをシステム画面の言語で表します: `画面: alarms`、`アラーム: すべてのアラーム` / `確認済み`、`ユーザー: maint` / `自動ログアウト`。書き込みの行はタグと値のままで、値は訳しません。1 件は 1 行で、列に入らない文字は `…` で切ります（全文は CSV の書き出しにあります）。ログそのものは元の言葉（`screen`、`(all)`、`acked`）のままです。
- 警告とエラーは、`level` の列の文字（`WARN` / `ERROR`）と行の色の両方で区別できます。
- ログの文字列に含まれる改行、制御文字、壊れた UTF-8 は、空白や `?` に置き換えて 1 行で出します（長い文字列は 200 文字で切ります）。
- 絞り込みの文字は、そのまま「含むかどうか」で比べます（`%` や `'` も普通の文字です。SQL として解釈されません）。
- そのログを記録していないプロジェクト（`system_log` / `operation_log` / `data_log` がない）では、部品に理由が出ます。
  `--check` とデザイナーの問題一覧でも指摘します。
- アラームの履歴は `alarm_list`（`"mode": "history"`）、値の変化を線で見るなら `trend` を使います。

## システムログ

スクリプトのエラー、ドライバーの接続と切断、プロジェクトの読み込み結果など、ランタイムがコンソールに出す
メッセージ（`[hml INFO ]` / `[hml WARN ]` / `[hml ERROR]`）を SQLite データベースに記録し、あとから CSV で
取り出せます。project.json に `system_log` を書くと有効になります（書かなければ記録しません）。

```json
"system_log": { "path": "logs/system.db", "level": "info", "retention_days": 30, "max_rows": 100000 }
```

| キー             | 既定値        | 内容                                                                      |
| ---------------- | ------------- | ------------------------------------------------------------------------- |
| `enabled`        | `true`        | `false` で設定を残したまま記録を止める                                    |
| `path`           | `logs/system.db` | データベースファイル（project.json からの相対パス。フォルダは自動で作成） |
| `level`          | `info`        | 記録する最低レベル: `info` / `warn` / `error`                             |
| `retention_days` | `30`          | これより古い行を削除（`0` = 無期限）                                      |
| `max_rows`       | `100000`      | これを超えたら古い行から削除（`0` = 無制限。1000 以上）                   |

記録される列は、時刻、レベル、種別（`source`: `script` / `driver` / `system`）、メッセージ、回数です。

- 同じメッセージが連続したとき（周期スクリプトが毎回同じエラーになる、など）は 1 行にまとめ、回数と最後の時刻を
  更新します。
- 書き込みは約 1 秒ごとにバックグラウンドでまとめて行います（画面の動作を止めず、SD カードへの書き込みを
  抑えます）。電源断でファイルが壊れることはありませんが、まだ書いていない分（最大約 1 秒）は失われることがあります。
  （ほかのログの `commit_s` は、システムログには効きません。）
- Lua の `log(...)` / `warn(...)` と、スクリプトのエラーも記録されます。
- 設定の変更はランタイムの再起動で反映されます（ホットリロードでは反映されません）。
- OPC UA ライブラリ（open62541）が直接コンソールに出すメッセージは記録されません。

### CSV に取り出す

```
hml_runtime --export-system-log out.csv projects/demo/project.json
hml_runtime --export-system-log errors.csv projects/demo/project.json --log-level warn
```

HMI の実行中でも別プロセスとして実行できます。HMI の画面から取り出すには `call` アクションの `system_log.export` を
使います（`arg` が出力先: プロジェクトのフォルダーの中か USB メモリーの中の `.csv`。省略するとデータベースと同じフォルダに `system-log-日付-時刻.csv`）。

```json
"on_click": { "action": "call", "fn": "system_log.export", "arg": "/media/usb/system-log.csv" }
```

Lua からは `call("system_log.export", "/media/usb/system-log.csv")` です。CSV は UTF-8（BOM 付き）で、Excel でそのまま
開けます。列は `time,level,source,message,count,last_time,utc_offset` です。データベースは SQLite なので、`sqlite3` コマンドや
DB Browser for SQLite でも直接見られます（テーブル `log`）。

## ソース構成

| ファイル                       | 役割                                                                                                |
| ------------------------------ | --------------------------------------------------------------------------------------------------- |
| `src/main.cpp`                 | 起動、コマンドライン、メインループ、テスト自動化（`--click` など）                                  |
| `src/platform.hpp`             | 表示 / 入力バックエンドの共通インターフェース（`hml::platform`）                                    |
| `src/platform_sdl.cpp`         | SDL2 バックエンド（Windows / デスクトップ）: ウィンドウ、F5 / Esc、スクリーンショット               |
| `src/platform_linux.cpp`       | Linux fbdev / DRM + evdev バックエンド（Raspberry Pi）: シグナル制御、スナップショット              |
| `src/tag.[ch]pp`               | `hml::Tag` / `hml::TagStore`: タグストア（スレッドセーフ、変更通知、書き込み元の追跡）              |
| `src/ui.[ch]pp`                | `hml::Ui`: JSON → LVGL ウィジェット、バインディング、アクション、画面遷移                           |
| `src/system_log.[ch]pp`        | `hml::SystemLog`: システムログ（SQLite への記録、検索、CSV エクスポート）                            |
| `src/key_service.[ch]pp`       | `hml::KeyService`: SSH の鍵の管理（authorized_keys の一覧と追加と削除、鍵管理モードでの受付）        |
| `src/users.[ch]pp`             | `hml::Users`: ユーザー管理（ユーザーとレベル、PIN ログイン、ロック、自動ログアウト）                 |
| `src/system_users.cpp`         | ログイン画面（`__login`）と、システム設定の Users ページ                                             |
| `src/system_keys.cpp`          | システム設定の Keys ページ（`KeyService` の画面）                                                    |
| `src/logdb.[ch]pp`             | `hml::LogDb`: ロギング共通の SQLite 記録（バックグラウンド書き込み、保持日数と件数、CSV 出力）      |
| `src/data_log.[ch]pp`          | `hml::DataLog`: 変数ロギング（グループ、周期 / 変化 / タグ / 手動トリガー）                         |
| `src/alarm.[ch]pp`             | `hml::Alarms`: アラームの判定と発生と復帰の記録                                                     |
| `src/operation_log.[ch]pp`     | `hml::OperationLog`: 操作ログ（ウィジェットからの書き込み、イベントのアクション）                   |
| `src/script.[ch]pp`            | `hml::ScriptEngine`: Lua スクリプト（トリガー、タグ / 画面 API、サンドボックス、タイムアウト）      |
| `src/project.[ch]pp`           | `hml::Project`: project.json の読み込み、画面構築とホットリロード                                   |
| `src/driver.[ch]pp`            | `hml::Driver` 基底クラスと `hml::DriverRegistry`（登録 / 起動 / 停止）                              |
| `src/driver_sim.cpp`           | シミュレーションドライバー                                                                            |
| `src/driver_modbus.cpp`        | Modbus TCP クライアント（std::thread で別スレッド）                                                 |
| `src/modbus_link.[ch]pp`       | Modbus の通信路（TCP / シリアルポート）とフレーム（MBAP / RTU の CRC-16 / ASCII の LRC）          |
| `src/serial_ports.[ch]pp`      | その機械のシリアルポートの一覧（Linux: sysfs と by-id、Windows: SetupAPI）                         |
| `src/project_archive.[ch]pp`   | プロジェクトファイル（`.hmlproj`）の作成と展開、プロジェクトを構成するファイルの一覧（デザイナーと共用） |
| `src/driver_opcua.cpp`         | OPC UA サーバー（open62541、DataSource コールバックでタグを公開）                                   |
| `src/driver_opcua_client.cpp`  | OPC UA クライアント（open62541 + mbedTLS、サブスクリプションで読み、`rw` の行だけ書く）             |
| `src/mqtt.[ch]pp` / `src/driver_mqtt.cpp` | MQTT 3.1.1 のパケット（入出力なし）と接続（TCP / mbedTLS の TLS）、MQTT クライアントドライバー |
| `src/check.[ch]pp` / `src/check_*.cpp` / `src/check_schema.inc` | プロジェクトの検査（`hml_runtime --check`。分かれ方は `src/check_internal.hpp` に一覧）。知っている部品とキーの一覧は `schema.js` から生成 |
| `src/jsonutil.[ch]pp`          | nlohmann/json と、欠損キーや型違いを既定値で吸収するアクセサ（`jstr` / `jnum` / `jbool`）           |
| `src/util.[ch]pp`              | ログ（`HML_INFO` など）、`iequals`、単調時計                                                        |
| `legacy_c/`                    | 書き直し前の C 版（参照用、ビルド対象外。不要なら削除可）                                           |
| `lv_conf.h`                    | LVGL 設定（`HML_BACKEND_*` でドライバー切替、フォント、ウィジェット有効化）                           |
| `build.cmd` / `build.sh`       | Windows (MSVC) / Linux / Raspberry Pi (gcc, クロスコンパイル対応) のビルドスクリプト                 |
| `test.cmd` / `tests/`          | 単体テスト（doctest）: `test_jsonutil.cpp`, `test_tag.cpp`。`hml_tests` にビルドされ CTest にも登録 |
| `cmake/toolchain-*.cmake`      | aarch64 / armhf クロスコンパイル用ツールチェーンファイル                                            |
| `tools/modbus_server.py`       | テスト用 Modbus TCP サーバー（標準ライブラリのみ）                                                  |
| `tools/karakuri_check.py`      | PLC シミュレーター Karakuri を相手にしたドライバーの接続確認（SLMP / FINS / Modbus / OPC UA）         |
| `tools/snap7_check.py`         | Snap7 サーバー（python-snap7）を相手にした S7 ドライバーの確認                                        |
| `tools/enip_check.py`          | cpppo の Logix シミュレーターを相手にした EtherNet/IP ドライバーの確認                                  |
| `tools/opcua_client_test.py`   | OPC UA 動作確認クライアント（asyncua）                                                              |
| `tools/bmp2png.py`             | スクリーンショット BMP → PNG 変換                                                                   |
| `tools/readme_parallel.js`     | README.md（基準）と README.ja.md が行で揃っているか（N 行目どうしが同じ種類の行か）を確かめる（CI のワークフロー Docs） |
| `tools/designer/host/` | デザイナーのホスト（webview、ファイルダイアログ、ランタイム起動、デプロイ）: `main.cpp` と部分ごとのファイル（一覧は `host.hpp`） |
| `tools/designer/renderer/`     | デザイナーの画面（HTML / CSS / JS、ビルド不要）                                                     |
| `tools/rpi/`                   | Raspberry Pi の LCD 設定スクリプト、systemd ユニット、タッチ生データ確認                            |

### 組み込みターゲットへの移植

ランタイム本体（tag / ui / project / driver / script / ロギング）は LVGL、nlohmann/json、Lua、SQLite と C++17 標準ライブラリ
（`std::thread` / `std::mutex` / `std::function`）にしか依存しません。
Linux ボードは上記の `fbdev` / `drm` バックエンドでそのまま動きます。それ以外の RTOS /
ベアメタルへは、`platform.hpp` を実装するファイルを 1 つ追加して対象ボードの表示と入力
ドライバーを呼び出します（`std::thread` が無い環境では `driver_modbus.cpp` のスレッド部分も
その OS の API に置き換えます）。JSON ファイルの読み込みは `std::ifstream` なので、
ファイルシステムの無いターゲットでは `project.cpp` の `read_file()` を差し替えてください。

### 拡張のしかた

- **ウィジェットを追加**: `ui_widget.cpp` の `Ui::Impl::build_widget()` に `type` の分岐を 1 つ足します。
  バインド対象にするなら `Widget` 列挙（`ui_internal.hpp`）と `Binding::apply_value()` / `on_widget_changed()`（`ui_binding.cpp`）にも追加します。
- **ドライバーを追加**: `hml::Driver` を継承したクラスを書き、`DriverRegistry::register_builtins()`
  にファクトリを登録します（`driver_sim.cpp` が最小の例です）。
- **アクションを追加**: `ActionKind`（`ui_internal.hpp`）と `ui_action.cpp` の `parse_action()` / `run_actions()` に追加します。
- **Lua の関数を追加**: `script.cpp` の `ScriptEngine::Impl::ensure_state()` の `funcs` に登録します
  （デザイナーの Scripts タブに出るヘルプは `panels.js` の `SCRIPT_HELP`）。

### スレッドモデル

- LVGL と UI バインディング、Lua スクリプトは常にメインスレッドで動作します。
- ドライバーは任意のスレッドから `Tag::set_number()` / `set_string()` を呼べます。変更はメインループの
  `TagStore::dispatch()` で購読者（ウィジェットやドライバー）に配信されます。
- 各書き込みには「書き込み元」が付くため、スライダー自身の書き込みがスライダーに戻って
  ドラッグ中に跳ねる、Modbus ドライバーが自分で読んだ値を PLC に書き戻す、といったループは起きません。

## リリース

実行ファイルは [releases](https://github.com/bamchoh/tsukuraku/releases) から入手できます。
`windows-x64.zip`（PC 用のデザイナーとランタイム。展開して `hml_designer.exe` を起動）、
`linux-aarch64.tar.gz`（Raspberry Pi 用のランタイム。64 bit の Raspberry Pi OS 12 以降）、`linux-x64.tar.gz`（Linux の PC 用のランタイム、フレームバッファ）です。
どれにも `examples/`（`demo` と `lcd35` はプロジェクトです: `examples/demo/project.json`。`plc_check` は PLC ドライバーごとのプロジェクト 4 つのフォルダーです: `examples/plc_check/<ドライバー>/project.json`、`docs/plc-testing.md`）、ライセンス（`LICENSE`、`NOTICE`、`licenses/`）、この README が入っています。
`hml_runtime --version` でバージョンが分かり、装置では システム設定の「この装置」 に出ます。

0.1.1 以降のパッケージには**出どころの証明（attestation）**が付きます。「このファイルは、このリポジトリのリリースの CI が、タグのコミットから
作った」という署名付きの記録で、GitHub が保管します。ダウンロードしたファイルは GitHub CLI で確かめられます。

```
gh attestation verify tsukuraku-0.1.1-windows-x64.zip --repo bamchoh/tsukuraku
```

実行ファイルにコード署名の証明書はまだありません（#153）。そのため、Windows はデザイナーの初回起動で警告を出します。

どのリリースにも `tsukuraku-<版>-sbom.cdx.json` を付けます。これは **SBOM**（ソフトウェア部品表、CycloneDX 1.5 の JSON）です。ビルドが取ってきてプログラムに組み込む部品を、版、ライセンス、取得元、SHA-256 と一緒に並べています。Tsukuraku を組み込んだ装置は、これを自分の SBOM に載せられます。`node tools/sbom.js` がビルドのファイルから作り、CI は `NOTICE` が同じ部品を同じ版で書いているかを確かめます。パッケージと同じく、出所証明があり、`SHA256SUMS.txt` にも入ります。

リリースの作り方: `v1.2.3` の形のタグを push します。`.github/workflows/release.yml` が 3 つのパッケージを作り（中身をそろえるのは
`tools/package.py`）、ファイルとチェックサムを付けた**下書き**のリリースを作ります。だれかが下書きを見て公開するまで、外からは見えません。
このワークフローの「Run workflow」は、リリースを作らずに同じパッケージだけを作ります（試す用）。

## コード署名の方針（Code signing policy）

**状況: まだ始まっていません。** これまでのリリースの Windows 用の実行ファイルには、コード署名の証明書が付いていません。
できたばかりのプロジェクトなので、利用者の実績ができた段階で、SignPath Foundation がオープンソース向けに提供している無料の
コード署名に申請する予定です。この節は、そのときに守る方針です（署名が始まったら、ここにそう書きます）。それまでは、
ダウンロードしたファイルを出どころの証明（「リリース」の節）で確かめてください。

Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

- **署名するもの**: リリースの Windows 用パッケージの `hml_designer.exe` と `hml_runtime.exe` だけ。このリポジトリのリリースの CI
  （`.github/workflows/release.yml`）が、そのリリースのタグのソースからビルドしたものに限ります。開発者の PC でビルドしたものや、
  他人のバイナリには署名しません。
- **コミッターとレビュアー（Committers and reviewers）**: [bamchoh](https://github.com/bamchoh)（このリポジトリの所有者）。
  ほかの人からの変更はプルリクエストで受け取り、コミッターがレビューしてからマージします。
- **承認者（Approvers）**: [bamchoh](https://github.com/bamchoh)。リリースごとに、署名を手で承認します。
- これらの役割の人は、GitHub と SignPath の両方で多要素認証を使います。
- 各パッケージには、証明書とは別に、出どころの証明（「リリース」の節）も付きます。

**プライバシー**: このプログラムは、利用者（または導入や運用をする人）が明示的に求めたとき以外、
ほかのネットワーク上のシステムに情報を送りません。利用状況の送信、更新の確認、アカウントはありません。
送るのは、プロジェクトでそう設定したものだけです: PLC との値のやり取り（ドライバー）、メール、
サーバーへのログの送信（`uploads`）、VNC クライアントへの画面（`remote`）、デプロイを押したときのプロジェクト。
`hml_runtime <project.json> --capabilities` で、プロジェクトができることを動かす前に確かめられます。

署名されたファイルがおかしな動きをする場合は、[SECURITY.md](SECURITY.md) の方法で知らせてください。

## バージョン

Tsukuraku は **0.x です。動いていて使えますが、まだ変わります**。番号は [Semantic Versioning](https://semver.org/lang/ja/) に従います。

| バージョン | 意味 |
| --- | --- |
| `0.MINOR.PATCH`（今） | 作っている途中。`MINOR` が上がるとき（0.1 → 0.2）は、動きや書き方が変わることがあります。何が変わったかは変更履歴の「Changed」に書きます。`PATCH`（0.1.0 → 0.1.1）は直しだけです |
| `0.2.0-rc.1` | 0.2.0 の候補。リリースの前に試すためのもの |
| `1.0.0` 以降 | 約束。1.x で動くプロジェクトは、その後のどの 1.x でも動きます。壊してよいのは 2.0 だけです |

「動く」の範囲は、プロジェクトのファイル（`project.json`、画面、`.hmlproj`）、ランタイムのコマンドライン、装置が持つ設定
（`project.local.json`、鍵）、同じ `MINOR` のデザイナーと装置の間の Direct デプロイです。
1.0 までは、デザイナーと装置のランタイムを同じバージョンにそろえてください（デプロイでランタイムも一緒に送れます）。

変更の一覧は [CHANGELOG.md](CHANGELOG.md) にあります。0.x のリリースは、GitHub で「pre-release」と表示されます。

## ライセンス

Tsukuraku は [Apache License 2.0](LICENSE) です。ライセンスと表示を付けたままであれば、商用の製品でも、使うことも変えることも配ることも
できます。プログラムには、それぞれのライセンス（MIT、MPL-2.0、zlib、SIL OFL など）の第三者の部品が入っています。一覧は
[NOTICE](NOTICE) にあります。実行ファイルを配るときは、このファイルも一緒に渡してください。

Tsukuraku で作ったプロジェクト（画面、タグ、スクリプト）は、作った人のものです。

## 商標

EtherNet/IP と CIP は ODVA, Inc. の商標です。SIMATIC と S7 は Siemens AG の商標です。
OMRON と SYSMAC はオムロン株式会社の商標です。MELSEC は三菱電機株式会社の商標、SLMP と CC-Link は CC-Link 協会の商標です。
Modbus は Schneider Electric の登録商標で、Modbus Organization, Inc. に使用が許諾されています。
OPC UA は OPC Foundation の商標です。VNC と RFB は RealVNC Limited の商標です。
Raspberry Pi は Raspberry Pi Ltd の商標です。そのほかの名前は、それぞれの所有者の商標です。

Tsukuraku は、これらの団体や会社と提携しておらず、推奨や認証も受けていません。名前は、つながる機器と通信方式を示すためだけに
使っています。どのドライバーも適合試験を受けておらず、適合をうたうものではありません。各ドライバーが何に基づいているかは
[docs/driver-sources.md](docs/driver-sources.md) にあります。
