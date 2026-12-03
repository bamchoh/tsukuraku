# ツクラク（Tsukuraku）マニュアル

ツクラクは、工場の機械やラインの操作画面（HMI）を作って動かすためのソフトです。PC の **デザイナー** で画面を作り、
Raspberry Pi などの **装置** で動かします。画面は AI に作ってもらうこともできます。

このマニュアルは、読む人に合わせて 2 つに分かれています。

<div class="grid cards" markdown>

- **画面を作る人**

    デザイナーで画面を作り、PLC とつなぎ、装置へ送る人向けです。

    [デザイナーを始める](ja/designer/start.md)

- **装置の前の人**

    できあがった画面を使う作業者・保全の人向けです。ログイン、アラーム、システム設定、USB メモリーでの入れ替えなど。

    [画面とログイン](ja/device/screens.md)

</div>

!!! note "English"
    The English manual is being written. Until then, see the [README](https://github.com/bamchoh/tsukuraku#readme).

## 言葉

| 言葉 | 意味 |
| --- | --- |
| デザイナー | PC で画面を作るソフト（`hml_designer`） |
| ランタイム | 装置で画面を動かすソフト（`hml_runtime`）。PC でも動きます |
| プロジェクト | 画面・タグ・接続の設定などのまとまり。フォルダー（`project.json`）か、1 つのファイル（`.hmlproj`） |
| タグ | 画面に出す値、画面から書く値の入れ物。PLC のアドレスと結びつけます |
| ドライバー | PLC などの機器との通信の設定（Modbus、三菱 SLMP、オムロン FINS、Siemens S7 など） |

細かい設定の項目は、すべて [README](https://github.com/bamchoh/tsukuraku/blob/main/README.ja.md) にあります。
