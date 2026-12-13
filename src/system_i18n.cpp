#include "system_i18n.hpp"

#include <map>
#include <cctype>
#include <regex>
#include <vector>

// The texts of the system screens are written in English in the code. Each other language is a
// table (whole texts, system_i18n_<code>.inc) and a list of patterns (texts with values in
// them). To add a language: a table, a list, a line in language() below, and its code in
// system_languages() - tests/test_system_i18n.cpp then lists what has no entry yet.
namespace hml {
namespace {

std::string g_lang = "en";

struct Pattern { std::regex re; std::string to; };
struct Language {
    std::map<std::string, std::string> table;      // English -> the language, whole texts
    std::vector<Pattern>               patterns;   // texts with values in them
};

const Language& japanese()
{
    static const Language l = {
        {
#include "system_i18n_ja.inc"
        },
        {
        // who may operate the device after an install (access.hpp: the changes that widen access, a line each)
        { std::regex(R"(^Adds the user (.*) \(level (\d+)\)$)"), "ユーザー $1 を追加（レベル $2）" },
        { std::regex(R"(^Adds the user (.*) \(level (\d+), with a card\)$)"), "ユーザー $1 を追加（レベル $2、カード付き）" },
        { std::regex(R"(^User (.*): level (\d+) -> (\d+)$)"), "ユーザー $1: レベル $2 → $3" },
        { std::regex(R"(^User (.*): another PIN$)"), "ユーザー $1: PIN が変わります" },
        { std::regex(R"(^User (.*): a card is added$)"), "ユーザー $1: カードが追加されます" },
        { std::regex(R"(^User (.*): another card$)"), "ユーザー $1: カードが変わります" },
        { std::regex(R"(^System settings: from level (\d+) -> (\d+)$)"), "システム設定: レベル $1 以上 → $2 以上" },
        { std::regex(R"(^A card alone logs in up to level (\d+) -> (\d+)$)"), "カードだけでログインできるレベル: $1 まで → $2 まで" },
        { std::regex(R"(^Automatic logout: (\d+) s -> never$)"), "自動ログアウト: $1 秒 → なし" },
        { std::regex(R"(^Automatic logout: (\d+) s -> (\d+) s$)"), "自動ログアウト: $1 秒 → $2 秒" },
        { std::regex(R"(^Wrong PINs before a lock: (\d+) -> (\d+)$)"), "ロックまでの PIN の誤り: $1 回 → $2 回" },
        { std::regex(R"(^Lock after wrong PINs: (\d+) s -> (\d+) s$)"), "PIN を誤ったときのロック: $1 秒 → $2 秒" },
        { std::regex(R"(^Corner that opens the system settings: (.*) -> (.*)$)"), "システム設定を開く隅: $1 → $2" },
        { std::regex(R"(^\.\.\. \(\+(\d+) more\)$)"), "…（ほか $1 件）" },
        // what a project can do (capabilities.hpp): a line of brief() is "<what>: <item>[ (+N more)]"
        { std::regex(R"(^Writes to: ([\s\S]*)$)"), "書き込む先: $t1" },
        { std::regex(R"(^Sends: ([\s\S]*)$)"), "送り先: $t1" },
        { std::regex(R"(^Opens: ([\s\S]*)$)"), "開くポート: $t1" },
        { std::regex(R"(^By itself: ([\s\S]*)$)"), "ひとりでに動くもの: $t1" },
        { std::regex(R"(^([\s\S]*) \(\+(\d+) more\)$)"), "$t1（ほか $2 件）" },
        { std::regex(R"(^(.*): can write (\d+) of (\d+) value\(s\) \((.*)\)$)"), "$1: $3 個のうち $2 個の値を書き込める（$4）" },
        { std::regex(R"(^OPC UA server on port (\d+): anybody on the network can read and change the values \(no security\)$)"), "ポート $1 の OPC UA サーバー: ネットワークの誰でも値を読み書きできる（暗号なし）" },
        { std::regex(R"(^OPC UA server on port (\d+): anybody on the network can read the values \(no security; writing is refused\)$)"), "ポート $1 の OPC UA サーバー: ネットワークの誰でも値を読める（暗号なし。書き込みは断る）" },
        { std::regex(R"(^OPC UA server on port (\d+): the clients the device trusts can read and change the values$)"), "ポート $1 の OPC UA サーバー: 装置が信頼するクライアントが値を読み書きできる" },
        { std::regex(R"(^MQTT broker (.*): publishes (\d+) topic\(s\) with values of tags$)"), "MQTT ブローカー $1: $2 個のトピックにタグの値を送る" },
        { std::regex(R"(^MQTT broker (.*): takes values for tags from (\d+) topic\(s\)$)"), "MQTT ブローカー $1: $2 個のトピックからタグに値を受け取る" },
        { std::regex(R"(^mail through (.*) to (.*): alarms, with values of tags$)"), "メール（$1 経由で $2 へ）: アラームとタグの値" },
        { std::regex(R"(^mail through (.*) to (.*)$)"), "メール（$1 経由で $2 へ）" },
        { std::regex(R"(^uploads the recorded logs to (.*)$)"), "記録したログを $1 へ送る" },
        { std::regex(R"(^VNC on port (\d+) \(view only\), from other machines once a password is set on the device$)"), "ポート $1 の VNC（見るだけ）。装置でパスワードを決めるとほかの機械から" },
        { std::regex(R"(^VNC on port (\d+): the screen can be operated, from other machines once a password is set on the device$)"), "ポート $1 の VNC: 画面を操作できる。装置でパスワードを決めるとほかの機械から" },
        { std::regex(R"(^(\d+) script\(s\) run by themselves and can write any tag: (.*)$)"), "$1 本のスクリプトがひとりでに動き、どのタグにも書き込める: $t2" },
        { std::regex(R"(^(\d+) transfer\(s\) copy values from tag to tag: (.*)$)"), "$1 件の転送がタグからタグへ値をコピーする: $2" },
        { std::regex(R"(^(\d+) simulated value\(s\) change by themselves: (.*)$)"), "$1 個のシミュレーションの値がひとりでに変わる: $2" },
        { std::regex(R"(^(\d+) script\(s\) on the screens run when a button is pressed and can write any tag$)"), "画面の $1 本のスクリプトがボタンで動き、どのタグにも書き込める" },
        // the parts of "By itself" (#638): the interval of a script, the days of a schedule, what it does
        { std::regex(R"(^([^,]+?) \(every (\d+) ms\)(, [\s\S]*| \.\.\.)?$)"), "$1（$2 ms ごと）$t3" },
        { std::regex(R"(^([^,]+?) \(startup\)(, [\s\S]*| \.\.\.)?$)"), "$1（起動時）$t2" },
        { std::regex(R"(^([^,]+?) \(tag\)(, [\s\S]*| \.\.\.)?$)"), "$1（タグが変わったとき）$t2" },
        { std::regex(R"(^writes ([^,]+)(, [\s\S]*| \.\.\.)?$)"), "$1 に書き込む$t2" },
        { std::regex(R"(^calls ([^,]+)(, [\s\S]*| \.\.\.)?$)"), "$1 を呼ぶ$t2" },
        { std::regex(R"(^runs the script ([^,]+)(, [\s\S]*| \.\.\.)?$)"), "スクリプト $1 を動かす$t2" },
        { std::regex(R"(^runs a script(, [\s\S]*| \.\.\.)?$)"), "スクリプトを動かす$t1" },
        { std::regex(R"(^, ([\s\S]+)$)"), "、$t1" },
        { std::regex(R"(^ \.\.\.$)"), " …" },
        { std::regex(R"(^daily$)"), "毎日" },
        { std::regex(R"(^weekdays$)"), "平日" },
        { std::regex(R"(^weekend$)"), "土日" },
        { std::regex(R"(^ ?sun((?: (?:sun|mon|tue|wed|thu|fri|sat))*)$)"), "日$t1" },
        { std::regex(R"(^ ?mon((?: (?:sun|mon|tue|wed|thu|fri|sat))*)$)"), "月$t1" },
        { std::regex(R"(^ ?tue((?: (?:sun|mon|tue|wed|thu|fri|sat))*)$)"), "火$t1" },
        { std::regex(R"(^ ?wed((?: (?:sun|mon|tue|wed|thu|fri|sat))*)$)"), "水$t1" },
        { std::regex(R"(^ ?thu((?: (?:sun|mon|tue|wed|thu|fri|sat))*)$)"), "木$t1" },
        { std::regex(R"(^ ?fri((?: (?:sun|mon|tue|wed|thu|fri|sat))*)$)"), "金$t1" },
        { std::regex(R"(^ ?sat((?: (?:sun|mon|tue|wed|thu|fri|sat))*)$)"), "土$t1" },
        { std::regex(R"(^schedule (.*?) at (\d{4}-\d\d-\d\d \d\d:\d\d|\d\d:\d\d) \(((?:daily|weekdays|weekend|(?:sun|mon|tue|wed|thu|fri|sat)(?: (?:sun|mon|tue|wed|thu|fri|sat))*))\): ([\s\S]+)$)"), "スケジュール $1（$t3 $2）: $t4" },
        { std::regex(R"(^schedule (.*?) at (\d{4}-\d\d-\d\d \d\d:\d\d|\d\d:\d\d) \(((?:daily|weekdays|weekend|(?:sun|mon|tue|wed|thu|fri|sat)(?: (?:sun|mon|tue|wed|thu|fri|sat))*))\)$)"), "スケジュール $1（$t3 $2）" },
        { std::regex(R"(^schedule (.*?) at (\d{4}-\d\d-\d\d \d\d:\d\d|\d\d:\d\d): ([\s\S]+)$)"), "スケジュール $1（$2）: $t3" },
        { std::regex(R"(^schedule (.*?) at (\d{4}-\d\d-\d\d \d\d:\d\d|\d\d:\d\d)$)"), "スケジュール $1（$2）" },
        { std::regex(R"(^schedule (.*) at (.*)$)"), "スケジュール $1（$2）" },
        { std::regex(R"(^A runtime was received but not installed: ([\s\S]*)$)"), "ランタイムを受け取りましたが、入れ替えられませんでした: $t1" },
        { std::regex(R"(^device (.*) has no NetworkManager connection$)"), "ネットワーク機器 $1 に NetworkManager の接続がありません" },
        { std::regex(R"(^nmcli: ([\s\S]*)$)"), "ネットワークの設定を変えられませんでした（nmcli: $1）" },
        { std::regex(R"(^activation failed: ([\s\S]*)$)"), "新しい設定を有効にできませんでした: $1" },
        { std::regex(R"(^the runtime in use cannot be kept as (.*): ([\s\S]*)$)"), "使っているランタイムを $1 として残せませんでした: $2" },
        { std::regex(R"(^the runtime in use cannot be moved aside: ([\s\S]*)$)"), "使っているランタイムを退避できませんでした: $1" },
        { std::regex(R"(^the new runtime cannot be put in place: ([\s\S]*)$)"), "新しいランタイムを置けませんでした: $1" },
        { std::regex(R"(^the runtime of this device is not where it is expected \((.*)\)$)"), "この装置のランタイムが、あるはずの場所にありません（$1）" },
        { std::regex(R"(^cannot be written: (.*)$)"), "書き込めません: $1" },
        { std::regex(R"(^Press Apply again to set the clock to (.*): logs, alarms and schedules go by the new time\.$)"), "時計を $1 に合わせるには、もう一度「適用」を押してください。ログ、アラーム、スケジュールは新しい時刻で動きます。" },
        { std::regex(R"(^Press Apply again to change the address to (.*): the device is reached only there afterwards\.$)"), "アドレスを $1 に変えるには、もう一度「適用」を押してください。その後はそのアドレスでしかつながりません。" },
        { std::regex(R"(^the upload '(.*)' is switched off$)"), "ログの送信「$1」はオフになっています" },
        { std::regex(R"(^Delete the user '(.*)'\?$)"), "ユーザー「$1」を削除しますか？" },
        { std::regex(R"(^The password needs at least (\d+) characters\.$)"), "パスワードは $1 文字以上にしてください。" },
        { std::regex(R"(^Backup written to (.*)\. It holds the device's passwords and PINs: keep the USB memory safe\.$)"), "バックアップを $1 に書きました。この装置のパスワードと PIN が入っているので、USB メモリは大切に保管してください。" },
        { std::regex(R"(^Driver: (.*)$)"), "ドライバー: $1" },
        // System > Driver: an entry that is refused, with what it may be (driver_number_range)
        { std::regex(R"(^(.*): (-?[\d.]+) \.\. (-?[\d.]+) \(a whole number\)$)"), "$t1: $2 〜 $3 の整数を入れてください" },
        { std::regex(R"(^(.*): (-?[\d.]+) \.\. (-?[\d.]+)$)"), "$t1: $2 〜 $3 の数を入れてください" },
        { std::regex(R"(^(.*): a number is needed$)"), "$t1: 数を入れてください" },
        { std::regex(R"(^(.*): an address is needed$)"), "$t1: アドレスを入れてください" },
        { std::regex(R"(^The data log has no group '(.*)'\.$)"), "データログにグループ「$1」はありません。" },
        { std::regex(R"(^Receiving, (\d+) designers?$)"), "受け取り中、デザイナー $1 件" },
        { std::regex(R"(^(\d+) accepted designers?$)"), "承認済みのデザイナー: $1 件" },
        { std::regex(R"(^(\d+) keys?$)"), "鍵 $1 個" },
        { std::regex(R"(^(\d+) registered keys? in (.*)$)"), "登録済みの鍵 $1 個（$2）" },
        { std::regex(R"(^\.\.\. and (\d+) more \(not shown\)$)"), "… ほか $1 件（表示していません）" },
        { std::regex(R"(^On for (\d+):(\d+) more: deploy from the new designer now\.$)"), "あと $1:$2 の間オン: 新しいデザイナーからデプロイしてください。" },
        { std::regex(R"(^On, port (\d+) at ([^\n]*)\nThis device: (.*)$)"), "オン（ポート $1、$2）\nこの装置: $3" },
        { std::regex(R"(^(\d+) users?, edited on this device$)"), "ユーザー $1 人（この装置で編集）" },
        { std::regex(R"(^(\d+) users?, as defined in the project$)"), "ユーザー $1 人（プロジェクトの定義）" },
        { std::regex(R"(^Port (\d+): other machines can connect(.*)$)"), "ポート $1: ほかの機器からつなげます$2" },
        { std::regex(R"(^Port (\d+): this device only \(no password set\)(.*)$)"), "ポート $1: この装置からだけ（パスワード未設定）$2" },
        { std::regex(R"(^(\d+) s$)"), "$1 秒" },
        { std::regex(R"(^Next (.*)$)"), "次回 $1" },
        { std::regex(R"(^Saved: (.*)  \(off\)$)"), "保存しました: $1（オフ）" },
        { std::regex(R"(^Saved: (.*)$)"), "保存しました: $1" },
        { std::regex(R"(^(\d\d:\d\d)  weekdays$)"), "$1  平日" },
        { std::regex(R"(^(\d\d:\d\d)  daily$)"), "$1  毎日" },
        { std::regex(R"(^(\d\d:\d\d)  weekends$)"), "$1  土日" },
        { std::regex(R"(^'(.*)' changed\.$)"), "「$1」を変更しました。" },
        { std::regex(R"(^Hold the card of '(.*)' to the reader \(within 30 s\)\.\nIts level is above (\d+): the card alone will not log it in \(the PIN will\)\.$)"), "「$1」のカードを読み取り機にかざしてください（30 秒以内）。\nレベルが $2 より上なので、カードだけではログインできません（PIN が要ります）。" },
        { std::regex(R"(^Hold the card of '(.*)' to the reader \(within 30 s\)\.$)"), "「$1」のカードを読み取り機にかざしてください（30 秒以内）。" },
        { std::regex(R"(^The card is now '(.*)''s\.$)"), "このカードを「$1」のカードにしました。" },
        { std::regex(R"(^'(.*)' has no card now\.$)"), "「$1」のカードを外しました。" },
        { std::regex(R"(^the card is '(.*)''s already$)"), "このカードは、すでに「$1」のものです" },
        { std::regex(R"(^too short to be a card$)"), "カードの番号としては短すぎます" },
        { std::regex(R"(^'(.*)' added\.$)"), "「$1」を追加しました。" },
        { std::regex(R"(^'(.*)' deleted\.$)"), "「$1」を削除しました。" },
        { std::regex(R"(^'(.*)' is the last user who can open the system settings$)"), "「$1」は、システム設定を開ける最後のユーザーです" },
        { std::regex(R"(^(.*) = (.*)  \(kept inside the limits of the tag\)$)"), "$1 = $2（入れた値はタグの範囲の外でした。範囲内の値にしました）" },
        { std::regex(R"re(^"(.*)" is not a value for a tag of type (.*)\.$)re"), "「$1」は、$2 型のタグの値ではありません。" },
        // the login screen
        { std::regex(R"(^Logged in, but this needs (.*) or higher\.$)"), "ログインしましたが、$1 以上のレベルが必要です。" },
        { std::regex(R"(^(.*) or higher is needed\.$)"), "$1 以上のレベルが必要です。" },
        { std::regex(R"(^Locked\. Try again in (\d+) s\.$)"), "ロック中です。$1 秒後にもう一度試してください。" },
        { std::regex(R"(^Locked\. Try again in (\d+) min (\d+) s\.$)"), "ロック中です。$1 分 $2 秒後にもう一度試してください。" },
        { std::regex(R"(^Wrong PIN\. (\d+) more tries\.$)"), "PIN が違います（あと $1 回）。" },
        { std::regex(R"(^Change the PIN of '(.*)'\?$)"), "「$1」の PIN を変えますか？" },
        { std::regex(R"(^Add '(.*)' with this PIN\?$)"), "「$1」をこの PIN で追加しますか？" },
        { std::regex(R"(^Change '(.*)'\?$)"), "「$1」を変更しますか？" },
        { std::regex(R"(^Add '(.*)'\?$)"), "「$1」を追加しますか？" },
        { std::regex(R"(^Its level is above (\d+): the card alone will not log it in \(the PIN will\)\.$)"), "レベルが $1 より上なので、カードだけではログインできません（PIN が要ります）。" },
        // what went wrong, with the reason as it came
        { std::regex(R"(^Not installed: ([\s\S]*)$)"), "入れ替えられませんでした: $1" },
        { std::regex(R"(^Not changed: ([\s\S]*)$)"), "変更できませんでした: $1" },
        { std::regex(R"(^Not removed: ([\s\S]*)$)"), "削除できませんでした: $1" },
        { std::regex(R"(^Not written: ([\s\S]*)$)"), "書き込めませんでした: $1" },
        { std::regex(R"(^Backup failed: ([\s\S]*)$)"), "バックアップに失敗しました: $1" },
        { std::regex(R"(^Backup written to ([\s\S]*)$)"), "バックアップを書き出しました: $1" },
        { std::regex(R"(^A project was received but not installed: ([\s\S]*)$)"), "プロジェクトを受け取りましたが、入れ替えられませんでした: $t1" },
        },
    };
    return l;
}

const Language& german()
{
    static const Language l = {
        {
#include "system_i18n_de.inc"
        },
        {
        // who may operate the device after an install (access.hpp: the changes that widen access, a line each)
        { std::regex(R"(^Adds the user (.*) \(level (\d+)\)$)"), "Neuer Benutzer $1 (Stufe $2)" },
        { std::regex(R"(^Adds the user (.*) \(level (\d+), with a card\)$)"), "Neuer Benutzer $1 (Stufe $2, mit Karte)" },
        { std::regex(R"(^User (.*): level (\d+) -> (\d+)$)"), "Benutzer $1: Stufe $2 -> $3" },
        { std::regex(R"(^User (.*): another PIN$)"), "Benutzer $1: andere PIN" },
        { std::regex(R"(^User (.*): a card is added$)"), "Benutzer $1: eine Karte kommt hinzu" },
        { std::regex(R"(^User (.*): another card$)"), "Benutzer $1: andere Karte" },
        { std::regex(R"(^System settings: from level (\d+) -> (\d+)$)"), "Systemeinstellungen: ab Stufe $1 -> $2" },
        { std::regex(R"(^A card alone logs in up to level (\d+) -> (\d+)$)"), "Eine Karte allein meldet an bis Stufe $1 -> $2" },
        { std::regex(R"(^Automatic logout: (\d+) s -> never$)"), "Automatische Abmeldung: $1 s -> nie" },
        { std::regex(R"(^Automatic logout: (\d+) s -> (\d+) s$)"), "Automatische Abmeldung: $1 s -> $2 s" },
        { std::regex(R"(^Wrong PINs before a lock: (\d+) -> (\d+)$)"), "Falsche PINs bis zur Sperre: $1 -> $2" },
        { std::regex(R"(^Lock after wrong PINs: (\d+) s -> (\d+) s$)"), "Sperre nach falschen PINs: $1 s -> $2 s" },
        { std::regex(R"(^Corner that opens the system settings: (.*) -> (.*)$)"), "Ecke, die die Systemeinstellungen öffnet: $1 -> $2" },
        { std::regex(R"(^\.\.\. \(\+(\d+) more\)$)"), "... (+$1 weitere)" },
        { std::regex(R"(^A runtime was received but not installed: ([\s\S]*)$)"), "Eine Laufzeit wurde empfangen, aber nicht installiert: $t1" },
        { std::regex(R"(^device (.*) has no NetworkManager connection$)"), "Gerät $1 hat keine NetworkManager-Verbindung" },
        { std::regex(R"(^nmcli: ([\s\S]*)$)"), "Die Netzwerkeinstellung konnte nicht geändert werden (nmcli: $1)" },
        { std::regex(R"(^activation failed: ([\s\S]*)$)"), "Die neue Einstellung konnte nicht aktiviert werden: $1" },
        { std::regex(R"(^the runtime in use cannot be kept as (.*): ([\s\S]*)$)"), "Die laufende Laufzeit kann nicht als $1 behalten werden: $2" },
        { std::regex(R"(^the runtime in use cannot be moved aside: ([\s\S]*)$)"), "Die laufende Laufzeit kann nicht beiseitegelegt werden: $1" },
        { std::regex(R"(^the new runtime cannot be put in place: ([\s\S]*)$)"), "Die neue Laufzeit kann nicht eingesetzt werden: $1" },
        { std::regex(R"(^the runtime of this device is not where it is expected \((.*)\)$)"), "Die Laufzeit dieses Geräts ist nicht am erwarteten Ort ($1)" },
        { std::regex(R"(^cannot be written: (.*)$)"), "nicht schreibbar: $1" },
        { std::regex(R"(^Press Apply again to set the clock to (.*): logs, alarms and schedules go by the new time\.$)"), "Nochmals „Übernehmen“ drücken, um die Uhr auf $1 zu stellen: Protokolle, Alarme und Zeitpläne gehen nach der neuen Zeit." },
        { std::regex(R"(^Press Apply again to change the address to (.*): the device is reached only there afterwards\.$)"), "Nochmals „Übernehmen“ drücken, um die Adresse auf $1 zu ändern: danach ist das Gerät nur dort erreichbar." },
        { std::regex(R"(^the upload '(.*)' is switched off$)"), "Das Hochladen „$1“ ist ausgeschaltet" },
        { std::regex(R"(^Delete the user '(.*)'\?$)"), "Den Benutzer „$1“ löschen?" },
        { std::regex(R"(^The password needs at least (\d+) characters\.$)"), "Das Passwort braucht mindestens $1 Zeichen." },
        { std::regex(R"(^Backup written to (.*)\. It holds the device's passwords and PINs: keep the USB memory safe\.$)"), "Sicherung nach $1 geschrieben. Sie enthält die Passwörter und PINs des Geräts: den USB-Speicher sicher aufbewahren." },
        { std::regex(R"(^Driver: (.*)$)"), "Treiber: $1" },
        // System > Driver: an entry that is refused, with what it may be (driver_number_range)
        { std::regex(R"(^(.*): (-?[\d.]+) \.\. (-?[\d.]+) \(a whole number\)$)"), "$t1: eine ganze Zahl von $2 bis $3" },
        { std::regex(R"(^(.*): (-?[\d.]+) \.\. (-?[\d.]+)$)"), "$t1: eine Zahl von $2 bis $3" },
        { std::regex(R"(^(.*): a number is needed$)"), "$t1: eine Zahl wird gebraucht" },
        { std::regex(R"(^(.*): an address is needed$)"), "$t1: eine Adresse wird gebraucht" },
        { std::regex(R"(^The data log has no group '(.*)'\.$)"), "Das Datenprotokoll hat keine Gruppe „$1“." },
        { std::regex(R"(^Receiving, (\d+) designers?$)"), "Empfang ein, $1 Designer" },
        { std::regex(R"(^(\d+) accepted designers?$)"), "Angenommene Designer: $1" },
        { std::regex(R"(^(\d+) keys?$)"), "$1 Schlüssel" },
        { std::regex(R"(^(\d+) registered keys? in (.*)$)"), "$1 eingetragene Schlüssel in $2" },
        { std::regex(R"(^\.\.\. and (\d+) more \(not shown\)$)"), "... und $1 weitere (nicht angezeigt)" },
        { std::regex(R"(^On for (\d+):(\d+) more: deploy from the new designer now\.$)"), "Noch $1:$2 ein: Jetzt vom neuen Designer übertragen." },
        { std::regex(R"(^On, port (\d+) at ([^\n]*)\nThis device: (.*)$)"), "Ein, Port $1 auf $2\nDieses Gerät: $3" },
        { std::regex(R"(^(\d+) users?, edited on this device$)"), "$1 Benutzer, auf diesem Gerät bearbeitet" },
        { std::regex(R"(^(\d+) users?, as defined in the project$)"), "$1 Benutzer, wie im Projekt festgelegt" },
        { std::regex(R"(^Port (\d+): other machines can connect(.*)$)"), "Port $1: Andere Geräte können sich verbinden$2" },
        { std::regex(R"(^Port (\d+): this device only \(no password set\)(.*)$)"), "Port $1: Nur dieses Gerät (kein Passwort gesetzt)$2" },
        { std::regex(R"(^(\d+) s$)"), "$1 s" },
        { std::regex(R"(^Next (.*)$)"), "Nächster $1" },
        { std::regex(R"(^Saved: (.*)  \(off\)$)"), "Gespeichert: $1 (aus)" },
        { std::regex(R"(^Saved: (.*)$)"), "Gespeichert: $1" },
        { std::regex(R"(^(\d\d:\d\d)  weekdays$)"), "$1  werktags" },
        { std::regex(R"(^(\d\d:\d\d)  daily$)"), "$1  täglich" },
        { std::regex(R"(^(\d\d:\d\d)  weekends$)"), "$1  Wochenende" },
        { std::regex(R"(^'(.*)' changed\.$)"), "„$1“ geändert." },
        { std::regex(R"(^Hold the card of '(.*)' to the reader \(within 30 s\)\.\nIts level is above (\d+): the card alone will not log it in \(the PIN will\)\.$)"), "Die Karte von „$1“ an den Leser halten (innerhalb 30 s).\nIhre Stufe liegt über $2: die Karte allein meldet nicht an (die PIN schon)." },
        { std::regex(R"(^Hold the card of '(.*)' to the reader \(within 30 s\)\.$)"), "Die Karte von „$1“ an den Leser halten (innerhalb 30 s)." },
        { std::regex(R"(^The card is now '(.*)''s\.$)"), "Die Karte gehört jetzt „$1“." },
        { std::regex(R"(^'(.*)' has no card now\.$)"), "„$1“ hat jetzt keine Karte." },
        { std::regex(R"(^the card is '(.*)''s already$)"), "die Karte gehört schon „$1“" },
        { std::regex(R"(^too short to be a card$)"), "zu kurz für eine Karte" },
        { std::regex(R"(^'(.*)' added\.$)"), "„$1“ hinzugefügt." },
        { std::regex(R"(^'(.*)' deleted\.$)"), "„$1“ gelöscht." },
        { std::regex(R"(^'(.*)' is the last user who can open the system settings$)"), "„$1“ ist der letzte Benutzer, der die Systemeinstellungen öffnen kann" },
        { std::regex(R"(^(.*) = (.*)  \(kept inside the limits of the tag\)$)"), "$1 = $2 (der eingegebene Wert lag außerhalb der Grenzen und wurde begrenzt)" },
        { std::regex(R"re(^"(.*)" is not a value for a tag of type (.*)\.$)re"), "„$1“ ist kein Wert für eine Variable vom Typ $2." },
        // the login screen
        { std::regex(R"(^Logged in, but this needs (.*) or higher\.$)"), "Angemeldet, aber hierfür ist $1 oder höher nötig." },
        { std::regex(R"(^(.*) or higher is needed\.$)"), "$1 oder höher ist nötig." },
        { std::regex(R"(^Locked\. Try again in (\d+) s\.$)"), "Gesperrt. In $1 s erneut versuchen." },
        { std::regex(R"(^Locked\. Try again in (\d+) min (\d+) s\.$)"), "Gesperrt. In $1 min $2 s erneut versuchen." },
        { std::regex(R"(^Wrong PIN\. (\d+) more tries\.$)"), "Falsche PIN. Noch $1 Versuche." },
        { std::regex(R"(^Change the PIN of '(.*)'\?$)"), "Die PIN von „$1“ ändern?" },
        { std::regex(R"(^Add '(.*)' with this PIN\?$)"), "„$1“ mit dieser PIN hinzufügen?" },
        { std::regex(R"(^Change '(.*)'\?$)"), "„$1“ ändern?" },
        { std::regex(R"(^Add '(.*)'\?$)"), "„$1“ hinzufügen?" },
        { std::regex(R"(^Its level is above (\d+): the card alone will not log it in \(the PIN will\)\.$)"), "Ihre Stufe liegt über $1: die Karte allein meldet nicht an (die PIN schon)." },
        // what went wrong, with the reason as it came
        { std::regex(R"(^Not installed: ([\s\S]*)$)"), "Nicht installiert: $1" },
        { std::regex(R"(^Not changed: ([\s\S]*)$)"), "Nicht geändert: $1" },
        { std::regex(R"(^Not removed: ([\s\S]*)$)"), "Nicht entfernt: $1" },
        { std::regex(R"(^Not written: ([\s\S]*)$)"), "Nicht geschrieben: $1" },
        { std::regex(R"(^Backup failed: ([\s\S]*)$)"), "Sicherung fehlgeschlagen: $1" },
        { std::regex(R"(^Backup written to ([\s\S]*)$)"), "Sicherung geschrieben nach $1" },
        { std::regex(R"(^A project was received but not installed: ([\s\S]*)$)"), "Ein Projekt wurde empfangen, aber nicht installiert: $t1" },
        },
    };
    return l;
}

const Language& chinese()
{
    static const Language l = {
        {
#include "system_i18n_zh.inc"
        },
        {
        // who may operate the device after an install (access.hpp: the changes that widen access, a line each)
        { std::regex(R"(^Adds the user (.*) \(level (\d+)\)$)"), "添加用户 $1（级别 $2）" },
        { std::regex(R"(^Adds the user (.*) \(level (\d+), with a card\)$)"), "添加用户 $1（级别 $2，带卡）" },
        { std::regex(R"(^User (.*): level (\d+) -> (\d+)$)"), "用户 $1：级别 $2 → $3" },
        { std::regex(R"(^User (.*): another PIN$)"), "用户 $1：PIN 已更换" },
        { std::regex(R"(^User (.*): a card is added$)"), "用户 $1：新增一张卡" },
        { std::regex(R"(^User (.*): another card$)"), "用户 $1：卡已更换" },
        { std::regex(R"(^System settings: from level (\d+) -> (\d+)$)"), "系统设置：所需级别 $1 → $2" },
        { std::regex(R"(^A card alone logs in up to level (\d+) -> (\d+)$)"), "仅凭卡可登录的最高级别：$1 → $2" },
        { std::regex(R"(^Automatic logout: (\d+) s -> never$)"), "自动注销：$1 秒 → 从不" },
        { std::regex(R"(^Automatic logout: (\d+) s -> (\d+) s$)"), "自动注销：$1 秒 → $2 秒" },
        { std::regex(R"(^Wrong PINs before a lock: (\d+) -> (\d+)$)"), "锁定前允许的错误 PIN 次数：$1 → $2" },
        { std::regex(R"(^Lock after wrong PINs: (\d+) s -> (\d+) s$)"), "输错 PIN 后的锁定时间：$1 秒 → $2 秒" },
        { std::regex(R"(^Corner that opens the system settings: (.*) -> (.*)$)"), "打开系统设置的角：$1 → $2" },
        { std::regex(R"(^\.\.\. \(\+(\d+) more\)$)"), "…（另有 $1 项）" },
        { std::regex(R"(^A runtime was received but not installed: ([\s\S]*)$)"), "已接收运行时，但未安装：$t1" },
        { std::regex(R"(^device (.*) has no NetworkManager connection$)"), "设备 $1 没有 NetworkManager 连接" },
        { std::regex(R"(^nmcli: ([\s\S]*)$)"), "无法更改网络设置（nmcli：$1）" },
        { std::regex(R"(^activation failed: ([\s\S]*)$)"), "无法启用新设置：$1" },
        { std::regex(R"(^the runtime in use cannot be kept as (.*): ([\s\S]*)$)"), "无法将正在使用的运行时保留为 $1：$2" },
        { std::regex(R"(^the runtime in use cannot be moved aside: ([\s\S]*)$)"), "无法移开正在使用的运行时：$1" },
        { std::regex(R"(^the new runtime cannot be put in place: ([\s\S]*)$)"), "无法放置新的运行时：$1" },
        { std::regex(R"(^the runtime of this device is not where it is expected \((.*)\)$)"), "此设备的运行时不在预期位置（$1）" },
        { std::regex(R"(^cannot be written: (.*)$)"), "无法写入：$1" },
        { std::regex(R"(^Press Apply again to set the clock to (.*): logs, alarms and schedules go by the new time\.$)"), "再按一次“应用”将时钟设为 $1：日志、报警和计划将按新时间运行。" },
        { std::regex(R"(^Press Apply again to change the address to (.*): the device is reached only there afterwards\.$)"), "再按一次“应用”将地址改为 $1：之后只能通过该地址访问设备。" },
        { std::regex(R"(^the upload '(.*)' is switched off$)"), "上传“$1”已关闭" },
        { std::regex(R"(^Delete the user '(.*)'\?$)"), "删除用户“$1”？" },
        { std::regex(R"(^The password needs at least (\d+) characters\.$)"), "密码至少需要 $1 个字符。" },
        { std::regex(R"(^Backup written to (.*)\. It holds the device's passwords and PINs: keep the USB memory safe\.$)"), "备份已写入 $1。其中含有本设备的密码和 PIN：请妥善保管 U 盘。" },
        { std::regex(R"(^Driver: (.*)$)"), "驱动：$1" },
        // System > Driver: an entry that is refused, with what it may be (driver_number_range)
        { std::regex(R"(^(.*): (-?[\d.]+) \.\. (-?[\d.]+) \(a whole number\)$)"), "$t1：请输入 $2 ～ $3 的整数" },
        { std::regex(R"(^(.*): (-?[\d.]+) \.\. (-?[\d.]+)$)"), "$t1：请输入 $2 ～ $3 的数" },
        { std::regex(R"(^(.*): a number is needed$)"), "$t1：请输入数字" },
        { std::regex(R"(^(.*): an address is needed$)"), "$t1：请输入地址" },
        { std::regex(R"(^The data log has no group '(.*)'\.$)"), "数据日志中没有组“$1”。" },
        { std::regex(R"(^Receiving, (\d+) designers?$)"), "接收中，设计器 $1 个" },
        { std::regex(R"(^(\d+) accepted designers?$)"), "已接受的设计器：$1 个" },
        { std::regex(R"(^(\d+) keys?$)"), "密钥 $1 个" },
        { std::regex(R"(^(\d+) registered keys? in (.*)$)"), "已登记的密钥 $1 个（$2）" },
        { std::regex(R"(^\.\.\. and (\d+) more \(not shown\)$)"), "… 另有 $1 个（未显示）" },
        { std::regex(R"(^On for (\d+):(\d+) more: deploy from the new designer now\.$)"), "还将开启 $1:$2：请现在从新的设计器部署。" },
        { std::regex(R"(^On, port (\d+) at ([^\n]*)\nThis device: (.*)$)"), "开，端口 $1，地址 $2\n本机：$3" },
        { std::regex(R"(^(\d+) users?, edited on this device$)"), "用户 $1 个（在本机编辑）" },
        { std::regex(R"(^(\d+) users?, as defined in the project$)"), "用户 $1 个（按项目定义）" },
        { std::regex(R"(^Port (\d+): other machines can connect(.*)$)"), "端口 $1：其他设备可以连接$2" },
        { std::regex(R"(^Port (\d+): this device only \(no password set\)(.*)$)"), "端口 $1：仅限本机（未设置密码）$2" },
        { std::regex(R"(^(\d+) s$)"), "$1 秒" },
        { std::regex(R"(^Next (.*)$)"), "下次 $1" },
        { std::regex(R"(^Saved: (.*)  \(off\)$)"), "已保存：$1（关）" },
        { std::regex(R"(^Saved: (.*)$)"), "已保存：$1" },
        { std::regex(R"(^(\d\d:\d\d)  weekdays$)"), "$1  工作日" },
        { std::regex(R"(^(\d\d:\d\d)  daily$)"), "$1  每天" },
        { std::regex(R"(^(\d\d:\d\d)  weekends$)"), "$1  周末" },
        { std::regex(R"(^'(.*)' changed\.$)"), "已更改“$1”。" },
        { std::regex(R"(^Hold the card of '(.*)' to the reader \(within 30 s\)\.\nIts level is above (\d+): the card alone will not log it in \(the PIN will\)\.$)"), "请将“$1”的卡靠近读卡器（30 秒内）。\n其级别高于 $2：仅凭卡无法登录（需要 PIN）。" },
        { std::regex(R"(^Hold the card of '(.*)' to the reader \(within 30 s\)\.$)"), "请将“$1”的卡靠近读卡器（30 秒内）。" },
        { std::regex(R"(^The card is now '(.*)''s\.$)"), "此卡现在属于“$1”。" },
        { std::regex(R"(^'(.*)' has no card now\.$)"), "“$1”现在没有卡。" },
        { std::regex(R"(^the card is '(.*)''s already$)"), "此卡已属于“$1”" },
        { std::regex(R"(^too short to be a card$)"), "太短，不像卡号" },
        { std::regex(R"(^'(.*)' added\.$)"), "已添加“$1”。" },
        { std::regex(R"(^'(.*)' deleted\.$)"), "已删除“$1”。" },
        { std::regex(R"(^'(.*)' is the last user who can open the system settings$)"), "“$1”是最后一个可以打开系统设置的用户" },
        { std::regex(R"(^(.*) = (.*)  \(kept inside the limits of the tag\)$)"), "$1 = $2（输入的值超出变量范围，已限制在范围内）" },
        { std::regex(R"re(^"(.*)" is not a value for a tag of type (.*)\.$)re"), "“$1”不是 $2 类型变量的值。" },
        // the login screen
        { std::regex(R"(^Logged in, but this needs (.*) or higher\.$)"), "已登录，但需要 $1 或更高级别。" },
        { std::regex(R"(^(.*) or higher is needed\.$)"), "需要 $1 或更高级别。" },
        { std::regex(R"(^Locked\. Try again in (\d+) s\.$)"), "已锁定。请在 $1 秒后重试。" },
        { std::regex(R"(^Locked\. Try again in (\d+) min (\d+) s\.$)"), "已锁定。请在 $1 分 $2 秒后重试。" },
        { std::regex(R"(^Wrong PIN\. (\d+) more tries\.$)"), "PIN 错误（还可尝试 $1 次）。" },
        { std::regex(R"(^Change the PIN of '(.*)'\?$)"), "更改“$1”的 PIN？" },
        { std::regex(R"(^Add '(.*)' with this PIN\?$)"), "用这个 PIN 添加“$1”？" },
        { std::regex(R"(^Change '(.*)'\?$)"), "更改“$1”？" },
        { std::regex(R"(^Add '(.*)'\?$)"), "添加“$1”？" },
        { std::regex(R"(^Its level is above (\d+): the card alone will not log it in \(the PIN will\)\.$)"), "其级别高于 $1：仅凭卡无法登录（需要 PIN）。" },
        // what went wrong, with the reason as it came
        { std::regex(R"(^Not installed: ([\s\S]*)$)"), "未安装：$1" },
        { std::regex(R"(^Not changed: ([\s\S]*)$)"), "未更改：$1" },
        { std::regex(R"(^Not removed: ([\s\S]*)$)"), "未移除：$1" },
        { std::regex(R"(^Not written: ([\s\S]*)$)"), "未写入：$1" },
        { std::regex(R"(^Backup failed: ([\s\S]*)$)"), "备份失败：$1" },
        { std::regex(R"(^Backup written to ([\s\S]*)$)"), "备份已写入 $1" },
        { std::regex(R"(^A project was received but not installed: ([\s\S]*)$)"), "已接收项目，但未安装：$t1" },
        },
    };
    return l;
}

const Language* language(const std::string& code)
{
    if(code == "ja") return &japanese();
    if(code == "de") return &german();
    if(code == "zh") return &chinese();
    return nullptr;                                  // English: the texts as they are
}

} // namespace

const std::vector<std::string>& system_languages()
{
    static const std::vector<std::string> codes = { "en", "ja", "de", "zh" };
    return codes;
}

void set_system_language(const std::string& lang) { g_lang = language(lang) ? lang : "en"; }
const std::string& system_language() { return g_lang; }

std::string system_language_sample(const std::string& lang)
{
    // letters the font of the project must have for the language to be used (else: English)
    if(lang == "ja") return "システム設定を開く適用戻る";
    if(lang == "de") return "äöüÄÖÜß";
    if(lang == "zh") return "系统设置应用关闭确定";
    return "";
}

bool sys_text_known(const std::string& english, const std::string& lang)
{
    const Language* l = language(lang);
    if(!l) return true;
    if(l->table.count(english)) return true;
    for(const Pattern& p : l->patterns) if(std::regex_match(english, p.re)) return true;
    return false;
}

std::string sys_text_lines(const std::string& english)
{
    std::string out;
    size_t from = 0;
    while(from <= english.size()) {
        const size_t nl = english.find('\n', from);
        const std::string line = english.substr(from, nl == std::string::npos ? std::string::npos : nl - from);
        out += sys_text(line);
        if(nl == std::string::npos) break;
        out += "\n";
        from = nl + 1;
    }
    return out;
}

std::string sys_text_in(const std::string& lang, const std::string& english)
{
    const std::string now = g_lang;
    g_lang = language(lang) ? lang : "en";
    std::string out = sys_text(english);
    g_lang = now;
    return out;
}

std::string sys_text(const std::string& english)
{
    const Language* l = language(g_lang);
    if(!l || english.empty()) return english;
    auto it = l->table.find(english);
    if(it != l->table.end()) return it->second;
    for(const Pattern& p : l->patterns) {
        std::smatch m;
        if(!std::regex_match(english, m, p.re)) continue;
        if(p.to.find("$t") == std::string::npos) return std::regex_replace(english, p.re, p.to);
        // "$t1": the reason it took out is a text of the runtime too (it stayed English); "$1": as it is (a name)
        std::string out;
        for(size_t i = 0; i < p.to.size(); i++) {
            const bool tr = p.to[i] == '$' && i + 2 < p.to.size() && p.to[i + 1] == 't' && std::isdigit(static_cast<unsigned char>(p.to[i + 2]));
            const bool raw = p.to[i] == '$' && i + 1 < p.to.size() && std::isdigit(static_cast<unsigned char>(p.to[i + 1]));
            if(tr || raw) {
                const size_t n = static_cast<size_t>(p.to[i + (tr ? 2 : 1)] - '0');
                const std::string c = n < m.size() ? m[n].str() : std::string();
                out += tr ? sys_text(c) : c;
                i += tr ? 2 : 1;
            }
            else out += p.to[i];
        }
        return out;
    }
    return english;
}

} // namespace hml
