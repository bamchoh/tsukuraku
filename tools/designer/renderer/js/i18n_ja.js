// Japanese texts of the designer (the property names and the short words are in i18n.js).
//   TEXT_JA      whole texts, by their English wording
//   PATTERNS_JA  texts with values in them: [regular expression, replacement with $1 ...]
// Messages that come from the host program (the log of a deploy, error details) stay English.
'use strict';

Object.assign(I18N.TEXT_JA, {
  // ---- toolbar tooltips
  'New project (Ctrl+N)': '新しいプロジェクト (Ctrl+N)', 'Open project.json (Ctrl+O)': 'プロジェクトを開く (Ctrl+O)', 'Save (Ctrl+S)': '保存 (Ctrl+S)',
  'Save as': '別名で保存', 'Undo (Ctrl+Z)': '元に戻す (Ctrl+Z)', 'Redo (Ctrl+Y)': 'やり直し (Ctrl+Y)', 'Zoom out': '縮小', 'Zoom in': '拡大',
  'Fit to window': 'ウィンドウに合わせる', 'Show the JSON of the current screen': '現在の画面の JSON を表示',
  'Render this screen with hml_runtime (saves first)': 'この画面を hml_runtime で描画して表示（先に保存します）',
  'Launch hml_runtime with this project (saves first)': 'このプロジェクトを hml_runtime で起動（先に保存します）',
  'Send this project to a target (Raspberry Pi) and restart it there - directly, or over SSH (saves first)': 'このプロジェクトをターゲット（Raspberry Pi）へ送り、そこで再起動します。直接送るか SSH で送ります（先に保存します）',
  'Language of the designer / 表示言語': '表示言語 / Language of the designer',
  'Screen editor (Ctrl+1)': '画面の編集 (Ctrl+1)', 'Tag list (Ctrl+2)': 'タグ一覧 (Ctrl+2)', 'Drivers (Ctrl+3)': 'ドライバー (Ctrl+3)',
  'Lua scripts (Ctrl+4)': 'Lua スクリプト (Ctrl+4)', 'Data log, alarms, operation log, system log (Ctrl+5)': '変数ロギング、アラーム、操作ログ、システムログ (Ctrl+5)',
  'Users, levels and login (Ctrl+6)': 'ユーザー、レベル、ログイン (Ctrl+6)',
  'Duplicate (Ctrl+D)': '複製 (Ctrl+D)', 'Delete (Del)': '削除 (Del)', 'One step back (up in the list: drawn under the widget after it)': '1 つ奥へ（一覧で 1 つ上へ。次の部品の下に描かれる）',
  'One step forward (down in the list: drawn over the widget before it)': '1 つ手前へ（一覧で 1 つ下へ。前の部品の上に描かれる）', 'Move into the previous panel': '1 つ前のパネルの中へ入れる',
  'Move out of the parent panel': '親パネルの外へ出す',

  // ---- screens / tags
  'start screen': '開始画面', 'rename': '名前の変更', 'delete': '削除', 'remove': '削除', 'filter by name': '名前で絞り込み', '+ Add tag': '+ タグを追加',
  'Screen name': '画面の名前', 'New screen name': '新しい画面の名前', 'A screen name is letters A-Z, digits, _ and - only (it is the file name)': '画面の名前に使えるのは、半角の英字・数字・_・- だけです（ファイル名になるため）', 'Another screen has this name': 'この名前の画面がもうあります', 'Type a name': '名前を入れてください', 'Name it "{0}"': '「{0}」にする', 'name already used or invalid': 'その名前はすでに使われているか、使えない名前です',
  'Discard unsaved changes?': '保存していない変更を破棄しますか？',

  // ---- property panel
  'drag to resize': 'ドラッグでサイズ変更', 'px / 50% / content': 'px / 50% / content', '#rrggbb / red': '#rrggbb / red', 'value or {tag}': '値 または {タグ}',
  '+ bind': '+ 連動を追加', 'Duplicated: no tag in it to number': '複製しました（番号を進めるタグがありません）', '{0} of {1} widgets here (Alt + click: the next one below)': 'ここの部品 {1} 個のうち {0} 番目（Alt + クリックで次の下の部品）', 'Alt + drag: no snapping': 'Alt + ドラッグで吸着しない', 'type a tag name, or choose one': 'タグ名を入力するか選ぶ', 'Drag to change the height (double-click: back to the default)': 'ドラッグで高さを変える（ダブルクリックで元に戻す）', 'Its place follows the tag "{0}" while values are tried: the drag moved its place for when the tag has no value': '値を試している間、この部品の位置はタグ「{0}」に従います。ドラッグで変えたのは、タグに値がないときの位置です', 'choose a tag': 'タグを選ぶ', '+ add event…': '+ イベントを追加…', '+ action': '+ 動作を追加', 'remove event': 'イベントを削除', '+ map entry': '+ 対応を追加',
  'map value → color': '値 → 色の対応', '+ series': '+ 系列を追加', 'series (tag / color / scale)': '系列（タグ / 色 / 倍率）', 'x,y per line': '1 行に x,y',
  'choose a PNG (copied into the project)': 'PNG を選ぶ（プロジェクトにコピーされます）', 'tag': 'タグ', 'type here': 'ここに入力',
  'minimum user level to open this screen (0 / empty = everybody); the login screen is shown first. Needs users (Users tab)':
    'この画面を開くのに必要なユーザーレベル（0 / 空欄 = 誰でも）。足りないときはログイン画面が先に出ます。ユーザー管理（ユーザー タブ）が必要です',
  'pie: degrees, 0 = right, clockwise': '扇形: 角度（度）。0 が右、時計回り',
  'pie: the same as start_angle (default) = the whole ellipse': '扇形: 開始角度と同じ（既定）なら楕円の全体',
  '"{0}" is not a colour the device draws: #rrggbb, #rgb or a palette name (red, blue_grey, ...). Left as it was': '「{0}」は実機で描ける色ではありません。#rrggbb、#rgb、パレットの名前（red、blue_grey など）で書いてください。元のままにしました',
  'minimum user level to operate this (0 / empty = everybody). Levels are defined on the Users tab':
    'この部品を操作するのに必要なユーザーレベル（0 / 空欄 = 誰でも）。レベルはユーザー タブで定義します',
  'for users below the level: disable (greyed out), hide, or login (looks normal; a touch opens the login screen)':
    'レベルが足りないユーザーへの見せ方: disable（薄く表示して操作不可）、hide（非表示）、login（通常表示。触るとログイン画面）',

  // ---- project tab
  'SDL window zoom (PC only)': 'PC で動かすときのウィンドウ拡大率', 'theme scale': 'テーマの拡大基準',
  'frames per second at most': '1 秒に描く回数の上限',
  '% of the time drawing may take at most, so that touch, tags and scripts keep the rest (100 = no limit)': '描画に使ってよい時間の割合。残りはタッチ、タグ、スクリプトのため（100 = 制限なし）',
  'the panel reports X where the screen has Y': 'タッチパネルの X が画面の Y にあたる場合にオン',
  'empty = auto detect': '空欄 = 自動検出',
  'Shown during boot by hml-splash.service (hml_runtime --splash) until the HMI starts. PNG, centred and shrunk to fit; empty = the project title. Background default: black.':
    '起動中、HMI が始まるまで hml-splash.service（hml_runtime --splash）が表示します。PNG を中央に、収まるように縮小して表示。空欄ならプロジェクトのタイトル。背景の既定は黒です。',
  '3.5" LCD 480x320 (ADS7846 touch)': '3.5 インチ LCD 480x320（ADS7846 タッチ）', '7" touch display 800x480': '7 インチ タッチディスプレイ 800x480',
  '10.1" touch display 1024x600': '10.1 インチ タッチディスプレイ 1024x600', 'HD 1280x720': 'HD 1280x720',
  'Undo / redo (in a field too, once what is typed is taken)': '元に戻す / やり直す（入力欄でも、Enter などで確定した後なら効きます）',
  'You will be asked where to save the project: as one file (name.hmlproj, easy to carry around), or as a folder (choose "Project folder" in the dialog: project.json with screens/ and assets/ next to it).':
    '保存先はこのあと尋ねます。1 つのファイル（名前.hmlproj。持ち運びしやすい）か、フォルダー（ダイアログの「ファイルの種類」で "Project folder (project.json)" を選ぶ。project.json と、その隣に screens/ と assets/）を選べます。',

  // ---- drivers
  'Simulation': 'シミュレーション', 'Modbus TCP client': 'Modbus TCP クライアント', 'Modbus RTU client (serial)': 'Modbus RTU クライアント（シリアル）',
  'Modbus ASCII client (serial)': 'Modbus ASCII クライアント（シリアル）', 'OPC UA server': 'OPC UA サーバー',
  'Simulation (sim)': 'シミュレーション (sim)', 'Modbus TCP client (modbus_tcp)': 'Modbus TCP クライアント (modbus_tcp)',
  'Modbus RTU client (serial) (modbus_rtu)': 'Modbus RTU クライアント（シリアル） (modbus_rtu)',
  'Modbus ASCII client (serial) (modbus_ascii)': 'Modbus ASCII クライアント（シリアル） (modbus_ascii)', 'OPC UA server (opcua_server)': 'OPC UA サーバー (opcua_server)',
  'Items': '項目', 'Register map': 'レジスタの割り付け', 'Published tags (empty = all tags, read/write)': '公開するタグ（空 = すべてのタグを読み書き可で公開）',
  'raw JSON': 'JSON を直接編集', 'Select a driver on the left.': '左の一覧からドライバーを選んでください。',
  'No drivers. Add one on the left (Modbus TCP, OPC UA server ...).': 'ドライバーがありません。左で追加してください（Modbus TCP、OPC UA サーバーなど）。',
  'Unknown driver type; edit the JSON below.': '未対応のドライバーです。下の JSON を直接編集してください。',
  'serial port: /dev/ttyUSB0 on the device, COM4 on Windows. Leave empty and fill in host / port to go through a serial gateway (TCP)':
    'シリアルポート。装置では /dev/ttyUSB0、Windows では COM4 など。空欄にしてホスト / ポートを入れると、シリアル–イーサネット変換器（TCP）経由になります',
  'unit (slave) address; a row of the map may name another one': 'ユニット（スレーブ）番号。割り付けの行ごとに別の番号を指定できます',
  'how long to wait for an answer': '応答を待つ時間',
  'how long to wait for an answer - longer than the slowest answer of the units: an answer that comes later can be taken for the answer to the next request': '応答を待つ時間。ユニットのいちばん遅い応答より長くする（それより遅れて届いた応答は、次の要求への応答と取り違えることがある）',
  'serial gateway: its address (only without device)': 'シリアル変換器のアドレス（シリアルポートが空欄のときだけ）', 'serial gateway: its TCP port': 'シリアル変換器の TCP ポート',
  'device on this PC': 'この PC でのポート', 'e.g. COM4 (empty: the same as device)': '例: COM4（空欄ならシリアルポートと同じ）',
  'the port to use when the project runs on this PC (Run / Preview). Kept on this PC (project.local.json), not deployed':
    'このプロジェクトをこの PC で動かすとき（実行 / プレビュー）に使うポート。この PC にだけ保存され（project.local.json）、デプロイでは送られません',
  'Find serial ports …': 'シリアルポートを探す …', 'lists the ports of the target and of this PC': 'ターゲットとこの PC のポートを一覧表示します',
  'save the project first': '先にプロジェクトを保存してください', 'enabled': '有効',

  // ---- scripts
  '+ Add script': '+ スクリプトを追加', 'Lua API': 'Lua で使えるもの', 'when the script runs': 'スクリプトを実行するタイミング',
  'period in milliseconds (minimum 10)': '周期（ミリ秒、最小 10）',
  'Lua 5.4. All scripts share one Lua state: a function or variable defined by a startup script can be used by the others.':
    'Lua 5.4。すべてのスクリプトは 1 つの Lua 環境を共有します。startup スクリプトで定義した関数や変数は、ほかのスクリプトから使えます。',

  // ---- logs
  'Data log': '変数ロギング', 'Alarms': 'アラーム', 'Operation log': '操作ログ', 'System log': 'システムログ', ' record': ' 記録する', 'Groups': 'グループ',
  'rows older than this are deleted (0 = keep forever)': 'これより古い行を削除（0 = 無期限）',
  'size of the database in MB; the oldest rows are deleted above this (0 = unlimited)': 'データベースの容量（MB）。超えたら古い行から削除（0 = 無制限）',
  'string tag holding the current operator; its value is stored with every row': '現在のオペレーター名を持つ文字列タグ。各行にその値を記録します',
  'minimum level that is recorded': '記録する最低レベル',
  'Tag values over time, in groups. A group is recorded periodically (interval), when one of its tags changes (change; interval_ms = minimum time between samples), when trigger_tag turns on (tag), or only on request (manual: call "data_log.sample"). Export: hml_runtime --export-data-log out.csv project.json --group <name>, or call "data_log.export" (arg = group or group,file).':
    'タグの値をグループ単位で時系列に記録します。記録のタイミングは、周期（interval）、グループ内のタグが変化したとき（change。interval_ms は最小間隔）、トリガータグがオンになったとき（tag）、要求されたときだけ（manual: call "data_log.sample"）から選びます。書き出し: hml_runtime --export-data-log out.csv project.json --group <名前>、または call "data_log.export"（引数 = グループ、または グループ,ファイル）。',
  'A condition on a tag; every raise and clear is recorded. condition "true" = the tag is on / non-zero; the others compare the tag with value, or with value_tag if given. Export: hml_runtime --export-alarm-log out.csv project.json, or call "alarm_log.export".':
    'タグに対する条件です。発生と復帰を 1 行ずつ記録します。条件 "true" はタグがオン（0 以外）、そのほかはタグを値（または比較するタグ）と比べます。書き出し: hml_runtime --export-alarm-log out.csv project.json、または call "alarm_log.export"。',
  'What the operator did on the screens: values written from widgets and by set / toggle / inc / dec actions (old and new value), screen changes, scripts and calls started from widget events. Text typed into a password field is never stored. Export: hml_runtime --export-operation-log out.csv project.json, or call "operation_log.export".':
    'オペレーターが画面で行った操作を記録します。部品や set / toggle / inc / dec の動作によるタグへの書き込み（変更前後の値）、画面の切り替え、イベントから実行したスクリプトや call。パスワード欄に入力した内容は記録しません。書き出し: hml_runtime --export-operation-log out.csv project.json、または call "operation_log.export"。',
  'Runtime messages: script errors, driver connects / disconnects, project load messages, Lua log() / warn(). Export: hml_runtime --export-system-log out.csv project.json, or call "system_log.export".':
    'ランタイムのメッセージを記録します。スクリプトのエラー、ドライバーの接続 / 切断、プロジェクト読み込み時のメッセージ、Lua の log() / warn()。書き出し: hml_runtime --export-system-log out.csv project.json、または call "system_log.export"。',

  // ---- users
  ' user management': ' ユーザー管理を使う',
  'names of level 1, 2, 3 ... (default: Operator, Maintenance, Admin)': 'レベル 1, 2, 3 … の名前（既定: Operator, Maintenance, Admin）',
  'level needed to open the system settings on the device (default: the highest level; 0 = no restriction)': '装置のシステム設定を開くのに必要なレベル（既定: いちばん高いレベル。0 = 制限なし）',
  'log out after this many seconds without input (default 300, 0 = never)': 'この秒数だけ操作がないとログアウト（既定 300、0 = しない）',
  'wrong PINs in a row before the user is locked (default 5)': 'PIN を続けてこの回数まちがえるとロック（既定 5）',
  'how long a locked user must wait, in seconds (default 60); each further lock in a row is twice as long, up to one hour': 'ロックされたユーザーが待つ時間（秒、既定 60）。ロックが続くと、そのたびに 2 倍になります（最長 1 時間）',
  'set (type a new one to change)': '設定済み（変えるときは新しい PIN を入力）', 'not set: 4 to 8 digits': '未設定: 4〜8 桁の数字', 'PIN: 4 to 8 digits': 'PIN は 4〜8 桁の数字です',
  'This PIN is one that is tried first (0000, 1234 ...): better type another one': 'この PIN は最初に試される番号です（0000、1234 など）。別の PIN にすることをおすすめします',
  'Users log in on the device with a PIN (the built-in login screen: action "login", or automatically when something needs a level). Give screens and widgets a minimum level in their properties (Screen > level, Access > level). Level 0 = nobody logged in. Tags for your screens: sys.user.name, sys.user.level, sys.user.level_name, sys.user.logged_in.':
    'ユーザーは装置で PIN を入れてログインします（組み込みのログイン画面。動作 "login" で開くほか、レベルが必要な操作をすると自動で出ます）。画面と部品には、プロパティで必要レベルを設定します（画面 > 必要レベル、アクセス制限 > 必要レベル）。レベル 0 は誰もログインしていない状態です。画面で使えるタグ: sys.user.name、sys.user.level、sys.user.level_name、sys.user.logged_in。',
  'PINs are stored as salted hashes, not as text. A PIN is short, so this only keeps it from being read by accident; anyone who has the project file can still try all combinations. Users can also be added, changed and removed on the device (System > Users). Once that was done, the device keeps its own list (project.local.json) and a deploy does not replace it; the Deploy dialog shows this and can remove the device\'s list.':
    'PIN は文字のままではなく、ソルト付きのハッシュで保存します。PIN は桁数が少ないので、うっかり読めてしまうことを防ぐ程度の保護です（プロジェクトのファイルを持っている人は総当たりで割り出せます）。ユーザーは装置の画面（System > Users）でも追加、変更、削除ができます。装置で編集すると、装置は自分の一覧（project.local.json）を使うようになり、デプロイしても置き換わりません。デプロイのダイアログにその旨が表示され、装置側の一覧を消すこともできます。',

  // ---- save / open
  'Save the project in its own folder?': 'プロジェクト専用のフォルダーに保存しますか？', 'Save here anyway': 'このまま保存', 'Create the folder': 'フォルダーを作る',
  'new folder': '新しいフォルダー',
  'A project should have a folder of its own: project.json, screens/ and assets/ are created in it, and its name is the name of the project on the target.':
    'プロジェクトには専用のフォルダーを使ってください。その中に project.json、screens/、assets/ が作られ、フォルダー名がターゲットでのプロジェクト名になります。',
  'Letters, digits, . _ - only (it is also used as the folder name on the target).': '英数字と . _ - だけが使えます（ターゲットでのフォルダー名にもなります）。',
  'Drag to move': 'ドラッグで動かせます', 'Fold': 'たたむ',
  'folder name: letters, digits, . _ - (not starting with . or -)': 'フォルダー名には英数字と . _ - が使えます（先頭に . や - は使えません）',
  'save the project first (images are copied into its assets/ folder)': '先にプロジェクトを保存してください（画像は assets/ フォルダーにコピーされます）',
  'hml_runtime not found next to the designer: Preview / Run are unavailable': 'デザイナーと同じ場所に hml_runtime が見つかりません。プレビューと実行は使えません',

  // ---- preview
  'Rendering with hml_runtime…': 'hml_runtime で描画しています…',

  // ---- serial ports dialog
  'Serial ports': 'シリアルポート', 'Looking for serial ports …': 'シリアルポートを探しています …', 'No serial port was found.': 'シリアルポートが見つかりませんでした。',
  'Group into a panel': 'パネルにまとめる', 'Ungroup': 'まとめを解く', 'Only widgets of a panel without a layout (or of the screen) can be grouped': 'まとめられるのは、レイアウトのないパネル（または画面）の部品だけです',
  'On the target': 'ターゲット', 'On this PC': 'この PC',
  'Goes into the project ("device"): the name the port has where the project will run.': 'プロジェクト（シリアルポートの欄）に入ります。プロジェクトを動かす機械での名前です。',
  'The long name on the right stays the same when adapters are plugged in another order; /dev/ttyUSB0 may become /dev/ttyUSB1.':
    '右の長い名前は、変換器を挿す順番が変わっても同じです。/dev/ttyUSB0 は /dev/ttyUSB1 に変わることがあります。',
  'The target is not known yet: enter its address once in the Deploy dialog (and deploy), then its ports are listed here.':
    'ターゲットがまだ分かりません。デプロイのダイアログでアドレスを入れて一度デプロイすると、ここにターゲットのポートが出ます。',
  'For running the project here (Run / Preview). Stored on this PC only (project.local.json), not deployed.':
    'この PC で動かすとき（実行 / プレビュー）用です。この PC にだけ保存され（project.local.json）、デプロイでは送られません。',

  // ---- deploy dialog
  'target (host)': 'ターゲット（ホスト）', 'user': 'ユーザー', 'private key': '秘密鍵', 'remote folder': '配置先フォルダー', 'send runtime': 'ランタイムも送る',
  'Change the type (place, size, binds and events stay)': '種類を変える（位置・大きさ・連動・イベントはそのまま）', 'A widget with widgets in it can only become a panel': '中に部品がある部品は、パネルにしか変えられません', 'The new type has no: {0} (taken out; Undo puts it back)': '新しい種類にないので外しました: {0}（元に戻すで戻ります）',
  'run on target': 'ターゲットで表示', 'restart runtime': 'ランタイムを再起動', 'local settings': 'ローカル設定',
  'Operate': '操作', 'Operate: a click on the canvas presses buttons, flips switches, moves sliders with the values tried (nothing is edited)': '操作: キャンバスをクリックすると、試している値でボタンを押し、スイッチを切り替え、スライダーを動かします（編集はしません）',
  'Register…': '鍵を登録…',
  '192.168.0.10 or raspberrypi.local': '192.168.0.10 または raspberrypi.local', 'default key (~/.ssh/id_*)': '既定の鍵 (~/.ssh/id_*)',
  'hml_runtime built for the target (Linux)': 'ターゲット用にビルドした hml_runtime（Linux）',
  'Register this key on the target (the target\'s screen must be in key management mode: System > Keys)': 'この鍵をターゲットに登録します（ターゲットの画面を鍵管理モードにしておきます: System > Keys）',
  'make this the project the target shows (it keeps doing so after a reboot)': 'このプロジェクトをターゲットの表示にする（再起動後もそのまま）',
  'restart hml_runtime on the target after installing': '配置のあと、ターゲットの hml_runtime を再起動する',
  'remove the settings changed on the target (project.local.json)': 'ターゲットで変更された設定（project.local.json）を消す',
  'Uses ssh / scp with key authentication (no password prompt). logs/ on the target are kept.': 'ssh / scp を鍵認証で使います（パスワードは聞きません）。ターゲットの logs/ は残ります。',
  'Enter the target (host) and the user.': 'ターゲット（ホスト）とユーザーを入力してください。', 'Enter the target (host) first.': '先にターゲット（ホスト）を入力してください。',
  'Start this project?': 'このプロジェクトを動かしますか？', 'Start': '動かす',
  'This project was not started on this PC before. A project is a program: starting it runs what is listed here, on this PC and on the devices it connects to. Start it only if you know where it comes from.':
    'このプロジェクトは、この PC でまだ動かしたことがありません。プロジェクトはプログラムです。動かすと、下に並んだことが、この PC と、つながる機器の上で実行されます。出どころが分かっているときだけ動かしてください。',
  'Writes to devices': '機器に書き込む', 'Sends data out': '外へデータを送る', 'Opens ports for others': 'ほかからつなげるポートを開く', 'Runs by itself': '自分で動く',
  'It writes to devices and runs things by itself: values can reach a device without anybody pressing a button.':
    '機器に書き込み、かつ自分で動くものがあります。誰もボタンを押さなくても、値が機器に届くことがあります。',
  'Ready-made buttons': 'よく使うボタン', 'Go to a screen': '画面へ移動', 'Back': '戻る', 'System settings': 'システム設定', 'Login / logout': 'ログイン',
  'A button that does this already (change it in "Events / actions")': '動作を設定済みのボタンです（「イベントと動作」で変えられます）',
  'what happens': '何をするか', 'remove this action': 'この動作を消す', 'earlier (runs first)': '前へ（先に実行）',
  'method': '方法', 'SSH (ssh / scp)': 'SSH（ssh / scp）', 'Direct (to the runtime, no SSH)': '直接（ランタイムへ。SSH なし）',
  'Click a widget to select it': 'クリックすると、その部品を選びます',
  'Sends the project to the runtime itself over an encrypted connection: no SSH server is needed on the target. logs/ and the settings made on the target are kept; the runtime restarts.':
    'プロジェクトを、暗号化した通信でランタイムへ直接送ります。ターゲットに SSH サーバーは要りません。ターゲットの logs/ と、ターゲットで変更した設定は残ります。ランタイムは再起動します。',
  'This designer': 'このデザイナー', 'The target': 'ターゲット',
  'A target that sees this designer for the first time asks its operator: on its screen switch on System > Deploy > Add a designer, deploy, and accept it there if it shows this fingerprint.':
    'このデザイナーを初めて見るターゲットは、操作者に確認を求めます。ターゲットの画面でシステム設定の「保守」>「デプロイ」>「デザイナーを追加」をオンにしてからデプロイし、同じ指紋が表示されていたら「承認」を押してください。',
  'designer.crt / designer.key next to the program are not used: who put them there knows that private key. This designer has its own identity. If they are your keys of an earlier version, close the designer and copy the two files into the second folder yourself; else delete them.':
    'プログラムの隣にある designer.crt / designer.key は使いません。そこに置いた人は、その秘密鍵を知っているからです。このデザイナーは自分の身元を持っています。以前のバージョンで使っていた自分の鍵なら、デザイナーを閉じて、2 つのファイルを下の 2 番目のフォルダーへ自分でコピーしてください。そうでなければ削除してください。',
  'This is the target that was confirmed before.': '前に確認したターゲットです。',
  'This is NOT the target that was confirmed before at this address (reinstalled, or another device). Deploy only if its screen (System > Deploy) shows this fingerprint.':
    'このアドレスで前に確認したターゲットとは違います（入れ直したか、別の装置です）。ターゲットの画面（System > Deploy）に同じ指紋が出ているときだけデプロイしてください。',
  'This target is new to this designer. Deploy only if its screen (System > Deploy) shows this fingerprint.':
    'このデザイナーが初めて見るターゲットです。ターゲットの画面（System > Deploy）に同じ指紋が出ているときだけデプロイしてください。',
  'The target shows the same fingerprint: deploy': 'ターゲットにも同じ指紋が出ている: デプロイする',
  'Deployed.': 'デプロイしました。', 'hml_runtime is not running on the target.': 'ターゲットで hml_runtime が動いていません。',
  'The target is running this project.': 'ターゲットはこのプロジェクトを表示しています。',
  'Local settings on the target': 'ターゲットのローカル設定', 'Files': 'ファイル',
  'None: every driver setting comes from this project.': 'ありません。ドライバー設定はすべてこのプロジェクトの値が使われます。',
  'These will be removed by this deploy; the project\'s values take effect.': 'このデプロイで削除され、プロジェクトの値が有効になります。',
  'These were changed on the target and stay in effect after a deploy (the project\'s values are not used):': 'ターゲットで変更された設定です。デプロイしてもこちらが優先されます（プロジェクトの値は使われません）:',
  'driver': 'ドライバー', 'setting': '項目', 'on the target': 'ターゲットでの値', 'in this project': 'このプロジェクトの値', '(no such driver)': '(該当するドライバーなし)',
  'The target has the same files as this project.': 'ターゲットのファイルは、このプロジェクトと同じです。',
  'The target has the same files as this project (as last saved).': 'ターゲットのファイルは、このプロジェクト（最後に保存した状態）と同じです。',
  'Unsaved changes are not part of this comparison (Deploy saves first).': '保存していない変更は、この比較に含まれていません（デプロイは先に保存します）。',
  'Waiting for the answer on the target …': 'ターゲットでの応答を待っています …',
  'The target already has this key.': 'この鍵はすでにターゲットに登録されています。', 'The key was accepted on the target.': '鍵がターゲットで承認されました。',
});

I18N.PATTERNS_JA = [
  [/^(\d+) tags$/, '$1 個のタグ'],
  [/^save failed: (.*)$/s, '保存に失敗しました: $1'], [/^saved (.*)$/, '保存しました: $1'], [/^open failed: (.*)$/s, '開けませんでした: $1'],
  [/^parse error: (.*)$/s, '読み込みエラー: $1'], [/^run failed: (.*)$/s, '実行に失敗しました: $1'],
  [/^cannot save the local settings: (.*)$/s, 'ローカル設定を保存できません: $1'],
  [/^Delete screen "(.*)"\?$/, '画面「$1」を削除しますか？'], [/^Delete script "(.*)"\?$/, 'スクリプト「$1」を削除しますか？'],
  [/^Preview: (.*)$/, 'プレビュー: $1'], [/^Screen JSON: (.*)$/, '画面の JSON: $1'], [/^Preview failed: (.*)$/s, 'プレビューに失敗しました: $1'],
  [/^This folder already contains (\d+) other item\(s\): (.*)$/s, 'このフォルダーには、ほかに $1 個の項目があります: $2'],
  [/^On the target \((.*)\)$/, 'ターゲット ($1)'], [/^Cannot ask the target: (.*)$/s, 'ターゲットに問い合わせできません: $1'],
  [/^Checking (.*) …$/, '$1 を確認しています …'], [/^Deploying to (.*) …$/, '$1 へデプロイしています …'],
  [/^Deployed, but: (.*)$/s, 'デプロイしましたが、注意があります: $1'], [/^Deploy failed: (.*)$/s, 'デプロイに失敗しました: $1'],
  [/^Check failed: (.*)$/s, '確認に失敗しました: $1'], [/^Register key: (.*)$/s, '鍵の登録: $1'],
  [/^This project has not been deployed to (.*) yet\.$/, 'このプロジェクトは、まだ $1 にデプロイされていません。'],
  [/^The target is running another project: (.*)\. This deploy switches it to this project\.$/, 'ターゲットは別のプロジェクトを表示しています: $1。このデプロイで、このプロジェクトに切り替わります。'],
  [/^The target is running another project: (.*)\. "run on target" is not ticked: it will keep running that one\.$/, 'ターゲットは別のプロジェクトを表示しています: $1。「ターゲットで表示」にチェックがないので、そのままになります。'],
  [/^Also (\d+) setting\(s\) saved on the target with the same value as this project\.$/, 'ほかに $1 項目が、このプロジェクトと同じ値でターゲットに保存されています。'],
  [/^(\d+) setting\(s\) saved on the target with the same value as this project: nothing differs, but they would not follow a change made here\.$/, '$1 項目が、このプロジェクトと同じ値でターゲットに保存されています。今は差がありませんが、ここで値を変えてもターゲットには反映されません。'],
  [/^Changed \((\d+)\):$/, '変更あり ($1):'], [/^New \((\d+)\):$/, '新規 ($1):'], [/^Only on the target, not removed by a deploy \((\d+)\):$/, 'ターゲットにだけあるファイル（デプロイでは消えません） ($1):'],
  [/^… (\d+) more$/, '… ほか $1 件'],
  [/^The (\d+) user\(s\) edited on the target will be removed by this deploy; the project's users take effect\.$/, 'ターゲットで編集された $1 人のユーザーは、このデプロイで削除され、プロジェクトのユーザーが有効になります。'],
  [/^Users were edited on the target \((\d+) user\(s\)\): they stay in effect after a deploy, the project's user list is not used there\.$/, 'ターゲットでユーザーが編集されています（$1 人）。デプロイしてもそちらが優先され、プロジェクトのユーザー一覧は使われません。'],
  [/^A new key was created: (.*)$/, '新しい鍵を作りました: $1'],
  [/^Sending the key to (.*) \(port (\d+)\)\. On the target's screen open System > Keys, turn Key management on, and accept the key if it shows this fingerprint:$/, '$1（ポート $2）へ鍵を送ります。ターゲットの画面で System > Keys を開き、Key management をオンにして、次のフィンガープリントが表示されたら Accept を押してください:'],
  [/^Project → (.*)$/, 'プロジェクト → $1'],
  [/^"(.*)" has no PIN \(4 to 8 digits\)$/, '「$1」に PIN がありません（4〜8 桁の数字）'], [/^"(.*)" is defined twice$/, '「$1」が 2 回定義されています'],
  [/^"(.*)": a name is 1 to 16 letters, digits, _ - \. or spaces$/, '「$1」: 名前は 1〜16 文字の英数字、_ - . 、空白です'],
  [/^"(.*)": the level must be 1 to (\d+)$/, '「$1」: レベルは 1〜$2 です'],
  [/^no user has level (\d+): nobody can open the system settings on the device$/, 'レベル $1 のユーザーがいません。装置のシステム設定を誰も開けません'],
  [/^unknown tags: (.*)$/, '未定義のタグ: $1'],
];
I18N.TEXT_JA['no user is defined: nobody can log in'] = 'ユーザーが定義されていません。誰もログインできません';

// ---- several widgets, copy and paste, problems
Object.assign(I18N.TEXT_JA, {
  '{0} widgets selected': '{0} 個の部品を選択中', 'placed by flex ({0} of {1})': 'flex で配置（{1} 個中 {0} 番目）', '{0} widget(s) in it have a place (align / x / y) that the flex layout ignores: it places them by their order': '中の部品 {0} 個に位置（align / x / y）があります。flex のレイアウトはこれを使わず、並び順で配置します', '{0} widget(s) copied': '{0} 個の部品をコピーしました', 'Align': '整列',
  'Change the type of all of them (place, size, binds and events stay)': 'すべての種類を変える（位置、サイズ、連動、イベントはそのまま）', '(several types)': '（複数の種類）', '{0} with widgets in them stayed: only a panel holds widgets': '中に部品がある {0} 個はそのままです（部品を入れられるのはパネルだけ）', 'Bind (tags): all': '連動（タグ）: まとめて', 'the tag all of them show; empty: none': 'すべてが表示するタグ（空: なし）', 'Place and size: all': '位置と大きさ: まとめて',
  'Settings of the alarms: acknowledge, shelve, flood, the database': 'アラームの設定（確認、一時停止、多発、データベース）',
  'More settings': '詳細設定', 'More settings ({0})': '詳細設定（{0}）',
  'Align left edges': '左端を揃える', 'Align centers horizontally': '左右の中央を揃える', 'Align right edges': '右端を揃える',
  'Align top edges': '上端を揃える', 'Align centers vertically': '上下の中央を揃える', 'Align bottom edges': '下端を揃える',
  'Space out horizontally (equal gaps)': '左右に等間隔で並べる', 'Space out vertically (equal gaps)': '上下に等間隔で並べる',
  'Same width as the first selected': '最初に選んだ部品と同じ幅にする', 'Same height as the first selected': '最初に選んだ部品と同じ高さにする',
  "These widgets are placed by their panel's layout (flex); change the order in the tree instead.": 'これらの部品はパネルのレイアウト（flex）で配置されています。並び順はツリーで変えてください。',
  'Drag one of them to move all. Arrow keys move by 1 px (Shift: 10; with a grid: to its next line, Shift: 1 px). Ctrl+C / Ctrl+V copy and paste, Ctrl+D duplicates, Del deletes. Ctrl+click adds or removes a widget.':
    'どれか 1 つをドラッグすると全部が動きます。矢印キーで 1 px（Shift で 10 px。グリッドがあるときは次の線まで、Shift で 1 px）移動。Ctrl+C / Ctrl+V でコピーと貼り付け、Ctrl+D で複製、Del で削除。Ctrl+クリックで部品を選択に追加 / 解除します。',
  'Problems ({0})': '問題 ({0})', '{0} problem(s)': '問題 {0} 件', 'no problems': '問題なし',
  'Show what will not work on the device': '装置で動かない箇所を一覧表示します',
  'no problems, {0} advice': '問題なし（助言 {0} 件）', 'Show the advice': '助言を一覧表示します', 'Advice': '助言', 'Advice ({0})': '助言 ({0})',
  'a tag has no name': '名前のないタグがあります',
  'a level is set, but user management is off (Users tab)': '必要レベルが設定されていますが、ユーザー管理がオフです（ユーザー タブ）',
});
I18N.PATTERNS_JA.push(
  // (a screen with many widgets: as `hml_runtime --check`)
  [/^the screen has more than (\d+) widgets: it is not built$/, 'この画面の部品が $1 個を超えています。装置では組み立てられません'],
  [/^the screen has (\d+) widgets, (\d+) of them data displays, text fields or meters: a Raspberry Pi 4 needs about ([\d.]+) s to open it \(a label, a bar, a button: about ([\d.]+) ms each there; a data display, a text field, a meter: about ([\d.]+) ms\)$/,
    'この画面には部品が $1 個あり、うち $2 個がデータ表示、文字の入力欄、メーターです。Raspberry Pi 4 では開くのに約 $3 秒かかります（ラベルとバーとボタンは 1 個およそ $4 ms、データ表示と文字の入力欄とメーターは 1 個およそ $5 ms）'],
  [/^the screen has (\d+) widgets: a Raspberry Pi 4 needs about ([\d.]+) s to open it \(a label, a bar, a button: about ([\d.]+) ms each there; a data display, a text field, a meter: about ([\d.]+) ms\)$/,
    'この画面には部品が $1 個あります。Raspberry Pi 4 では開くのに約 $2 秒かかります（ラベルとバーとボタンは 1 個およそ $3 ms、データ表示と文字の入力欄とメーターは 1 個およそ $4 ms）'],
  // (... with the widgets of its template: they are built into every screen that uses it)
  [/^the screen has more than (\d+) widgets with those of its template "(.*)": it is not built$/, 'この画面の部品は、テンプレート「$2」の部品と合わせて $1 個を超えています。装置では組み立てられません'],
  [/^the screen has (\d+) widgets and (\d+) cells in its tables: a Raspberry Pi 4 needs about ([\d.]+) s to open it \(a cell of a table: about ([\d.]+) ms there; a widget: ([\d.]+) to ([\d.]+) ms\)$/,
    '画面の部品が $1 個、表のセルが $2 個あります。Raspberry Pi 4 では開くのに約 $3 秒かかります（表のセル 1 個で約 $4 ms、部品 1 個で $5 〜 $6 ms）'],
  [/^the screen has (\d+) widgets with those of its template "(.*)" and (\d+) cells in its tables: a Raspberry Pi 4 needs about ([\d.]+) s to open it \(a cell of a table: about ([\d.]+) ms there; a widget: ([\d.]+) to ([\d.]+) ms\)$/,
    '画面の部品がテンプレート「$2」の分も含めて $1 個、表のセルが $3 個あります。Raspberry Pi 4 では開くのに約 $4 秒かかります（表のセル 1 個で約 $5 ms、部品 1 個で $6 〜 $7 ms）'],
  [/^the screen has (\d+) widgets with those of its template "(.*)", (\d+) of them data displays, text fields or meters: a Raspberry Pi 4 needs about ([\d.]+) s to open it \(a label, a bar, a button: about ([\d.]+) ms each there; a data display, a text field, a meter: about ([\d.]+) ms\)$/,
    'この画面には、テンプレート「$2」の部品と合わせて部品が $1 個あり、うち $3 個がデータ表示、文字の入力欄、メーターです。Raspberry Pi 4 では開くのに約 $4 秒かかります（ラベルとバーとボタンは 1 個およそ $5 ms、データ表示と文字の入力欄とメーターは 1 個およそ $6 ms）'],
  [/^the screen has (\d+) widgets with those of its template "(.*)": a Raspberry Pi 4 needs about ([\d.]+) s to open it \(a label, a bar, a button: about ([\d.]+) ms each there; a data display, a text field, a meter: about ([\d.]+) ms\)$/,
    'この画面には、テンプレート「$2」の部品と合わせて部品が $1 個あります。Raspberry Pi 4 では開くのに約 $3 秒かかります（ラベルとバーとボタンは 1 個およそ $4 ms、データ表示と文字の入力欄とメーターは 1 個およそ $5 ms）'],
  [/^"(.*)": the PIN is one that is tried first \(fewer than 4 digits\): type another one here$/, '「$1」の PIN は、最初に試される番号です（4 桁より短い）。ここで別の PIN を入力してください'],
  [/^"(.*)": the PIN is one that is tried first \(the same digit throughout\): type another one here$/, '「$1」の PIN は、最初に試される番号です（同じ数字の並び）。ここで別の PIN を入力してください'],
  [/^"(.*)": the PIN is one that is tried first \(digits in a row\): type another one here$/, '「$1」の PIN は、最初に試される番号です（連続した数字）。ここで別の PIN を入力してください'],
  [/^tag "(.*)" is defined twice$/, 'タグ「$1」が 2 回定義されています'], [/^screen "(.*)" is defined twice$/, '画面「$1」が 2 つあります'],
  [/^start screen "(.*)" does not exist$/, '開始画面「$1」がありません'],
  [/^"(.*)" \((.*)\) belongs to a page of the system settings: only a person on that page changes it; open the page with the action "system"$/, '「$1」($2) はシステム設定のページのタグです。そのページで人だけが変えられます。動作「system」でページを開いてください'],
  [/^unknown tag "(.*)" \((.*)\)$/, '未定義のタグ「$1」($c2)'], [/^unknown tag "(.*)"$/, '未定義のタグ「$1」'],
  [/^unknown screen "(.*)" \(goto\)$/, '存在しない画面「$1」(goto)'], [/^unknown script "(.*)"$/, '存在しないスクリプト「$1」'],
  [/^action "(.*)" needs user management \(Users tab\)$/, '動作 "$1" にはユーザー管理が必要です（ユーザー タブ）'],
  [/^(.*): no serial port \(device\) is set$/, '$1: シリアルポートが設定されていません'],
  [/^script "(.*)": unknown tag "(.*)"$/, 'スクリプト「$1」: 未定義のタグ「$2」'], [/^script "(.*)": unknown screen "(.*)"$/, 'スクリプト「$1」: 存在しない画面「$2」'],
  [/^(.*): unknown tag "(.*)" \(status_tag\)$/, '$1: 未定義のタグ「$2」(接続状態タグ)'], [/^(.*): unknown tag "(.*)"$/, '$1: 未定義のタグ「$2」'],
);

// ---- values of choices, shown as "中央 (center)"
Object.assign(I18N.VALUES_JA, {
  top_left: '左上', top_mid: '上中央', top_right: '右上', left_mid: '左中央', center: '中央', right_mid: '右中央',
  bottom_left: '左下', bottom_mid: '下中央', bottom_right: '右下',
  row: '横に並べる', column: '縦に並べる', row_wrap: '横 (折り返し)', column_wrap: '縦 (折り返し)', row_reverse: '横 (逆順)', column_reverse: '縦 (逆順)',
  start: '先頭', end: '末尾', space_between: '両端揃え', space_around: '均等 (両端は半分)', space_evenly: '均等',
  disable: '無効にする', hide: '隠す', login: 'ログイン画面を出す',
  wrap: '折り返す', dots: '… で省略', scroll: 'スクロール', circular: '循環', clip: '切り捨て', shift: 'ずらす',
  off: 'なし', on: '常に表示', auto: '自動', active: '操作中だけ',
  line: '折れ線', bar: '棒', scatter: '散布図',
  none: 'なし', even: '偶数', odd: '奇数', rw: '読み書き', ro: '読み取りのみ', wo: '書き込みのみ',
  holding: '保持レジスタ', input: '入力レジスタ', coil: 'コイル', discrete: '入力ステータス',
  manual: '手動', startup: '起動時', interval: '周期', tag: 'タグの変化', screen_show: '画面を表示したとき', screen_hide: '画面を閉じたとき',
  on_click: 'クリック', on_press: '押したとき', on_release: '離したとき', on_long_press: '長押し', on_long_press_repeat: '長押し (繰り返し)',
  on_change: '値が変わったとき', on_ready: '入力確定',
  left: '左', right: '右', hor: '横', ver: '縦',
});
I18N.ACTIONS_JA = { set: '値を書き込む', toggle: 'タグのオン・オフを反転する', inc: '増やす', dec: '減らす', goto: '画面を切り替える', back: '前の画面に戻る', script: 'スクリプトを実行',
  call: '機能を呼び出す', restart: 'ランタイムを再起動', popup: 'ポップアップを開く', close: 'ポップアップを閉じる', language: '言語を切り替える',
  reload: '画面を読み込み直す', exit: 'ランタイムを終了', system: 'システム設定を開く', login: 'ログイン', logout: 'ログアウト', lua: 'Lua コードを実行' };
I18N.action = function (k) { return this.lang === 'ja' && this.ACTIONS_JA[k] ? this.ACTIONS_JA[k] + '  (' + k + ')' : k; };
Object.assign(I18N.TEXT_JA, {
  'Click to add to the selected panel (or the screen), or drag onto the canvas.': 'クリックすると選択中のパネル（または画面）に追加します。キャンバスへドラッグして置くこともできます。',
  'Too big for that panel: pasted into the one round it': 'パネルに入りきらないので、外側のパネルに貼り付けました', 'Too big for that panel: pasted on the screen': 'パネルに入りきらないので、画面に貼り付けました', 'Pasted into the panel "{0}"': 'パネル「{0}」の中に貼り付けました',
  'Click: 100 %': 'クリックで 100 %',
  'Recent projects': '最近使ったプロジェクト', 'No project was opened yet.': 'まだプロジェクトを開いていません。',
});

Object.assign(I18N.TEXT_JA, {
  'Keyboard shortcuts': 'キーボード操作', 'Keyboard shortcuts (F1)': 'キーボード操作の一覧 (F1)',
  'New / open / save (Ctrl+Shift+S: save as)': '新規 / 開く / 保存（Ctrl+Shift+S: 別名で保存）', 'Undo / redo': '元に戻す / やり直し',
  'Screen editor, tags, drivers, scripts, logs, users': '画面の編集、タグ、ドライバー、スクリプト、ログ、ユーザー',
  'Add a widget to the selection, or take it out': '部品を選択に追加 / 選択から外す', 'Select everything in the same panel': '同じパネル内の部品をすべて選択',
  'Copy / cut / paste widgets (also onto another screen)': '部品のコピー / 切り取り / 貼り付け（別の画面へも可）', 'Duplicate': '複製',
  'Move by 1 px (with Shift: 10 px); with a grid: to its next line (with Shift: 1 px)': '1 px 移動（Shift で 10 px）。グリッドがあるときは次の線まで（Shift で 1 px）', 'Move without snapping to other widgets, nor into a panel': 'ほかの部品に吸着させず、パネルにも出し入れせずに移動', 'Put the widget into the panel / take it out (it stays where it is seen)': '部品をパネルに入れる / 出す（見た目の位置はそのまま）',
  'Select the panel the widget is in (on the screen: none) / close a dialog': '部品が入っているパネルを選ぶ（画面の上の部品なら選択を外す）／ダイアログを閉じる', 'This list': 'この一覧',
});

// ---- screen tabs, context menu, tag uses
Object.assign(I18N.KEYS_JA, { visible: '表示', used: '使用箇所', lua: 'Lua コード', bind: '連動', data_log: '変数ロギング', alarms: 'アラーム', items: '項目', simulation: 'シミュレーション' });
Object.assign(I18N.TEXT_JA, {
  'Close the tab (the screen stays in the project)': 'タブを閉じる（画面はプロジェクトに残ります）', 'Open another screen in a tab': '別の画面をタブで開く',
  'Cut': '切り取り', 'Copy': 'コピー', 'Paste': '貼り付け', 'Bring to front': '最前面へ', 'Send to back': '最背面へ', 'Select all in this panel': 'このパネル内をすべて選択', 'Add point': '頂点の追加', 'Delete point': '頂点の削除', 'Ctrl+click': 'Ctrl+クリック',
  'drag to move the point; Ctrl + click: delete it': 'ドラッグで頂点を動かす。Ctrl+クリックで削除',
  'Polygon': '多角形', 'Line: click on the canvas to put the points': '線: キャンバスをクリックして点を置く',
  'Polygon: click on the canvas to put the corners': '多角形: キャンバスをクリックして角を置く',
  'Click to put the corners (Shift: straight or at 45 degrees); click the first one, double-click or Enter to end, Esc to stop': 'クリックで角を置きます（Shift で水平・垂直・45 度）。最初の角をクリックするか、ダブルクリックか Enter で終わり、Esc でやめます',
  'Click to put the points (Shift: straight or at 45 degrees); double-click or Enter to end, Esc to stop': 'クリックで点を置きます（Shift で水平・垂直・45 度）。ダブルクリックか Enter で終わり、Esc でやめます',
  'A polygon needs 3 corners': '多角形には角が 3 つ要ります', 'A line needs 2 points': '線には点が 2 つ要ります',
  'Show where this tag is used': 'このタグの使用箇所を表示', 'This tag is not used anywhere': 'このタグはどこでも使われていません',
  'Tag "{0}" is used in {1} place(s). Delete it anyway?': 'タグ「{0}」は {1} か所で使われています。削除しますか？',
  '{0} place(s) that use the tag were changed with it': 'このタグを使っている {0} か所も新しい名前に変更しました',
  'Tag "{0}" is used here ({1})': 'タグ「{0}」の使用箇所 ({1})',
  'Next / previous screen tab': '次 / 前の画面タブ', 'Drag on the background': '背景をドラッグ', 'Select the widgets inside the rectangle': '囲んだ部品を選択',
  'Right click': '右クリック', 'Menu: copy, paste, order …': 'メニュー（コピー、貼り付け、重なり順 …）',
  'No tags yet. Tags are the named values that widgets bind to and drivers read / write.': 'タグがまだありません。タグは名前の付いた値で、部品が連動し、ドライバーが読み書きします。',
});
I18N.PATTERNS_JA.push([/^duplicate tag names: (.*)$/, '重複しているタグ名: $1']);
I18N.PATTERNS_JA.push([/^(\d+) texts$/, '$1 個のテキスト'], [/^ (\d+) items$/, ' $1 項目'], [/^(\d+) items$/, '$1 項目']);
Object.assign(I18N.TEXT_JA, { 'Widgets': '部品', 'Level': 'レベル', 'Screen': '画面',
  'Recorded': '記録する', 'Not recorded': '記録しない',
  'Dates and numbers': '日付と数値の書式',
  'how a date is written on the screens: ymd 2026-11-28, dmy 28.11.2026, mdy 11/28/2026': '画面に出す日付の書き方: ymd 2026-11-28、dmy 28.11.2026、mdy 11/28/2026',
  'the decimal sign of numbers on the screens and of the number pad: 12.5 or 12,5': '画面の数値と数字キーボードの小数点: 12.5 か 12,5',
  'Only what an operator reads and types. Logs, CSV exports and the values of tags keep one form.': '変わるのは、作業者が読むものと打つものだけです。ログ、CSV、タグの値は今までの形のままです。',
  'Not used with {0} "{1}"': '{0}「{1}」では使いません', 'Ignored with {0} "{1}"': '{0}「{1}」では無視されます',
  'More': 'その他', 'Find and replace': '検索と置換', 'Screen JSON': '画面の JSON', 'Find a widget…': '部品を探す…',
  'This screen is empty': 'この画面はまだ空です',
  'Click a widget in the list at the left, or drag it here. "Ready-made buttons" already do something.': '左の一覧の部品をクリックするか、ここへドラッグして置きます。「よく使うボタン」は動作を設定済みです。' });

// ---- style copy, lock / hide, tag import, recovery
Object.assign(I18N.TEXT_JA, {
  'Copy style': 'スタイルをコピー', 'Paste style': 'スタイルを貼り付け', 'Style copied': 'スタイルをコピーしました',
  'Copy / paste the style (look) of a widget': '部品のスタイル（見た目）をコピー / 貼り付け',
  'Lock (cannot be clicked on the canvas)': 'ロック（キャンバスで選択も移動もできなくする）', 'Unlock': 'ロックを解除',
  'Hide on the canvas (designer only)': 'キャンバスで隠す（デザイナー上だけ）', 'Show on the canvas': 'キャンバスに表示する',
  'Show all / unlock all': 'すべて表示 / すべてロック解除', 'Locked on the canvas': 'キャンバスでロック中',
  'Hidden on the canvas (designer only)': 'キャンバスで非表示（デザイナー上だけ。装置では表示されます）',
  'Import / export …': '取り込み / 書き出し …', 'Tags: import / export': 'タグの取り込み / 書き出し', 'Import': '取り込む',
  'Duplicate with tag numbers + 1': 'タグの番号を + 1 して複製', 'Duplicated with the next tags; not in the project yet: {0}': '次の番号のタグで複製しました。まだプロジェクトにないタグ: {0}', 'Duplicated with the next tags': '次の番号のタグで複製しました',
  'One tag per line: name, type, init, min, max. Copy this into a spreadsheet, or paste lines from one here (commas or tabs) and press Import. A tag that already exists is updated; nothing is deleted.':
    '1 行に 1 タグ: 名前, 型, 初期値, 最小値, 最大値。これを表計算ソフトへコピーするか、表計算ソフトの行をここへ貼り付けて（カンマ区切りでもタブ区切りでも可）「取り込む」を押してください。すでにあるタグは更新され、削除されるタグはありません。',
  'Nothing was imported:': '取り込みませんでした:',
  '{0} tag(s) added, {1} updated': 'タグを {0} 個追加、{1} 個更新しました',
  'Changes that were not saved were found ({0}). Restore them?': '保存されていない変更が見つかりました（{0}）。復元しますか？',
});

// ---- recipes
Object.assign(I18N.KEYS_JA, { book: 'レシピブック', verify_ms: '書き込み後の確認 (ms)', items: '項目', row_height: '行の高さ' });
Object.assign(I18N.TEXT_JA, {
  'Recipes': 'レシピ', 'Recipe table': 'レシピ表', 'Recipe book': 'レシピブック', '+ Add recipe book': '+ レシピブックを追加', '+ Add recipe': '+ レシピを追加',
  'No recipe books yet.': 'レシピブックはまだありません。',
  'Recipes: sets of values written to the PLC in one go (Ctrl+7)': 'レシピ: まとめて PLC に書き込む値の組 (Ctrl+7)',
  'A recipe book is a list of tags (items) and named sets of values for them. On the device, the "Recipe table" widget shows a book: pick a recipe, compare it with the current values, write it to the PLC, save the current values as a recipe. Values are checked against the tags\' min / max before anything is written.':
    'レシピブックは、タグ（項目）の一覧と、それぞれの値の組（レシピ）に名前を付けたものです。装置では部品「レシピ表」で表示し、レシピを選んで現在値と比べ、PLC へ書き込み、現在値をレシピとして保存できます。書き込む前に、すべての値をタグの最小値と最大値で確かめます（1 つでも外れていれば何も書きません）。',
  'user level needed to write, save or delete recipes on the device (0 / empty = everybody)': '装置でレシピの書き込み、保存、削除に必要なレベル（0 / 空欄 = 誰でも）',
  'One step forward': '1 つ手前へ', 'One step back': '1 つ奥へ',
  'after a write: compare the tags with what was written after this many ms (0 = do not check)': '書き込んだあと、この時間 (ms) が経ったらタグの値と書いた値を比べる（0 = 比べない）',
  'the tags of this book, comma separated': 'このブックのタグ（カンマ区切り）',
  'One recipe per line: name, then one value per item. Copy this into a spreadsheet, or paste lines from one here (commas or tabs) and press Import: the recipes of the book are replaced. Cells that a spreadsheet would read as a formula get a leading apostrophe.':
    '1 行に 1 レシピ: 名前、続けて項目ごとの値。表計算ソフトへコピーするか、表計算ソフトの行をここへ貼り付けて（カンマ区切りでもタブ区切りでも可）「取り込む」を押すと、このブックのレシピが置き換わります。表計算ソフトが数式と読むセルには、先頭にアポストロフィを付けます。',
  '{0} recipe(s) imported': '{0} 個のレシピを取り込みました',
  'Screen editor, tags, drivers, scripts, logs, users, recipes': '画面の編集、タグ、ドライバー、スクリプト、ログ、ユーザー、レシピ',
  'recipes: a level is set, but user management is off (Users tab)': 'レシピ: 必要レベルが設定されていますが、ユーザー管理がオフです（ユーザー タブ）',
});
I18N.PATTERNS_JA.push(
  [/^Delete recipe book "(.*)"\?$/, 'レシピブック「$1」を削除しますか？'], [/^Recipes "(.*)": import \/ export$/, 'レシピ「$1」の取り込み / 書き出し'],
  [/^recipe table: no recipe book "(.*)"$/, 'レシピ表: レシピブック「$1」がありません'],
  [/^recipe "(.*)": (.*) = (.*) is outside (.*)$/, 'レシピ「$1」: $2 = $3 は範囲 $4 の外です'],
  [/^recipe "(.*)": (.*) is not a number$/, 'レシピ「$1」: $2 が数値ではありません'],
  [/^recipe book "(.*)": recipe "(.*)" is defined twice$/, 'レシピブック「$1」: レシピ「$2」が 2 回定義されています'],
  [/^recipe book "(.*)": a recipe name is 1 to 32 characters$/, 'レシピブック「$1」: レシピ名は 1〜32 文字です'],
  [/^recipe book "(.*)" is defined twice$/, 'レシピブック「$1」が 2 回定義されています'],
);
// ---- FINS driver
Object.assign(I18N.KEYS_JA, { dest_network: '相手先ネットワークアドレス', dest_node: '相手先ノードアドレス', dest_unit: '相手先号機アドレス', node: '自分のノードアドレス' });
Object.assign(I18N.TEXT_JA, {
  'OMRON FINS (FINS/TCP, FINS/UDP)': 'オムロン FINS (FINS/TCP、FINS/UDP)',
  '(system)': '（システム）', 'values are simulated': '値を模擬している', 's since the screen was touched': '画面に最後に触れてからの秒数',
  'OMRON FINS (FINS/TCP) (fins)': 'オムロン FINS (FINS/TCP) (fins)',
  'the FINS port of the CPU or of the Ethernet unit': 'CPU または Ethernet ユニットの FINS のポート番号',
  'FINS/TCP, or FINS/UDP (node addresses: the last byte of the IP addresses unless node / dest_node say them)': 'FINS/TCP か FINS/UDP（UDP のノードアドレスは、node / dest_node で決めなければ IP アドレスの最後のバイト）',
  'route: destination network address (0 = the local network)': '経路: 相手先ネットワークアドレス（0 = 自分のネットワーク）',
  'route: destination node address (0 = the PLC the connection goes to)': '経路: 相手先ノードアドレス（0 = 接続した PLC）',
  'route: destination unit address (0 = the CPU)': '経路: 相手先号機アドレス（0 = CPU ユニット）',
  'our own node address (0 = the PLC gives us one)': '自分のノードアドレス（0 = PLC が割り当てる）',
  'only these may be written, e.g. D0-D999, W0-W99 (empty = everything except the Auxiliary Area)': 'ここに書いた範囲だけ書き込める。例: D0-D999, W0-W99（空欄 = 特殊補助リレー以外すべて）',
  "also write the Auxiliary Area (A: the CPU's own flags and settings)": '特殊補助リレー（A: CPU 自身のフラグと設定）にも書き込む',
  'D100 / CIO10 / W0.00 / H5 / E0_100 / T1': 'D100 / CIO10 / W0.00 / H5 / E0_100 / T1',
});

// ---- S7 driver
Object.assign(I18N.KEYS_JA, { rack: 'ラック', slot: 'スロット' });
Object.assign(I18N.TEXT_JA, {
  'Siemens S7 (S7comm, PUT/GET)': 'シーメンス S7 (S7comm、PUT/GET)',
  'Siemens S7 (S7comm, PUT/GET) (s7)': 'シーメンス S7 (S7comm、PUT/GET) (s7)',
  'S7-1200 / 1500: permit "PUT/GET communication" in the protection settings of the CPU, and turn "Optimized block access" off for the DBs that are read':
    'S7-1200 / 1500 では、CPU の保護の設定で「PUT/GET 通信でのアクセスを許可」を有効にし、読み書きする DB の「最適化ブロックアクセス」を外してください',
  'ISO-on-TCP': 'ISO-on-TCP のポート番号',
  'the rack of the CPU': 'CPU のラック番号',
  'the slot of the CPU: 1 for S7-1200 / 1500, 2 for S7-300': 'CPU のスロット番号: S7-1200 / 1500 は 1、S7-300 は 2',
  'only these bytes may be written, e.g. DB1.DBB0-DB1.DBB99, MB0-MB19, DB5 (a whole DB) (empty = everything except the inputs)':
    'ここに書いたバイトの範囲だけ書き込める。例: DB1.DBB0-DB1.DBB99, MB0-MB19, DB5（DB 全体）（空欄 = 入力以外すべて）',
  'also write the inputs (I: the CPU overwrites them with what the modules read)': '入力（I: CPU がモジュールから読んだ値で上書きする領域）にも書き込む',
  'DB1.DBX0.0 / DB1.DBW4 / DB1.DBD6 / MW10 / I0.0 / QB0': 'DB1.DBX0.0 / DB1.DBW4 / DB1.DBD6 / MW10 / I0.0 / QB0',
});

// ---- EtherNet/IP driver
Object.assign(I18N.KEYS_JA, { path: 'パス' });           // (also the file of the log database: a word for both)
Object.assign(I18N.TEXT_JA, {
  'EtherNet/IP (Logix, Omron NJ / NX: tags by name)': 'EtherNet/IP（Logix、オムロン NJ / NX: タグ名で読み書き）',
  'EtherNet/IP (Logix, Omron NJ / NX: tags by name) (enip)': 'EtherNet/IP（Logix、オムロン NJ / NX: タグ名で読み書き）(enip)',
  'the controller, or the Ethernet module in its rack. Logix: the tags need External Access Read/Write; Omron NJ / NX: the variables must be published to the network':
    'コントローラー、またはそのラックの Ethernet モジュール。Logix ではタグの External Access を Read/Write に、オムロン NJ / NX では変数をネットワーク公開にしてください',
  'EtherNet/IP': 'EtherNet/IP のポート番号',
  'the route to the CPU: 1,0 = the backplane, slot 0 (ControlLogix; the default when empty). none = no route: CompactLogix 5380, Micro800, Omron NJ / NX':
    'CPU までのルート: 1,0 = バックプレーンのスロット 0（ControlLogix。空欄のときの既定）。none = ルートなし: CompactLogix 5380、Micro800、オムロン NJ / NX',
  'only these tags (and what is in them) may be written, e.g. Setpoint, Recipe, HMI_* (empty = every tag of the map)':
    'ここに書いたタグ（とその中のメンバーや要素）だけ書き込める。例: Setpoint, Recipe, HMI_*（空欄 = 表のタグすべて）',
  'Tank_Level / Program:Main.Count / Line.Speed / Values[3] / Flags.5': 'Tank_Level / Program:Main.Count / Line.Speed / Values[3] / Flags.5',
});
I18N.PATTERNS_JA.push([/^(.*): "(.*)" is not a tag name$/, '$1: 「$2」はタグ名の書き方ではありません']);

// ---- SLMP driver
Object.assign(I18N.KEYS_JA, { frame: 'フレーム', network: 'ネットワーク番号', pc: 'PC 番号', io: '要求先ユニット I/O 番号', station: '要求先局番',
  write_ranges: '書き込みを許す範囲', allow_system_write: 'システム領域にも書き込む', length: '文字数' });
Object.assign(I18N.TEXT_JA, {
  'Mitsubishi SLMP / MC protocol (MELSEC)': '三菱電機 SLMP / MC プロトコル (MELSEC)',
  'Mitsubishi SLMP / MC protocol (MELSEC) (slmp)': '三菱電機 SLMP / MC プロトコル (MELSEC) (slmp)',
  'Device map': 'デバイスの割り付け',
  'the SLMP port of the CPU or of the Ethernet unit (Karakuri: 5007)': 'CPU または Ethernet ユニットの SLMP のポート番号（Karakuri は 5007）',
  'how the PLC is reached: TCP, or UDP (set the same in the PLC\'s settings of the SLMP port)': 'PLC とのつなぎ方: TCP か UDP（PLC の SLMP のポートの設定と同じにする）',
  
  'route: network number (0 = the station itself)': '経路: ネットワーク番号（0 = 接続した局そのもの）',
  'route: PC number': '経路: PC 番号',
  'route: request destination module I/O number (1023 = 0x3FF, the CPU)': '経路: 要求先ユニット I/O 番号（1023 = 0x3FF、CPU）',
  'route: request destination station number': '経路: 要求先局番',
  'only these may be written, e.g. D0-D999, M0-M99 (empty = everything except SM / SD)': 'ここに書いた範囲だけ書き込める。例: D0-D999, M0-M99（空欄 = SM / SD 以外すべて）',
  'only these may be written, e.g. holding:100-199, coil:0-15 (empty = every coil and holding register of the map)': 'ここに書いた範囲だけ書き込める。例: holding:100-199, coil:0-15（空欄 = 割り付けにあるコイルと保持レジスタのすべて）',
  "also write SM / SD (the CPU's own relays and registers)": 'SM / SD（CPU 自身の特殊リレーと特殊レジスタ）にも書き込む',
  // (review 5 FR10: the word order as a setting of the driver, and a column of the Modbus map)
  'not used (it never was): the values the project reads are the ones it always read. Remove it - that changes nothing': '使われていません（これまでも使われていませんでした）。プロジェクトが読む値はこれまでと同じです。削除してください - 何も変わりません',
  'Swap the word order': 'ワード順を入れ替える',
  'Only if the 32-bit values of this driver have been wrong all along. After the next deploy every 32-bit row of its map without its own swap_words is read and written with the other word order: a value that reads right now (for example 100000) is then shown, and written to the PLC, as another number. Swap the word order of "{0}"?': 'このドライバーの 32 ビット値がこれまでずっと間違っていた場合だけ使ってください。次の転送から、割り付けの 32 ビットの行（自分の swap_words がないもの）はすべて逆のワード順で読み書きされます。いま正しく読めている値（たとえば 100000）は別の数として表示され、その数が PLC に書かれます。"{0}" のワード順を入れ替えますか?',
  'Use as {0}': '{0} として使う',
  'Sets "{0}" and takes "{1}" out: every 32-bit row of the map without its own swap_words is read and written the other way round from then on':
    '"{0}" を設定して "{1}" を削除します。以後、行ごとの swap_words を持たない 32 ビットの行はすべて逆のワード順で読み書きされます',
  'Takes the setting out: nothing changes on the device': '設定を削除します。機器側の動作は変わりません',
  'the device sends the LOW word of a 32-bit value (int32 / uint32 / float) first: every such row of the map is read and written that way (a row may say its own swap_words in project.json)':
    '機器が 32 ビットの値（int32 / uint32 / float）の下位ワードを先に送る場合にオン。割り付けのすべての行をその順で読み書きします（行ごとの swap_words は project.json に書けます）',
  'the device sends the HIGH word of a 32-bit value (int32 / uint32 / float) first: every such row of the map is read and written that way (a row may say its own swap_words in project.json)':
    '機器が 32 ビットの値（int32 / uint32 / float）の上位ワードを先に送る場合にオン。割り付けのすべての行をその順で読み書きします（行ごとの swap_words は project.json に書けます）',
  'the low word of this 32-bit value comes first (also when the driver does not say so)': 'この 32 ビットの値は下位ワードが先（ドライバーの設定がオフでも）',
  'D100 / M0 / X1F / D10.3': 'D100 / M0 / X1F / D10.3',
});
I18N.PATTERNS_JA.push([/^(.*): "(.*)" is not a device address$/, '$1: 「$2」はデバイスの書き方ではありません'], [/^(.*): no host is set$/, '$1: ホストが設定されていません']);
// ---- OPC UA client driver
Object.assign(I18N.KEYS_JA, { endpoint: 'エンドポイント', security: 'セキュリティ', policy: 'セキュリティポリシー', server_cert: 'サーバー証明書',
  application_uri: 'アプリケーション URI', publish_ms: '更新の間隔 (ms)', node: 'ノード' });
Object.assign(I18N.VALUES_JA, { sign_encrypt: '署名と暗号化', sign: '署名のみ' });
// conditions (bind, alarms): the sign and the words; the key stays in parentheses
// (the alarms' severities and conditions, a slider's write_on: shown in English in the Japanese designer)
Object.assign(I18N.VALUES_JA, { warning: '警告', critical: '重大', info: '情報', true: 'オン（0 以外）', false: 'オフ（0）', release: '指を離したとき', change: '変化したとき' });
Object.assign(I18N.VALUES_JA, { eq: '＝ 等しい', ne: '≠ 等しくない', gt: '＞ より大きい', lt: '＜ より小さい', ge: '≧ 以上', le: '≦ 以下' });
Object.assign(I18N.TEXT_JA, { '(truthy)': '(オンのとき)' });
Object.assign(I18N.TEXT_JA, {
  'OPC UA client': 'OPC UA クライアント',
  'sign_encrypt (default)': '署名と暗号化（既定）',
  'OPC UA client (opcua_client)': 'OPC UA クライアント (opcua_client)',
  'Nodes': 'ノード',
  'opc.tcp://host:4840 of the server': 'サーバーの opc.tcp://ホスト:4840',
  'none: values can be read and changed on the network': 'none: 値がネットワーク上で読めて、書き換えられます',
  '(the best both have)': '（両方が使える最も強いもの）',
  'e.g. Basic256Sha256, Aes128_Sha256_RsaOaep': '例: Basic256Sha256, Aes128_Sha256_RsaOaep',
  "the server's certificate (DER / PEM) to trust, relative to project.json; more can be put in pki/trusted/ on the device": '信頼するサーバーの証明書（DER / PEM、project.json からの相対パス）。装置の pki/trusted/ にも置けます',
  "check the server's certificate. Without it anybody on the way can pretend to be the server": 'サーバーの証明書を確認する。切ると途中の誰でもサーバーになりすませます',
  "this client's certificate (DER). Empty: the device makes one at the first start (pki/own/opcua_client.der); the server has to trust it": 'このクライアントの証明書（DER）。空欄なら装置が初回に作ります（pki/own/opcua_client.der）。サーバー側で信頼させてください',
  'must be the URI in the client certificate': 'クライアント証明書の URI と同じにする',
  'how often the server sends changes': 'サーバーが変化を送る間隔',
  'connect': '接続の時間制限',
  'ns=2;s=Temp / nsu=urn:...;i=5': 'ns=2;s=Temp / nsu=urn:...;i=5',
});
I18N.PATTERNS_JA.push(
  [/^(.*): the endpoint is not opc.tcp:\/\/host:port$/, '$1: エンドポイントが opc.tcp://ホスト:ポート の形ではありません'],
  [/^(.*): no security: values can be read and changed on the network$/, '$1: セキュリティなし: 値がネットワーク上で読めて、書き換えられます'],
  [/^(.*): the server's certificate is not checked \(verify off\)$/, '$1: サーバーの証明書を確認していません（verify がオフ）'],
  [/^(.*): no server certificate to trust \(server_cert\); put one in pki\/trusted\/ on the device, or it does not connect$/, '$1: 信頼するサーバー証明書（server_cert）がありません。装置の pki/trusted/ に置かないと接続しません'],
  [/^(.*): cert_file and key_file go together$/, '$1: cert_file と key_file は両方とも指定します'],
);
// ---- MQTT driver
Object.assign(I18N.KEYS_JA, { tls: 'TLS（暗号化）', verify: '証明書を確認', ca_file: 'CA 証明書', cert_file: 'クライアント証明書', key_file: '秘密鍵',
  client_id: 'クライアント ID', topic_prefix: 'トピックの前置き', status_topic: '状態トピック', payload: '送る形式', qos: 'QoS', retain: '保持 (retain)',
  keepalive_s: 'キープアライブ (秒)', reconnect_ms: '再接続の待ち (ms)', topic: 'トピック', publish: '送信', subscribe: '受信',
  accept_retained: '保持メッセージも受ける', allow_insecure_write: 'セキュリティなしでも書き込みを許す' });
Object.assign(I18N.VALUES_JA, { change: '変化したとき' });
Object.assign(I18N.TEXT_JA, {
  'MQTT client': 'MQTT クライアント',
  'MQTT client (mqtt)': 'MQTT クライアント (mqtt)',
  'Publish (tag values to the broker)': '送信（タグの値をブローカーへ）',
  'Publish (tag values to the broker; a JSON message of several tags: a row with "fields", edit it in raw JSON)': '送信（タグの値をブローカーへ。複数のタグを 1 つの JSON にするなら "fields" の行: raw JSON で編集）',
  'Subscribe (commands: only these tags can be written)': '受信（指令: ここにあるタグだけ書き込まれる）',
  'Subscribe (commands: only these tags can be written; fields of a JSON message: a row with "fields", in raw JSON)': '受信（指令: ここにあるタグだけ書き込まれる）。JSON メッセージの中の値なら "fields" の行: raw JSON で編集',
  'the broker': 'ブローカー',
  'the port of the broker': 'ブローカーのポート番号',
  'encrypted (TLS 1.2 / 1.3). Without it user name, password and values can be read on the network': '暗号化する（TLS 1.2 / 1.3）。切るとユーザー名、パスワード、値がネットワーク上で読めます',
  "check the broker's certificate and host name. Without it anybody on the way can pretend to be the broker": 'ブローカーの証明書とホスト名を確認する。切ると途中の誰でもブローカーになりすませます',
  "the CA certificate of the broker (PEM), relative to project.json. On Linux the system's CAs when empty": 'ブローカーの CA 証明書（PEM、project.json からの相対パス）。Linux では空欄ならシステムの CA',
  'client certificate (PEM), if the broker wants one': 'クライアント証明書（PEM）。ブローカーが求める場合',
  'its private key (PEM)': 'その秘密鍵（PEM）',
  'unique per device': '装置ごとに別の値',
  'put before every topic, e.g. plant/line1/pump1/': 'すべてのトピックの前に付く。例: plant/line1/pump1/',
  '"online" (retained) while connected, "offline" as the last will': '接続中は "online"（保持）、切れたら遺言 (last will) で "offline"',
  'value: 21.5 / json: {"v": 21.5, "ts": ms}': 'value: 21.5 / json: {"v": 21.5, "ts": ミリ秒}',
  'what the published tags use when their row does not say': '送信するタグの行に書いていないときの値',
  'connect / handshake': '接続とハンドシェイクの時間制限',
  'first wait before connecting again; doubles up to 30 s': '再接続までの最初の待ち。30 秒まで倍に延びる',
  'first wait before connecting again; doubles up to 30 s, back to this once the broker answered the SUBSCRIBE': '再接続までの最初の待ち。30 秒まで倍に延び、ブローカーが SUBSCRIBE に答えるとこの値へ戻る',
  '(the tag name)': '（タグ名）',
});
I18N.PATTERNS_JA.push(
  [/^(.*): no TLS: user name, password and values can be read on the network$/, '$1: TLS なし: ユーザー名、パスワード、値がネットワーク上で読めます'],
  [/^(.*): the broker's certificate is not checked \(verify off\)$/, '$1: ブローカーの証明書を確認していません（verify がオフ）'],
  [/^(.*): the password is in project.json; better enter it on the device \(System > Driver\)$/, '$1: パスワードが project.json にあります。装置で入力してください（システム > ドライバー）'],
  [/^(.*): "(.*)": wildcards \(\+ #\) are not allowed$/, '$1: 「$2」: ワイルドカード（+ #）は使えません'],
);
// ---- alarm widgets
Object.assign(I18N.KEYS_JA, { rows: '行数', row_height: '行の高さ', columns: '表示する列', ack_on_tap: 'タップで確認', severity: '重要度', days: '期間 (日)',
  blink: '点滅', ack: '確認が必要', ack_level: '確認に必要なレベル', labels: '表示文字',
  shelve_on_hold: '長押しでシェルビング', shelve_level: 'シェルビングに必要なレベル', shelve_minutes: 'シェルビングの時間 (分)', shelve_reasons: 'シェルビングの理由',
  shelvable: 'シェルビング可', suppress_tag: '抑制のタグ', suppress_condition: '抑制の条件', suppress_value: '抑制の値',
  kpis: 'アラーム管理の成績',
  flood_count: '大量発生とみなす件数', flood_minutes: '大量発生を数える時間 (分)', first_out: 'ファーストアウトのグループ' });
Object.assign(I18N.TEXT_JA, {
  'the numbers of alarm management above the list - a day, the most in 10 min, in a flood, chattering, standing - each with its target, red when over': '一覧の上に、アラーム管理の数字（1 日の件数、10 分の最大、大量発生、ばたつき、出っぱなし）を目安と並べて出します。目安を超えると赤くなります',
  'this many alarms within flood_minutes is an alarm flood (0 = off)': '大量発生を数える時間のうちにこの件数のアラームが出たら、大量発生とみなします（0 = 見ない）',
  'the window of flood_count, in minutes': '大量発生の件数を数える時間（分）',
  'Alarm flood: when flood_count alarms or more come within flood_minutes, the lists show the most severe and the oldest first under a red line, and mail is sent once for the flood instead of for every alarm (tag sys.alarm.flood). first_out: a group name - of the alarms of a group, the first one raised is marked "1ST" (the cause; the others followed it).': '大量発生: 決めた時間のうちに決めた件数以上のアラームが出ると、一覧は赤い行の下に、重い順に、同じ重さなら古い順に並びます。メールはアラームごとではなく、大量発生として 1 通だけ送ります（タグ sys.alarm.flood）。ファーストアウト: グループの名前。同じグループのアラームのうち、最初に出たものに「1ST」の印が付きます（原因。ほかはそのあとに出たもの）。',
  'holding a row offers to shelve the alarm': '行を長押しすると、そのアラームのシェルビングを選べます',
  'user level needed to shelve an alarm (empty = as ack_level)': 'アラームをシェルビングするのに必要なレベル（空 = 確認に必要なレベルと同じ）',
  'the times an operator can shelve an alarm for, in minutes (1 to 1440)': '作業者が選べるシェルビングの時間（分。1〜1440）',
  'reasons to choose from when shelving (empty = no reason asked)': 'シェルビングのときに選ぶ理由（空 = 理由を聞かない）',
  'Suppression: while suppress_tag meets suppress_condition (with suppress_value; e.g. the machine is stopped), the alarm is not raised - only recorded as "suppressed". Shelving: an operator holds a row of the alarm list to keep an alarm away for a time; it comes back by itself (shelvable: off forbids it). Tag sys.alarm.shelved; action call "alarm.shelve".': '抑制: 抑制のタグが抑制の条件を満たす間（抑制の値と比べる。例: 装置の停止中）、アラームは出ません。記録には「suppressed」として残ります。シェルビング: 作業者がアラーム一覧の行を長押しすると、選んだ時間だけアラームを出さないようにでき、時間が来たら自動で戻ります（シェルビング可をオフにすると禁止）。タグ sys.alarm.shelved、動作 call "alarm.shelve"。',
});
Object.assign(I18N.VALUES_JA, { current: '発生中のアラーム', history: '履歴' });
Object.assign(I18N.TEXT_JA, {
  'Alarm list': 'アラーム一覧', 'Alarm banner': 'アラームバナー', 'Connection status': '通信の状態',
  'user level needed to acknowledge an alarm on the device (0 / empty = everybody; needs user management)': '装置でアラームを確認 (ACK) するのに必要なユーザーレベル（0 / 空欄 = 誰でも。ユーザー管理が必要）',
  'ack: the alarm stays in the alarm list until it is acknowledged (default). Show alarms on the screens with the "Alarm list" and "Alarm banner" widgets; tags sys.alarm.active, sys.alarm.unacked, sys.alarm.latest; actions call "alarm.ack" / "alarm.ack_all".':
    '確認が必要（既定）: 確認 (ACK) されるまでアラーム一覧に残ります。画面には部品「アラーム一覧」「アラームバナー」で表示します。タグ sys.alarm.active（発生中の数）、sys.alarm.unacked（未確認の数）、sys.alarm.latest（最新のメッセージ）や、動作 call "alarm.ack" / "alarm.ack_all" も使えます。',
  'alarms: ack_level is set, but user management is off (Users tab)': 'アラーム: 確認に必要なレベルが設定されていますが、ユーザー管理がオフです（ユーザー タブ）',
});

// ---- trend
Object.assign(I18N.KEYS_JA, { group: 'ロギンググループ', range_s: '表示する期間 (秒)', buckets: '横の点数', refresh_ms: '更新周期 (ms)', legend: '凡例を出す', limits: '上限と下限の線', order: '並び順', equipment: '設備' });
Object.assign(I18N.TEXT_JA, { 'Trend': 'トレンド', 'Bar chart': '棒グラフ' });
Object.assign(I18N.KEYS_JA, { bucket_s: '1 本の秒数', start: '始まり', target: '目標', target_color: '目標の線の色', show_values: '数値を出す', label: '表示名', 'label (time)': '時刻の書式' });
Object.assign(I18N.TEXT_JA, { 'Log view': 'ログ表示', 'Meter': 'メーター', 'Date and time input': '日付と時刻の入力', 'Table': '表' });
Object.assign(I18N.KEYS_JA, { header: '見出しの行を出す' });
Object.assign(I18N.TEXT_JA, { 'XY chart': 'XY グラフ', 'Alarm summary': 'アラーム集計', 'the texts of the widget': '部品の中の文字' });
Object.assign(I18N.KEYS_JA, { sort: '並べ方', bars: '棒を出す' });
Object.assign(I18N.KEYS_JA, { schedules: 'スケジュール', at: '時刻', weekdays: '曜日', do: '動作' });
Object.assign(I18N.KEYS_JA, { uploads: 'ログの送信', upload_url: '送り先 (URL)', upload_logs: '送るログ', method: '方式' });
Object.assign(I18N.TEXT_JA, { 'Uploads': 'ログの送信', 'the logs as CSV files, sent to a server': 'ログを CSV ファイルにしてサーバーへ送る',
  'https://server/dir/ (PUT of each file), or a URL to POST to; http:// and ftp://server/dir/ are not secured': 'https://サーバー/フォルダー/（ファイルごとに PUT）、または POST 先の URL。http:// と ftp://サーバー/フォルダー/ は暗号化されません',
  'put: each file is stored under the URL + its name. post: the file is sent to the URL as it is': 'put: URL + ファイル名に保存する。post: URL にそのまま送る',
  'what is sent: data:<group>, alarms, operation, system': '送るもの: data:<グループ名>、alarms、operation、system',
  'the user name for the server (empty: no login). The password is set on the device: System > Upload': 'サーバーのユーザー名（空ならログインしない）。パスワードは装置の System > Upload で設定します',
  'off: kept, not sent': 'オフ: 残すが送らない',
  'Nothing is sent by itself: a schedule (every night) or a button sends it - the button above adds the schedule. Each log is written to a CSV file and sent; a file that could not be sent is kept and tried again, also after a restart. The password belongs on the device (System > Upload), not into the project file.':
    'アップロードは自動では送られません。スケジュール（毎晩など）かボタンで送ります。上のボタンでスケジュールを足せます。ログはそれぞれ CSV ファイルにして送ります。送れなかったファイルは残しておき、再起動のあとも含めて送り直します。パスワードはプロジェクトのファイルではなく、装置（システム設定「アップロード」）で設定します。', mail_host: 'メールサーバー', mail_from: '差出人', mail_to: '宛先', security: '暗号化', ca_file: 'CA 証明書のファイル' });
Object.assign(I18N.TEXT_JA, { 'Mail': 'メール', 'alarms are sent by e-mail': 'アラームをメールで知らせる', 'the mail server (SMTP)': 'メールサーバー（SMTP）',
  'starttls: secured before anything is sent (port 587). tls: TLS from the first byte (port 465). none: nothing is secured - a relay of your own only': 'starttls: 何かを送る前に暗号化する（ポート 587）。tls: 最初から TLS（ポート 465）。none: 暗号化しない（自社内の中継サーバーだけ）',
  'empty: 587 (starttls), 465 (tls), 25 (none)': '空なら 587（starttls）、465（tls）、25（none）', 'the address of the sender': '差出人のアドレス',
  'the recipients, separated by commas. Can be changed on the device: System > Mail': '宛先（コンマ区切り）。装置の System > Mail で変えられます',
  'the user name for the mail server (empty: no login). The password is not kept in the project: set it on the device, System > Mail': 'メールサーバーのユーザー名（空ならログインしない）。パスワードはプロジェクトには入れず、装置の System > Mail で設定します',
  'A new alarm is sent as a mail to the recipients. A mail that cannot be delivered waits and is tried again; the screen never waits for the mail server. The password belongs on the device (System > Mail), not into the project file. A button can send a mail: { "action": "call", "fn": "mail.send", "arg": "Subject\\nText with {tag}" }.':
    '新しいアラームを宛先にメールで送ります。届けられなかったメールは待ち行列に残り、送り直します。画面がメールサーバーを待つことはありません。パスワードはプロジェクトのファイルではなく、装置（System > Mail）で設定してください。ボタンからも送れます: { "action": "call", "fn": "mail.send", "arg": "件名\\n本文 {タグ名}" }。' });
Object.assign(I18N.KEYS_JA, { template: 'テンプレート', template_args: 'テンプレートに渡す文字' });
Object.assign(I18N.TEXT_JA, { '(none)': '(なし)', '(no template)': '(テンプレートなし)', 'The new screen is built on this one (its header, its navigation)': '新しい画面を、この画面（ヘッダーやナビゲーション）の上に作る',
  'this screen is built on another one: the widgets of that screen (a header, a navigation) come first, the widgets of this screen on top. Change the template and every screen that uses it follows':
    'この画面を別の画面の上に作ります。その画面の部品（ヘッダー、ナビゲーション）が先に置かれ、この画面の部品がその上に載ります。テンプレートを直すと、使っている画面すべてに反映されます',
  'what this screen puts where the template has ${name} in a text (a title ...). ${screen} is the name of the screen': 'テンプレートの文字の ${名前} の所に、この画面が入れる文字（題名など）。${screen} は画面の名前になります' });
Object.assign(I18N.TEXT_JA, { 'Library': 'ライブラリ', '+ Keep selection': '+ 選択を登録', 'Import / export': '取込 / 書出',
  'Add this part to the selected panel (or the screen)': 'この部品を、選択中のパネル（または画面）に追加', 'Keep the selected widgets as a part, for this and any other project': '選択中の部品を登録する（このプロジェクトでも、ほかのプロジェクトでも使えます）',
  'The library as text: to pass it on, or to take the parts of another library': 'ライブラリを文字として取り出す（人に渡す、ほかのライブラリの部品を取り込む）',
  'No parts yet. Select widgets on the screen and press the button below to keep them for later.': 'まだ部品がありません。画面で部品を選んで、下のボタンで登録すると、あとで使い回せます。',
  'Select the widgets to keep first.': '登録する部品を先に選んでください。', 'Name of the part': '部品の名前', 'This cannot be kept as a part.': 'この選択は部品として登録できません。',
  'The library has a part "{0}". Replace it?': 'ライブラリに「{0}」があります。置き換えますか？', 'The library is full.': 'ライブラリがいっぱいです。',
  'Part "{0}" kept in the library ({1} widget(s))': '「{0}」をライブラリに登録しました（部品 {1} 個）', '{0} widget(s) added from "{1}"': '「{1}」から部品を {0} 個追加しました',
  'Remove the part "{0}" from the library?': '「{0}」をライブラリから削除しますか？', 'Library: import / export': 'ライブラリ: 取り込み / 書き出し',
  'The library as text. Copy it into a file to pass it on; paste the text of a library here and press Import to add its parts (a part with the same name is replaced). It is read as data only.':
    'ライブラリの内容です。人に渡すときは、これをファイルにコピーしてください。受け取ったライブラリの文字をここに貼って「取り込み」を押すと、部品が加わります（同じ名前の部品は置き換え）。データとして読むだけで、実行されるものは入りません。',
  '{0} part(s) added, {1} replaced': '部品を {0} 個追加、{1} 個置き換えました', '{0} part(s) added, {1} replaced. Not everything was taken:': '部品を {0} 個追加、{1} 個置き換えました。取り込まなかったものがあります:' });
Object.assign(I18N.TEXT_JA, { 'Replace': '置換', 'Find and replace tag names and texts, on this screen or in the whole project': 'タグ名と文字を、この画面またはプロジェクト全体で置換する',
  'Find and replace': '検索と置換', 'Tag names': 'タグ名', 'Words shown': '文字', 'This screen': 'この画面', 'All screens': 'すべての画面', 'The whole project': 'プロジェクト全体',
  'Find': '検索する文字', 'Replace with': '置き換える文字', 'Only the whole name / text': '全体が一致するものだけ', 'Match case': '大文字と小文字を区別する',
  'Make the tags the new names need (copies of the old ones)': '新しい名前のタグがなければ作る（元のタグの型と上下限をコピー）', 'Rename in the tag list too': 'タグ一覧の名前も変える',
  'Type what to find. The places that will change are listed here first.': '検索する文字を入れると、変わる所の一覧がここに出ます。', '{0} place(s) will change': '{0} か所が変わります', '... and {0} more': '… ほか {0} か所',
  'Nothing to replace.': '置換する所がありません。', '{0} place(s) changed': '{0} か所を変えました', '{0} tag(s) made': 'タグを {0} 個作りました', '{0} left as they were': '{0} か所はそのままです',
  'Replaced - but there are {0} new problem(s)': '置換しましたが、問題が {0} 件増えました', 'Undo the replacement': '置換を取り消す', 'Keep the replacement': 'このままにする', 'Undone.': '取り消しました。',
  'duplicate': '複製', 'A copy of the screen was made. "Replace" changes its tags.': '画面を複製しました。タグは「置換」で変えられます。',
  'Convert to another size…': '別の大きさに変換…', 'Scale every screen for a display of another size': 'すべての画面を、別の大きさの表示器に合わせて拡大縮小する',
  'Convert the project to another display size (now {0} \u00d7 {1})': 'プロジェクトを別の表示サイズに変換（今は {0} × {1}）', 'Convert': '変換',
  'Every screen is scaled: positions, sizes, spacings; fonts become the nearest size there is. Sizes in % stay. Look at the screens afterwards - texts may need another font. One step that can be undone.':
    'すべての画面の位置、大きさ、余白を拡大縮小し、フォントはいちばん近い大きさにします。% の指定はそのままです。変換のあと、文字が収まっているか画面を見てください。元に戻す（Ctrl+Z）1 回で戻せます。',
  'Give another size (64 to 8192).': '今と違う大きさ（64〜8192）を入れてください。', '{0} screen(s) converted': '{0} 画面を変換しました' });
Object.assign(I18N.KEYS_JA, { transfers: 'データ転送', transfer_from: '転送元', tag_from: '元のタグ (from)', transfer_to: '転送先', trigger: 'きっかけ', every_ms: '周期 (ms)', out_of_range: '範囲外の値', transfer_when: '条件' });
Object.assign(I18N.TEXT_JA, { 'Transfers': 'データ転送', '(on change)': '(変化したとき)', '(not written)': '(書かない)', 'values copied from one tag to another': 'タグの値を別のタグに写す',
  'the tag the value is taken from': '値を取るタグ', 'the tag the value is written to': '値を書くタグ',
  'Vertical bar': '縦バー', 'Numeric input': '数値入力',
  'on change: when the source changes. cyclic: also every period (sets the destination right again when it was changed elsewhere)': '変化したとき: 転送元が変わったとき。cyclic: 周期ごとにも書く（転送先がほかで書き換えられても元に戻す）',
  'cyclic: the period in ms': 'cyclic のときの周期 ms', 'the value is multiplied by this': '値にこれを掛ける', '... and this is added': '…さらにこれを足す',
  'a value outside the limits of the destination tag: not written, or the nearest limit is written (clamp)': '転送先のタグの上下限を外れた値: 書かない、または近いほうの限界値を書く（clamp）',
  'only while this holds (optional): "run" or { "tag": "mode", "eq": 2 }': 'この条件が成り立つ間だけ転送する（省略可）: "run" または { "tag": "mode", "eq": 2 }',
  'A transfer copies the value of one tag to another: from one PLC to another, or to a higher system. Nothing is written while the driver of either tag has no connection; after the connection is back the transfer waits until the values were read again and goes on with the newest value. A value that is not a number or outside the limits of the destination tag is not written. Transfers that form a ring are not run. On the device: System > Transfers shows what runs and what waits, and why.':
    '転送は、あるタグの値を別のタグに写します（PLC から別の PLC へ、上位のシステムへ）。どちらかのドライバーが切断されている間は書きません。再接続のあとは、値を読み直してから最新の値で再開します。数値でない値、転送先のタグの上下限を外れた値は書きません。輪になった転送は実行しません。装置では System > Transfers で、動いているものと待っているもの、待っている理由を見られます。' });
Object.assign(I18N.KEYS_JA, { sound: '音を使う', output: '出力先', volume: '音量', touch: 'タッチ音', alarm_sound: 'アラーム音', alarm_every_s: 'アラーム音の間隔 (秒)', gpio: 'ブザーの GPIO', gpio_active_low: 'Low で鳴る', device: 'ALSA デバイス' });
Object.assign(I18N.TEXT_JA, { 'Sound': '音', '(auto)': '(自動)', 'a sound for a touch and for a new alarm': 'タッチしたときと、新しいアラームのときに音を出す',
  'audio: the sound device (Windows, ALSA). gpio: a buzzer on a GPIO line (Raspberry Pi). auto: gpio when a line is given, else audio': 'audio: 音声デバイス（Windows、ALSA）。gpio: GPIO につないだブザー（Raspberry Pi）。自動: GPIO の番号があれば gpio、なければ audio',
  'a buzzer has no volume. Can be changed on the device: System > Sound': 'ブザーに音量はありません。装置の System > Sound で変えられます',
  'the sound of a touch: click, beep, alarm, a WAV file of the project (assets/tap.wav), or off': 'タッチ音: click、beep、alarm、プロジェクトの WAV ファイル（assets/tap.wav）、または off',
  'the sound of a new alarm: click, beep, alarm, a WAV file of the project, or off': '新しいアラームの音: click、beep、alarm、プロジェクトの WAV ファイル、または off',
  'the alarm sound starts again every N seconds until the alarms are acknowledged (0 = once)': 'アラームが確認されるまで、N 秒ごとに鳴らし直す（0 = 1 回だけ）',
  'the GPIO line of the buzzer (Raspberry Pi: the GPIO number, e.g. 18)': 'ブザーをつないだ GPIO（Raspberry Pi: GPIO 番号。例 18）', 'the buzzer sounds while the line is low': 'Low のときに鳴るブザー',
  'Linux: the ALSA device (default, plughw:1,0 ...)': 'Linux: ALSA のデバイス（default、plughw:1,0 など）',
  'A sound file is a WAV (PCM, 8 or 16 bit) inside the project folder. Tags: sys.sound.mute, sys.sound.volume, sys.sound.alarm (1 while the alarm sound is on; a button that writes 0 silences it until the next alarm). A button can play a sound: { "action": "call", "fn": "sound.play", "arg": "beep" }. A device without a sound output stays silent and works as before.':
    '音のファイルは、プロジェクトのフォルダーの中の WAV（PCM、8 / 16 ビット）です。タグ: sys.sound.mute、sys.sound.volume、sys.sound.alarm（アラーム音が鳴っている間 1。0 を書くボタンで、次のアラームまで止まります）。ボタンから鳴らす: { "action": "call", "fn": "sound.play", "arg": "beep" }。音の出口がない装置では鳴らないだけで、ほかは今までどおり動きます。' });
Object.assign(I18N.TEXT_JA, { 'Schedules': 'スケジュール', 'actions that run by the clock': '時刻で実行する動作', 'HH:MM, or YYYY-MM-DD HH:MM for once': 'HH:MM。1 回だけなら YYYY-MM-DD HH:MM',
  'mon, tue, wed, thu, fri, sat, sun (empty = every day)': 'mon, tue, wed, thu, fri, sat, sun（空なら毎日）', 'off: kept, not run': 'オフ: 残すが実行しない',
  'what it does: an action of a screen, or a list of them. { "action": "set", "tag": "run", "value": true }': '実行する内容: 画面のボタンと同じ動作 1 つ、またはその配列。{ "action": "set", "tag": "run", "value": true }',
  'A schedule runs the actions a button can run, at a time of day on the days named (or once, at a date). On the device the time, the days and on / off can be changed under System > Schedule; what it does cannot.':
    'スケジュールは、ボタンと同じ動作を、指定した曜日の時刻に（または日付を指定して 1 回だけ）実行します。装置では System > Schedule で時刻、曜日、オン / オフを変えられますが、実行する内容は変えられません。' });
Object.assign(I18N.KEYS_JA, { zones: '色を付ける区間', widths: '列の幅', cells: 'セル', from: '開始', to: '終了' });
Object.assign(I18N.TEXT_JA, { 'Edit cells…': 'セルを編集…', '+ row': '+ 行', '+ column': '+ 列', '− column': '− 列', 'Table cells': '表のセル', 'Move up': '上へ', 'Remove this row': 'この行を削除',
  'This cell is kept as it is (edit it as JSON in the project file)': 'このセルはそのまま残します（プロジェクトのファイルで JSON として編集してください）',
  'A cell is a text, or a tag in braces: {count}  ·  with a format: {temp|%.1f C}  ·  with a text per value: {state|0=Stop,1=Run,*=?} (* = any other value). The titles and widths of the columns are set under "columns".':
    'セルには文字か、波かっこで囲んだタグを書きます: {count}  ·  書式つき: {temp|%.1f C}  ·  値ごとの文字: {state|0=停止,1=運転,*=?}（* はそれ以外の値）。列の見出しと幅は「表示する列」で設定します。',
  'more curves on the same axes (4 in all)': '同じ軸に重ねる曲線（全部で 4 本まで）', 'a title per column; width in pixels (empty: the columns share what is left)': '列ごとの見出し。幅はピクセル（空なら残りを分け合う）',
  'the cells: texts and tags': 'セルの中身（文字とタグ）', 'parts of the scale in a colour (a warning range, an alarm range)': '目盛りに色を付ける区間（警告の範囲、異常の範囲）',
  'the title of each column, and the text shown when there is no row (empty)': '列ごとの見出しと、行がないときの文字（empty）', 'the width of a column in pixels (empty: the columns share what is left)': '列の幅（ピクセル。空なら残りを分け合う）' });
Object.assign(I18N.KEYS_JA, { jitter: 'ブレの許容 (px)', smooth: '平均する回数', settle: '押し始めに捨てる回数', release: '離す直前に捨てる回数', lift_ms: '離したと見なすまでの時間 (ms)', scroll_limit: 'スクロール開始の距離 (px)', log: 'タッチをログに残す' });
Object.assign(I18N.KEYS_JA, { x_tag: '横軸のタグ', x_min: '横軸の最小', x_max: '横軸の最大', y_tag: '縦軸のタグ', y_min: '縦軸の最小', y_max: '縦軸の最大', clear_tag: '消去のタグ' });
Object.assign(I18N.KEYS_JA, { seconds: '秒も入力する', year_min: '年の下限', year_max: '年の上限' });
Object.assign(I18N.KEYS_JA, { ticks: '目盛りの数', major_every: '数字を付ける間隔', show_value: '値を数字で出す', needle_color: '針の色' });
Object.assign(I18N.KEYS_JA, { source: 'ログの種類', min_level: '出すレベル', filter: 'レベルの選択を出す', filter_tag: '絞り込みのタグ' });
I18N.PATTERNS_JA.push(
  [/^trend: no data log group "(.*)"$/, 'トレンド: ロギンググループ「$1」がありません'],
  [/^trend: data log group "(.*)" does not record "(.*)"$/, 'トレンド: ロギンググループ「$1」は「$2」を記録していません'],
);

// ---- popups
Object.assign(I18N.KEYS_JA, { popup: 'ポップアップとして使う', dim: '下の画面を暗くする' });
Object.assign(I18N.ACTIONS_JA, { popup: 'ポップアップを開く', close: 'ポップアップを閉じる' });
Object.assign(I18N.TEXT_JA, {
  'Popup': 'ポップアップ', '(the top one)': '(いちばん上のもの)', 'popup without a screen': '開く画面が指定されていないポップアップ', 'goto without a screen': '移動先の画面が選ばれていません',
  'shown over the current screen by the action "popup" (closed by "close", "back" or a screen change), never as a screen of its own':
    '動作「ポップアップを開く」で今の画面の上に表示します（「閉じる」「戻る」、画面の切り替えで閉じます）。画面としては表示しません',
  'darken the screen below (it cannot be touched either way)': '下の画面を暗くする（どちらでも下の画面には触れません）',
});
I18N.PATTERNS_JA.push(
  [/^screen "(.*)" is not a popup \((.*)\)$/, '画面「$1」はポップアップではありません ($2)'],
  [/^unknown screen "(.*)" \((popup|close)\)$/, '存在しない画面「$1」($2)'],
  [/^max has to be above min \((.*) \.\. (.*)\)$/, 'max は min より大きくしてください（$1 .. $2）'],
  [/^the start screen "(.*)" is a popup$/, '開始画面「$1」がポップアップになっています'],
  [/^"(.*)" is set twice in one action list \((.*)\): only the last value is written to the device - for a pulse let the PLC program clear the bit, or write 1 in on_press and 0 in on_release$/,
    '「$1」を 1 つのアクション列で 2 回書いています ($2)。機器に書かれるのは最後の値だけです。パルスにするには PLC のプログラムでビットを落とすか、on_press で 1、on_release で 0 を書きます'],
  // this side's UDP port (#715)
  [/^(.*): "local_port" is for "transport": "udp" only: it is not used$/, '$1: "local_port" は "transport": "udp" のときだけ使います。今の設定では使われません'],
  [/^(.*): "local_port" with "frame": "3e": an answer that comes late can be taken for the next request - use "4e"$/, '$1: "local_port" と "frame": "3e" の組み合わせでは、遅れて届いた答えを次の要求の答えと取り違えることがあります。"4e" にしてください'],
  // a widget under the corner sign (#722)
  [/^the corner sign of the runtime \("No connection", "Not sent": the top right, (\d+) x (\d+) px\) lies over it while a device is away - a touch there opens the sign, not this widget: keep it (\d+) px away from the top right corner, or give the sign a place on the screen \(a "comm_badge" widget\)$/,
    'ランタイムの隅の印（「通信断」「送れなかった」: 右上の $1 x $2 px）が、機器がいない間この部品に重なります。そこを触ると印が開き、この部品には届きません。右上の角から $3 px 離すか、画面に印の置き場所（「通信の状態」の部品 comm_badge）を置いてください'],
  // the sound off from the start (#719)
  [/^sound: "mute": true - the sound is off: an alarm is not heard, and the screen shows no sign of it$/, 'sound: "mute": true なので音が出ません。アラームが聞こえず、画面にもその印は出ません'],
  [/^sound: "volume": 0 - the sound is silent: an alarm is not heard, and the screen shows no sign of it$/, 'sound: "volume": 0 なので音が聞こえません。アラームが聞こえず、画面にもその印は出ません'],
  // an alarm value written as a text (#720)
  [/^alarm "(.*)": (value|suppress_value) "(.*)" is not a number: the tag "(.*)" is (.*), and it is read as (.*) - write the number without quotes \(half-width digits\)$/,
    'アラーム「$1」: $2 の "$3" は数ではありません。タグ「$4」は $5 なので、$6 として読まれます。引用符を付けずに、半角の数字で書いてください'],
  [/^alarm "(.*)": "(enabled|ack)": (.*) is not true or false: it is taken as (true|false)$/, 'アラーム「$1」: "$2" の $3 は true でも false でもありません。$4 として扱われます'],
  [/^alarm "(.*)": "enabled": false - the alarm is switched off: it is never raised$/, 'アラーム「$1」: "enabled": false なので、このアラームは切ってあり、決して出ません'],
  // "from" of a tag (#718)
  [/^tag "(.*)": "from" is a list of tags: \["flow"\]$/, 'タグ「$1」: "from" はタグのリストです（例: ["flow"]）'],
  [/^tag "(.*)": "from": (.*) is not a tag name$/, 'タグ「$1」: "from" の $2 はタグ名ではありません'],
  [/^tag "(.*)": "from" names the tag itself$/, 'タグ「$1」: "from" に自分自身が入っています'],
  [/^tag "(.*)": "retain" is true or false$/, 'タグ「$1」: "retain" は true か false です'],
  [/^tag "(.*)": "retain" on a tag of a device: the device keeps its value, the HMI does not$/, 'タグ「$1」: 装置のタグに "retain" が付いています。値は装置が持つので、HMI では残しません'],
  [/^tag "(.*)": "from": no tag "(.*)"$/, 'タグ「$1」: "from" のタグ「$2」がありません'],
  [/^tag "(.*)": "from" goes round: (.*)$/, 'タグ「$1」: "from" が輪になっています: $2'],
  [/^tag "(.*)": the script "(.*)" writes it and reads (.*) of a device: if its value is made from them, add "from": (\[.*\]) - it is greyed while they are \(no connection, no value\), and its alarms are not checked then$/,
    'タグ「$1」: スクリプト「$2」がこのタグに書き、機器のタグ $3 を読んでいます。値をそれらから計算しているなら、"from": $4 を足してください。それらと一緒に灰色になり（通信断、値なし）、その間はアラームを確認しません'],
);

// ---- texts / languages
Object.assign(I18N.KEYS_JA, { languages: '言語', language: '起動時の言語', lang: '言語', file: 'ファイル' });
Object.assign(I18N.ACTIONS_JA, { language: '表示言語を切り替える' });
Object.assign(I18N.TEXT_JA, {
  'Texts': '多言語テキスト', 'Font': 'フォント', 'Preview in': 'プレビューの言語', '+ Add text': '+ テキストを追加', 'No texts yet.': 'テキストはまだありません。',
  'Texts in several languages (Ctrl+8)': '多言語テキスト (Ctrl+8)',
  'filter by id or text': 'ID か文言で絞り込み', 'Show where this text is used': 'このテキストの使用箇所を表示',
  'This text is not used anywhere': 'このテキストはどこでも使われていません', 'Text "{0}" is used here ({1})': 'テキスト「{0}」の使用箇所 ({1})',
  'Texts: {0}': 'テキスト: {0}',
  'The language the canvas shows the texts (@id) in. The device starts in the start language of the project (Texts tab)':
    'キャンバスでテキスト（@ID）を表示する言語。装置はプロジェクトの開始時の言語で起動します（多言語テキストのタブ）',
  'when a bound tag is written: release (default) - the value the finger lets go at, once; change - every value on the way while it is dragged (the PLC gets values nobody chose). Keys and an encoder write each step': 'つないだタグに書くとき: release（既定）は、指を離した位置の値を 1 回だけ書く。change は、動かしている途中の値も全部書く（PLC に、誰も選んでいない値が届く）。キーやエンコーダーでは 1 段ごとに書く', 'Project settings: display, theme, fonts, start screen, remote display ... (Ctrl+9)': 'プロジェクトの設定: 画面の大きさ、テーマ、フォント、開始画面、遠隔表示など (Ctrl+9)', 'Text id (letters, digits, _ . -)': 'テキストの ID（英数字と _ . -）',
  'Write "@id" as the text of a widget (text, placeholder, options, labels) or as an alarm message: the device shows the text in its language. The language is the tag sys.lang; switch it with the action "language" (or a widget bound to sys.lang). Japanese, Chinese ... need a font that has them: Project tab > Font.':
    '部品のテキスト（text、placeholder、options、labels）やアラームのメッセージに「@ID」と書くと、装置はその言語のテキストを表示します。言語はタグ sys.lang で、動作「表示言語を切り替える」（または sys.lang に連動した部品）で切り替えます。日本語や中国語などには、その文字があるフォントが必要です（プロジェクト タブ > フォント）。',
  'language codes, the first is the default (and what a missing translation falls back to), e.g. ja, en': '言語コード。最初のものが既定です（訳がないときもこれを表示）。例: ja, en',
  'the language at start': '起動時の言語',
  'a TTF / OTF file in the project for every text (any size); empty = the built-in font (English letters only: no ä, é, €). tools/subset_font.py makes a small copy with the characters the project needs':
    'すべてのテキストに使う、プロジェクト内の TTF / OTF ファイル（どの大きさでも可）。空欄 = 組み込みフォント（英字のみ。ä、é、€ は出ません）。tools/subset_font.py で、必要な文字だけの小さなファイルを作れます',
  'Keep the license of the font next to it (Noto Sans JP: SIL Open Font License, OFL.txt).': 'フォントのライセンスはファイルの隣に置いてください（Noto Sans JP は SIL Open Font License。OFL.txt）。',
  'Texts: import / export': '多言語テキストの取り込み / 書き出し',
  'One text per line: id, then one column per language (the first line names them). Copy this into a spreadsheet for the translators, or paste their lines here (commas or tabs) and press Import: the texts are replaced, new languages are added.':
    '1 行に 1 テキスト: ID、続けて言語ごとの列（1 行目に言語コード）。表計算ソフトへコピーして翻訳者に渡し、戻ってきた行をここへ貼り付けて（カンマ区切りでもタブ区切りでも可）「取り込む」を押すと、テキストが置き換わります。新しい言語は追加されます。',
  '{0} text(s) imported': '{0} 個のテキストを取り込みました',
  'Screen editor, tags, drivers, scripts, logs, users, recipes, texts': '画面の編集、タグ、ドライバー、スクリプト、ログ、ユーザー、レシピ、多言語テキスト',
  'Screen editor, tags, drivers, scripts, logs, users, recipes, texts, project settings': '画面の編集、タグ、ドライバー、スクリプト、ログ、ユーザー、レシピ、多言語テキスト、プロジェクトの設定',
  'a language code of the project, or "next"': 'プロジェクトの言語コード、または "next"（次の言語）',
});
I18N.PATTERNS_JA.push(
  [/^text "(.*)" has no (.*)$/, 'テキスト「$1」に $2 の訳がありません'],
  [/^text "(.*)" in (.*) is much longer than in (.*): it may not fit$/, 'テキスト「$1」の $2 の訳は $3 よりかなり長く、収まらないかもしれません'],
  [/^no text "(.*)" \(shown as "(.*)"\)$/, 'テキスト「$1」がありません（「$2」と表示されます）'],
  [/^the start language "(.*)" is not one of the languages$/, '起動時の言語「$1」が言語の一覧にありません'],
);

// ---- screen saver
Object.assign(I18N.KEYS_JA, { after_s: '消灯までの時間 (秒)', wake_on_alarm: 'アラームで点灯', logout: '消灯時にログアウト' });
Object.assign(I18N.KEYS_JA, { view_only: '見るだけ', 'remote display': '遠隔表示' });
Object.assign(I18N.KEYS_JA, { username: 'ユーザー名', retry_s: '再送の間隔 (秒)', retries: '再送の回数', queue: '待てる件数', keep: '待てるファイル数', send_alarms: 'アラームを送る',
  events: '送るとき', severities: '重要度', min_interval_s: '同じアラームの間隔 (秒)', subject: '件名', body: '本文', catch_up: '止まっていた分を実行',
  no_points: '点を描かない', system_language: 'システム画面の言語', hold: '長押しする隅', hold_s: '長押しの時間 (秒)' });
Object.assign(I18N.VALUES_JA, { top_left: '左上', top_right: '右上', bottom_left: '左下', bottom_right: '右下' });
Object.assign(I18N.TEXT_JA, {
  'Which alarms are mailed': 'メールで送るアラーム',
  'how long to wait for an answer of the server': 'サーバーの応答を待つ時間',
  
  'a mail that was not delivered is sent again after this many seconds, then after 2 times that, 3 times that ...': '届かなかったメールを、この秒数の後、その 2 倍、3 倍…の後に送り直します',
  'how many times it is sent again before it is given up': '送り直す回数。これを超えるとあきらめます',
  'how many mails may wait to be sent; beyond it the oldest are dropped': '送信を待てるメールの数。超えると古いものから捨てます',
  'off: no alarm is mailed (a button or a script can still send a mail)': 'オフ: アラームはメールしません（ボタンやスクリプトからは送れます）',
  'when: raised (default), cleared, acked - separated by commas': '送るとき: raised（発生、既定）、cleared（復帰）、acked（確認）をカンマで区切って',
  'which severities: critical, warning, info ... (empty: all)': '送る重要度: critical, warning, info …（空 = すべて）',
  'the same alarm is not mailed again sooner than this (seconds)': '同じアラームは、この秒数より短い間隔では送りません',
  'the subject. {tag name} is the value of a tag; {project} {time} {alarm.name} {alarm.message} {alarm.severity} {alarm.value} {alarm.event} {alarm.time} {alarm.user}': '件名。{タグ名} でタグの値。ほかに {project} {time} {alarm.name} {alarm.message} {alarm.severity} {alarm.value} {alarm.event} {alarm.time} {alarm.user}',
  'the text of the mail, with the same {names} as the subject': 'メールの本文。件名と同じ {名前} が使えます',
  'check the certificate of the server (leave this on)': 'サーバーの証明書を確かめます（オンのままにしてください）',
  'a file with the certificate of the CA of the server (empty: the certificates the system trusts)': 'サーバーの CA 証明書のファイル（空 = システムが信頼する証明書）',
  'a file that was not delivered is sent again after this many seconds, then after 2 times that ...': '届かなかったファイルを、この秒数の後、その 2 倍…の後に送り直します',
  'how many times it is sent again; the file is kept after that and goes with the next run': '送り直す回数。その後もファイルは残り、次の実行で送ります',
  'how many files may wait to be sent; beyond it the oldest are deleted': '送信を待てるファイルの数。超えると古いものから消します',
  'a time that passed while the device was off runs once when it starts again (within 1 day)': '装置が止まっていた間に過ぎた時刻の分を、次の起動時に 1 回だけ実行します（1 日以内）',
  'line chart: only the line, no dot on each value (off: a dot on each value)': '折れ線グラフ: 線だけを描き、値ごとの点は描きません（オフ: 値ごとに点を描く）',
  'System settings screens': 'システム設定画面',
  '(as the project)': '（プロジェクトに合わせる）',
  'the language of the system screens. Empty: the language the project is shown in (Japanese needs a font file of the project)': 'システム画面の言語。空 = プロジェクトの表示言語に合わせる（日本語にはプロジェクトのフォントファイルが必要）',
  'the corner that opens the system settings when a finger is held on it; none: holding opens nothing': '指で押し続けるとシステム設定が開く隅。none: 押し続けても何も開かない',
  'how long to hold it: 2 to 10 seconds (default 3)': '押し続ける時間: 2〜10 秒（既定 3）',
  'Holding the corner is the same door as a button with { "action": "system" }: with users, the login for the system level comes first. Without users anybody at the device can open the settings this way - add users, or choose none, where that matters (then keep a button that opens them).': '隅の長押しは、{ "action": "system" } のボタンと同じ入口です。ユーザーがあれば、まずシステム用のレベルでのログインを求めます。ユーザーがないと、装置の前の誰でもこの方法で設定を開けます。困る場合はユーザーを作るか none にしてください（そのときは設定を開くボタンを残してください）。',
});
Object.assign(I18N.TEXT_JA, {
  'Screen saver': '画面消灯', 'Remote display (VNC)': '遠隔表示（VNC）',
  'the device can be seen and used from a PC or a phone with a VNC viewer': 'PC やスマートフォンの VNC ビューアーから、装置の画面を見て操作できるようにします',
  'in the viewer: <address of the device>:5900': 'ビューアーには <装置のアドレス>:5900 と入れます',
  'the viewer only sees the screen: its clicks do nothing': 'ビューアーは画面を見るだけで、クリックは効きません',
  'Until a password is set on the device (System > Remote, 6 characters or more), only the device itself can connect: use an SSH tunnel - ssh -L 5900:127.0.0.1:5900 <user>@<device>, then the viewer to localhost:5900. From other machines a viewer must encrypt (VeNCrypt: TigerVNC Viewer); compare the certificate it shows with System > Remote on the device. A password is never written into the project.':
    '装置でパスワードを設定するまで（システム > Remote、6 文字以上）は、装置自身からしかつなげません。SSH のトンネルを使ってください: ssh -L 5900:127.0.0.1:5900 <ユーザー>@<装置> を実行したまま、ビューアーで localhost:5900 につなぎます。ほかの機械からつなぐビューアーは暗号化が必須です（VeNCrypt: TigerVNC Viewer）。ビューアーが見せる証明書を、装置のシステム > Remote と見比べてください。パスワードはプロジェクトには書きません。',
  'the screen goes dark after this many seconds without a touch (0 / empty = never). The touch that wakes it presses nothing. Can be changed on the device: System > Display':
    '操作がないままこの秒数が経つと画面を消します（0 / 空欄 = 消さない）。点灯させるタッチではボタンは押されません。装置でも変更できます（System > Display）',
  'a new alarm wakes the screen': '新しいアラームで画面を点ける', 'log the user out when the screen goes dark': '画面が消えたらログアウトする',
  'Raspberry Pi: the backlight is switched off where the display allows it (/sys/class/backlight), else the screen is only made black. Tag sys.screen.off: 1 while dark; write 1 to make it dark now.':
    'Raspberry Pi: 表示器が対応していればバックライトを消します（/sys/class/backlight）。対応していなければ黒い画面にするだけです。タグ sys.screen.off は消灯中 1。1 を書くとすぐに消えます。',
});
// ---- the font that comes with the designer
Object.assign(I18N.TEXT_JA, {
  'Japanese font': '日本語フォント', 'Font': 'フォント',
  'Built-in (English letters only)': '組み込み（英字のみ）', 'European languages (Noto Sans, 0.2 MB)': '欧州の言語（Noto Sans、0.2 MB）',
  'Japanese (Noto Sans JP, 1.2 MB)': '日本語（Noto Sans JP、1.2 MB）',
  'Add the font for European languages (Noto Sans)': '欧州の言語のフォントを入れる（Noto Sans）',
  'Double-click a label / button': 'ラベル / ボタンをダブルクリック', 'Edit its text on the canvas (Enter: keep, Esc: leave)': 'キャンバス上で文字を編集（Enter で確定、Esc で取り消し）',
  'Ctrl + wheel, Ctrl+ / Ctrl- / Ctrl+0': 'Ctrl + ホイール、Ctrl+ / Ctrl- / Ctrl+0', 'Zoom the canvas around the pointer / in / out / fit': 'マウスの位置を中心に拡大縮小 / 拡大 / 縮小 / 全体表示',
  'New screen': '新しい画面',
  'European languages: Latin with all accents (ä é ñ ł ő ş …), Greek, Cyrillic, the euro sign (0.2 MB). Japanese: kana and kanji, and the letters of Western Europe (1.2 MB). Simplified Chinese: the hanzi of GB 2312 (1.7 MB). Keep the license of the font next to it (SIL Open Font License: OFL.txt / OFL-NotoSans.txt / OFL-NotoSansSC.txt).': '欧州の言語: アクセント付きのラテン文字すべて（ä é ñ ł ő ş …）、ギリシャ文字、キリル文字、ユーロ記号（0.2 MB）。日本語: かなと漢字、西欧の文字（1.2 MB）。簡体字中国語: GB 2312 の漢字（1.7 MB）。フォントのライセンス（SIL Open Font License: OFL.txt / OFL-NotoSans.txt / OFL-NotoSansSC.txt）を同じ場所に置いてください。', '{0} items': '{0} 項目', '{0} regs': 'レジスタ {0} 個', 'port {0}': 'ポート {0}', '(no security)': '（セキュリティなし）',
  '{0} nodes': 'ノード {0} 個', '(no TLS)': '（TLS なし）', '{0} out / {1} in': '送信 {0} / 受信 {1}', 'every {0} ms': '{0} ms ごと', 'on {0}': '{0} の変化で', '(no tag)': '（タグなし）', 'A tag name is letters, digits and _ (no dot, no space): left as it was': 'タグ名は英字、数字、_ だけです（ドットや空白は使えません）。元のままにしました', 'The text "{0}" is used in {1} place(s). Delete it?': 'テキスト「{0}」は {1} か所で使われています。削除しますか？', 'Pictures of the screens': '画面の縮小図を出す', 'A small picture of each screen in the list': '一覧の各画面に、縮小した絵を出します', 'Screen map': '画面遷移の地図', 'start': '開始画面', 'popup': 'ポップアップ',
  '{0} widget(s)': '部品 {0} 個', 'Select this widget': 'この部品を選ぶ', 'no such screen': 'その画面はありません',
  'The screens and the buttons that go from one to another': '画面と、画面を移るボタンのつながりを一枚の図で見ます',
  'No widget goes to another screen yet ("Go to a screen" in the palette).': 'まだ画面を移る部品がありません（部品一覧の「画面へ移動」で置けます）。',
  'No button goes to: {0}': 'どのボタンからも行けない画面: {0}',
  'Click a screen to open it, a line to select its button. Dashed arrow: popup. Orange: the start screen. The buttons of a template count for every screen built on it (not drawn).': '画面を押すとその画面を開き、下の行を押すとそのボタンを選びます。点線の矢印はポップアップ、オレンジの枠は開始画面です。テンプレートのボタンは、それを使う全画面のボタンとして数えます（矢印は描きません）。',
  'template · {0} link(s)': 'テンプレート · 移動 {0} 件', 'Try values': '値を試す', 'Reset': '初期値に戻す', 'Back to the initial values': '初期値に戻す',
  'No widget of this screen is bound to a tag.': 'この画面にはタグと連動する部品がありません。',
  'Try values: give the tags of this screen values and see the canvas follow (what shows, colours, texts). Not saved': '値を試す: この画面のタグに仮の値を入れ、キャンバスの表示（出るか消えるか、色、文字）がどう変わるかを見ます。保存はされません', '(several values)': '（部品ごとに違う）', 'Widget: all {0}': '部品の設定: {0} 個まとめて',
  'Size: all': '大きさ: まとめて', 'Style: all': 'スタイル: まとめて', 'Grid {0}': 'グリッド {0}', 'No grid': 'グリッドなし',
  'Grid: drawn on the canvas, widgets snap to it (Alt: not)': 'グリッド: キャンバスに方眼を描き、部品を吸着させる（Alt を押すと吸着しない）',
  'The rows as lines of text: copy them into a spreadsheet, or paste lines from one': '行をテキストにして、表計算ソフトにコピーしたり、表計算ソフトから貼り付けたりする',
  'There is no row to import.': '取り込む行がありません。',
  'Also make the tags that are not in the project yet (their type from dtype; float for a scale or offset with a fraction)': 'プロジェクトにまだ無いタグも作る（種類はデータ型から。倍率やオフセットに小数があれば float）', '{0} row(s) imported': '{0} 行を取り込みました',
  '{0} tag(s) are not in the project yet: {1}': 'プロジェクトにまだ無いタグが {0} 個あります: {1}',
  '{0}: import / export': '{0}: 取り込み / 書き出し',
  'One row per line: {0}. Copy this into a spreadsheet, or paste lines from one here (commas or tabs) and press Import: the lines replace the rows of the table. The first line may name the columns in another order.':
    '1 行に 1 つ: {0}。これを表計算ソフトにコピーするか、表計算ソフトから行をここに貼り付けて（カンマかタブ区切り）「取り込む」を押します。表の行は、貼り付けた行に置き換わります。1 行目に列の名前を書けば、列の順番を変えたり省いたりできます。', 'Not a number: left as it was': '数字ではないので、元のままにしました', 'Delete screen "{0}"? {1} place(s) open it or build on it (buttons, schedules, templates, scripts): they will point at nothing.': '画面「{0}」を削除しますか？ この画面を開く・使う場所が {1} か所あります（ボタン、スケジュール、テンプレート、スクリプト）。削除すると、それらは存在しない画面を指します。', 'A screen name is letters A-Z, digits, _ and - (it is the file name): left as it was': '画面の名前に使えるのは、半角の英字・数字・_・- だけです（ファイル名になるため）。元のままにしました', 'Another tag is called "{0}" already: left as it was': '「{0}」という名前のタグがもうあるので、元のままにしました', 'Only widgets of one panel (or of the screen) can be selected together: a new selection': 'いっしょに選べるのは、同じパネル（または画面の上）の部品だけです。選び直しました', 'Shift + drag on a panel': 'パネルの上で Shift + ドラッグ', 'Select the widgets of the panel inside the rectangle': '囲んだ範囲にある、そのパネルの部品を選ぶ', 'A widget in a panel with a layout keeps to it: take it out with ⇤ above the tree, or drag it in the tree': 'レイアウトのあるパネルの部品は、その並びに従います。外へ出すには、ツリーの上の ⇤ を押すか、ツリーでドラッグしてください', 'Into this panel (Alt: not)': 'このパネルの中へ（Alt で入れない）', 'Onto the screen (Alt: not)': '画面の上へ（Alt で出さない）',
  'A size is pixels (0 or more), 50%, content or full: left as it was': '大きさは 0 以上の数字（px）、50%、content、full のどれかです。元のままにしました',
  'Drag to change the width (double-click: back to the default)': 'ドラッグで幅を変える（ダブルクリックで元の幅）',
  'Convert to a light theme…': '明るいテーマに変換…', 'Convert to a dark theme…': '暗いテーマに変換…',
  'Turn the colours written on the screens over for the other theme': '画面に書いた色を、もう一方のテーマ向けに反転する',
  'Convert the project to a light theme': 'プロジェクトを明るいテーマに変換', 'Convert the project to a dark theme': 'プロジェクトを暗いテーマに変換',
  'Every colour written on the screens is turned over in lightness and keeps its hue: dark panels become light, white text dark. Colours that stand out (a green lamp, a red button) stay. The theme switches too. Look at the screens afterwards; Undo takes it back.':
    '画面に書いた色を、色合いは保ったまま明暗だけ反転します。暗いパネルは明るく、白い文字は暗くなります。目立たせる色（緑のランプ、赤いボタンなど）はそのままです。テーマも切り替わります。変換後に画面を見て確かめてください。元に戻すで取り消せます。',
  '{0} colour(s) changed': '{0} か所の色を変えました',
  'Simplified Chinese (Noto Sans SC, 1.7 MB)': '簡体字中国語（Noto Sans SC、1.7 MB）', 'Add the Simplified Chinese font (Noto Sans SC)': '簡体字中国語のフォントを入れる（Noto Sans SC）',
  'put Noto Sans JP into the project (about 1.2 MB). Without a font Japanese text is shown as empty boxes': 'Noto Sans JP をプロジェクトに入れます（約 1.2 MB）。フォントがないと日本語は □ で表示されます',
  'Add the Japanese font (Noto Sans JP)': '日本語フォントを入れる（Noto Sans JP）',
  'copies it into assets/fonts/ of the project, with its license, and sets it here': 'プロジェクトの assets/fonts/ にライセンス文と一緒にコピーし、ここに設定します',
  'font added: {0}': 'フォントを入れました: {0}',
});
// ---- the icons that come with the designer, the simulation
Object.assign(I18N.TEXT_JA, {
  'Icons': 'アイコン',
  'Add the preset icons': 'プリセットのアイコンを入れる',
  'copies them into assets/icons/ of the project': 'プロジェクトの assets/icons/ にコピーします',
  'White pictograms (equipment: motor, pump, fan, oven, conveyor ... and for menus: home, trend, alarm, settings ...) in 24, 32, 48 and 64 px: assets/icons/48/motor.png. Give them a color with the style "image_recolor" (green running, red fault). The list is assets/icons/icons.txt, a picture of all of them assets/icons/preview.png.':
    '白い絵記号（設備: モーター、ポンプ、ファン、オーブン、コンベア…、メニュー用: ホーム、トレンド、アラーム、設定…）。大きさは 24 / 32 / 48 / 64 px（assets/icons/48/motor.png）。スタイルの image_recolor で色を付けます（運転は緑、異常は赤）。一覧は assets/icons/icons.txt、全部の絵は assets/icons/preview.png。',
  'icons added: {0}': 'アイコンを入れました: {0}',
  'Simulation': 'シミュレーション',
  'Values for a demo or for trying screens without a device, kept apart from the drivers: changing them never touches the connection to the PLC. "when" (a tag) makes an item run only while it is true, mode "follow" moves towards "target" (a tag or a number) at "rate" a second and to "idle" while "when" is false, "noise" adds a little randomness. The tag sys.sim.active is 1 while values are simulated: show it on the screens ("SIMULATION").':
    'デモや、機器なしで画面を試すための値です。ドライバーとは別なので、変えても PLC との接続には触れません。「when」（タグ）はそれが真の間だけ動かし、mode「follow」は「target」（タグか数値）へ 1 秒に「rate」ずつ近づき、when が偽の間は「idle」へ戻ります。「noise」は少し揺らします。タグ sys.sim.active はシミュレーション中 1 です。画面に出してください（「SIMULATION」）。',
});
I18N.PATTERNS_JA.push([/^Letters that the built-in font does not have are used \((.*)\): they are shown as empty boxes\. Project tab > Font > "Add the font for European languages"$/,
  '組み込みのフォントに無い文字が使われています（$1）。空の四角で表示されます。プロジェクト タブ > フォント >「欧州の言語のフォントを入れる」']);
// a flex child that does not fit in its panel (round 6 M12)
I18N.PATTERNS_JA.push([/^"flex": "(.*)": the children need (\d+) px, the panel has (-?\d+) inside - they do not fit in the panel: the ones that stick out are cut off and cannot be reached - use "(\w+)" or make the panel larger$/,
  '"flex": "$1": 中の部品に $2 px 要りますが、パネルの内側は $3 px しかありません。はみ出した部品は切れて見えず、触ることもできません。"$4" にするか、パネルを大きくしてください']);
I18N.PATTERNS_JA.push([/^"flex": "(.*)": the children need (\d+) px, the panel has (-?\d+) inside - they do not fit in the panel: the ones that stick out are cut off, and the panel scrolls, which is easy to miss - use "(\w+)", make the panel larger, or "scrollable": true if it is meant to scroll$/,
  '"flex": "$1": 中の部品に $2 px 要りますが、パネルの内側は $3 px しかありません。はみ出した部品は切れて見えます。パネルをスクロールすれば出てきますが、気づきにくい作りです。"$4" にするか、パネルを大きくしてください。スクロールさせるつもりなら "scrollable": true にしてください']);
I18N.PATTERNS_JA.push([/^reaches outside the screen \((.*)\): the device cuts it off and the screen scrolls$/, '画面の外にはみ出しています（$1）: 装置では切れて見えず、画面がスクロールします']);
I18N.PATTERNS_JA.push([/^Japanese or Chinese text is used \((.*)\), but the project has no font for it: it is shown as empty boxes\. Project tab > Font$/,
  '日本語の文字が使われていますが、プロジェクトにフォントがありません（□ で表示されます）。プロジェクト タブ > フォント']);
// ---- animation
Object.assign(I18N.KEYS_JA, { animate: 'アニメーション' });
Object.assign(I18N.TEXT_JA, {
  'Animation': 'アニメーション', 'add': '追加',
  'what moves by itself: { "prop": "opa" | "x" | "y" | "w" | "h" | "rotation" | "zoom" | "bg_color" | "text_color" | "frames", "from", "to", "time" (ms), "playback", "repeat", "path", "when": tag or condition }, or { "preset": "blink" | "pulse" | "spin" }. It runs while its screen is shown and "when" holds. Not played on the canvas: use Preview / Run':
    '自動で動かすもの: { "prop": "opa" | "x" | "y" | "w" | "h" | "rotation" | "zoom" | "bg_color" | "text_color" | "frames", "from", "to", "time"（ミリ秒）, "playback"（往復）, "repeat"（回数）, "path"（動き方）, "when": タグか条件 }、または { "preset": "blink"（点滅）| "pulse"（ゆっくり明滅）| "spin"（回転）}。その画面が表示されていて "when" が成り立つ間だけ動きます。キャンバスでは再生されません（Preview / Run で確かめます）',
});
I18N.PATTERNS_JA.push([/^animate: (.*)$/, 'アニメーション: $1']);
Object.assign(I18N.TEXT_JA, {
  'Blink': '点滅', 'Pulse (brighter and dimmer, slowly)': 'ゆっくり明滅', 'Spin (turns round and round)': '回転（くるくる回る）',
  'Fade (opacity)': '薄くする（不透明度）', 'Move sideways (x)': '横に動かす（x）', 'Move up and down (y)': '縦に動かす（y）',
  'Change the width': '幅を変える', 'Change the height': '高さを変える', 'Turn (degrees)': '回す（角度）', 'Grow and shrink': '拡大縮小',
  'Change the background color': '背景色を変える', 'Change the text color': '文字色を変える', 'Pictures one after the other': '絵を順に切り替える（コマ送り）',
  'what moves': '動かすもの', 'remove this animation': 'このアニメーションを削除', 'earlier': '前へ',
  'Time (ms)': '時間 (ms)', 'blink and pulse: the time of one way; spin: one turn': '点滅と明滅: 片道の時間、回転: 1 回転の時間',
  'Pictures': '絵', '+ picture…': '+ 絵を追加…', 'remove this picture': 'この絵を外す', 'the time of one round of all the pictures': 'すべての絵を 1 巡する時間',
  'From': '開始', 'To': '終了', 'now': '今の値', 'empty: from where it is': '空: 今の状態から', 'the time of one way': '片道の時間',
  'There and back': '往復する', 'Motion': '動き方', 'Times': '回数', 'forever': '繰り返し続ける', 'how many times it runs; empty: again and again': '動く回数。空なら繰り返し続ける',
  'Delay (ms)': '待ち (ms)', 'the time before it starts': '動き始めるまでの時間',
  'Moves while': '動く条件', 'always': '常に', 'a tag: it moves while the tag is true (not 0), or while the comparison holds; empty: always': 'タグ: そのタグが真（0 以外）の間、または比較が成り立つ間だけ動く。空なら常に動く',
  'it moves while the condition does NOT hold': '条件が成り立たない間に動く', 'Invert': '反転',
  '+ add animation…': '+ アニメーションを追加…', 'JSON (all the keys)': 'JSON（すべてのキー）', 'one animation, or a list of them, as the project file has it': 'プロジェクトのファイルに書かれる形（1 つ、または一覧）',
  'It moves while its screen is shown (and "Moves while" holds). The canvas does not play it: use Preview or Run.': 'その画面が表示されている間（と「動く条件」が成り立つ間）だけ動きます。キャンバスでは再生されないので、プレビューか実行で確かめてください。',
});
Object.assign(I18N.VALUES_JA, { linear: '一定の速さ', ease_in: 'だんだん速く', ease_out: 'だんだん遅く', ease_in_out: 'なめらかに', step: '途中なしで切り替え' });
// ---- images
Object.assign(I18N.KEYS_JA, { fit: '大きさの合わせ方', bg_image: '背景画像', bg_image_opa: '背景画像の不透明度', bg_image_tiled: '背景画像を敷き詰める' });
Object.assign(I18N.VALUES_JA, { contain: '全体が入るように', stretch: '引き伸ばす', tile: '敷き詰める' });
Object.assign(I18N.TEXT_JA, {
  '(its own size)': '（元の大きさ）',
  'uint16 (default)': 'uint16（既定）',
  'how the picture fills w / h: contain (whole picture, proportions kept), stretch, tile (repeated), center. PNG only: a JPEG / BMP is shown in its own size': '画像を w / h にどう合わせるか: contain（比率を保って全体が入る）、stretch（引き伸ばす）、tile（敷き詰める）、center（中央に元の大きさで）。PNG だけ（JPEG / BMP は元の大きさで表示されます）',
  'choose an image: PNG, JPEG, BMP or GIF (copied into the project)': '画像を選ぶ: PNG、JPEG、BMP、GIF（プロジェクトにコピーされます）',
});
// ---- AI assistant, changes made from outside
Object.assign(I18N.TEXT_JA, {
  'Have an AI assistant make screens: what to give it': 'AI に画面を作ってもらう: AI に渡すもの',
  'Make screens with an AI assistant': 'AI に画面を作ってもらう',
  'An AI assistant that can read and write files on this PC (Claude Code, the Claude desktop app ...) can make screens for this project. Give it the text below: it names the guide (skill) that comes with the designer, the project folder and the runtime it checks its work with. The runtime check opens no window and contacts no device.':
    'この PC のファイルを読み書きできる AI（Claude Code、Claude のデスクトップアプリなど）に、このプロジェクトの画面を作ってもらえます。下の文を AI に渡してください。デザイナーに付いている手引き（Skill）、プロジェクトのフォルダー、確認に使うランタイムの場所が入っています。ランタイムでの確認は、ウィンドウを出さず、機器にもつながりません。',
  'Copy': 'コピー', 'copied': 'コピーしました',
  'Open the skill folder': 'Skill のフォルダーを開く',
  'Install the skill for Claude Code': 'Claude Code に Skill を入れる',
  'installed in {0}': '{0} に入れました',
  'Save first: the assistant reads the files, not what is open here.': '先に保存してください。AI が読むのはファイルで、ここで開いている内容ではありません。',
  'While the assistant works, keep the designer open: when it changes the files, the designer loads them again (it asks first if there are unsaved changes here).':
    'AI が作業している間、デザイナーは開いたままで構いません。AI がファイルを変えると、デザイナーが読み直します（ここに保存していない変更があるときは、先に聞きます）。',
  'This project is one file (.hmlproj): the assistant works in its working folder shown above. Press Save afterwards to put its changes into the file.':
    'このプロジェクトは 1 つのファイル（.hmlproj）です。AI は上に出ている作業用フォルダーで作業します。終わったら「保存」を押すと、AI の変更がファイルに入ります。',
  'The project was changed outside the designer': 'プロジェクトがデザイナーの外で変更されました',
  'Its files were changed by another program, and there are changes here that are not saved. Loading the files discards the changes made here; keeping them means the next Save overwrites the files.':
    'ほかのプログラムがファイルを変更しましたが、ここにも保存していない変更があります。ファイルを読み込むと、ここでの変更は捨てられます。このまま続けると、次の保存でファイルが上書きされます。',
  'Keep my changes': 'ここでの変更を残す', 'Load the files': 'ファイルを読み込む',
  'The project was changed outside the designer: loaded again': 'プロジェクトがデザイナーの外で変更されたので、読み直しました',
});
I18N.PATTERNS_JA.push([/^The files were changed, but cannot be read: (.*)$/, 'ファイルが変更されましたが、読めません: $1'], [/^reload failed: (.*)$/, '読み直しに失敗しました: $1']);
// ---- log of the runtime started by Run
Object.assign(I18N.TEXT_JA, {
  'Runtime log': 'ランタイムのログ', 'Runtime': 'ランタイム', 'Stop': '停止',
  'running': '実行中', 'ended (exit code {0})': '終了しました（終了コード {0}）',
  'Close the runtime that Run started': '「実行」で起動したランタイムを終了します', 'Copy the log': 'ログをコピーします',
  'Hide the log (the runtime keeps running)': 'ログを隠します（ランタイムは動いたままです）',
  'Show or hide the log of the runtime': 'ランタイムのログを表示 / 非表示にします',
  'Copied.': 'コピーしました。', 'Could not copy.': 'コピーできませんでした。',
});

Object.assign(I18N.TEXT_JA, {
  'Which file: the hml_runtime of the release package for the target, of the same version as this designer - Raspberry Pi (64 bit): tsukuraku-<version>-linux-aarch64.tar.gz, a PC with Linux: ...-linux-x64.tar.gz. Unpack it and choose hml_runtime in it. The target tries it once before it replaces its own; the one before stays as hml_runtime.prev.': '送るファイル: ターゲット用のリリースパッケージに入っている hml_runtime で、このデザイナーと同じ版のもの。Raspberry Pi（64 bit）は tsukuraku-<版>-linux-aarch64.tar.gz、Linux の PC は …-linux-x64.tar.gz です。展開して、中の hml_runtime を選んでください。ターゲットは一度起動してみてから入れ替え、前のものは hml_runtime.prev として残します。',
  'This file is a build of the source tree (its version is "dev"), not a release: only for trying a change.': 'このファイルはソースフォルダーのビルド（版は "dev"）で、リリース版ではありません。変更を試すときだけ使ってください。',
  'Over SSH nothing needs to be allowed on the target. Keep "restart runtime" ticked: the new runtime starts with this deploy.': 'SSH では、ターゲットでの許可は要りません。「ランタイムを再起動」はチェックしたままにしてください。このデプロイで新しいランタイムが起動します。',
});
Object.assign(I18N.TEXT_JA, {
  'Options': 'オプション', 'Connection': '接続', 'port': 'ポート',
  'On the target\'s screen: System > Deploy > switch on Receive projects.': 'ターゲットの画面で: システム設定の「保守」>「デプロイ」で「プロジェクトを受け取る」をオンにします（初めてのときは「デザイナーを追加」も自動でオンになります）。',
  'Over SSH: the user and the key are under Connection below.': 'SSH で送ります。ユーザーと鍵は下の「接続」にあります。',
});
Object.assign(I18N.TEXT_JA, {
  'The first time from this PC: press Deploy here, then Accept on the target. (A target that knows other designers already: switch on Add a designer there first.)': 'この PC から初めて送るとき: ここでデプロイを押し、ターゲットで「承認」を押します（ほかのデザイナーを承認済みのターゲットでは、先にそこで「デザイナーを追加」をオンにします）。',
  'The target shows the runtime when it arrives: press Install there. (For a target nobody stands at: allow this designer once on its screen - System > Deploy, tap this designer, Runtime, Allow - and it is put in place without a question.)': 'ランタイムが届くと、ターゲットの画面に出ます。そこで「入れ替え」を押してください。（人のいないターゲットには、一度だけその画面で許可しておくと確認なしで入れ替わります: 「デプロイ」でこのデザイナーの行を押して選び、「ランタイム」、「許可」。）',
});
Object.assign(I18N.TEXT_JA, {
  'a bool tag (make it in Tags first): true while the device answers, false when it does not - show it with a lamp, or raise an alarm on it': 'bool のタグ（先に「タグ」で作ります）。機器が応答している間 true、応答しないと false になります。ランプで見せたり、アラームにしたりします',
  'the register number from 0 in its area (40001 = holding 0, 30001 = input 0)': 'その領域の 0 から数えたレジスター番号（40001 = holding の 0、30001 = input の 0）',
  'Not available: hml_runtime is not next to hml_designer. Keep the designer and the runtime together, as in the release package.': '使えません: hml_designer と同じフォルダーに hml_runtime がありません。リリースパッケージのまま、デザイナーとランタイムを同じ場所に置いてください。',
});
I18N.PATTERNS_JA.push(
  [/^(.*): map row (\d+): no tag \(the row is skipped\)$/, '$1: 割り付けの $2 行目: タグがありません（この行は読み飛ばされます）'],
  [/^(.*): map row (\d+): no address \(the row is skipped\)$/, '$1: 割り付けの $2 行目: アドレスがありません（この行は読み飛ばされます）'],
  [/^(.*): map row (\d+): tag "(.*)" is float, the register is read as a 16-bit integer \((.*)\): a real number of the PLC needs "dtype": "float" \(two registers\); a value in tenths needs a "scale"$/,
   '$1: 割り付けの $2 行目: タグ「$3」は float ですが、レジスタは 16 ビットの整数として読まれます（$4）。PLC の実数なら "dtype": "float"（2 レジスタ）に、0.1 単位の値なら "scale" を指定してください'],
  [/^alarm (\d+) has no name \(the runtime skips it\)$/, 'アラーム $1 に名前がありません（ランタイムは読み飛ばします）'],
  [/^data log group (\d+) has no name \(the runtime skips it\)$/, '変数ロギングのグループ $1 に名前がありません（ランタイムは読み飛ばします）'],
);
Object.assign(I18N.TEXT_JA, { 'seconds between writes to the file: fewer writes to an SD card; a power cut loses what was not written yet': 'ファイルに書く間隔（秒）。SD カードへの書き込みが減ります。電源断で、まだ書いていない分は失われます' });
Object.assign(I18N.TEXT_JA, {
  'the device closed the connection': '装置が接続を切りました',
  'the device did not answer': '装置から応答がありません',
  'nobody accepted this designer at the device in time': '時間内に装置でこのデザイナーが承認されませんでした。装置の画面で「デザイナーを追加」をオンにしてから、もう一度デプロイし、装置で「承認」を押してください',
  'the device is not known yet: its fingerprint has to be confirmed first': 'まだ確認していない装置です。先に指紋を確かめてください（「確認」を押します）',
  'nothing to send': '送るものがありません',
  'the other end showed no certificate': '相手が証明書を示しませんでした',
  'unknown error': '原因不明のエラー',
  'stopped': '止めました',
  'no answer (TLS)': '応答がありません（TLS）',
  'the operator of the device refused this designer': '装置の操作者がこのデザイナーを拒否しました',
  'the operator of the device did not allow the runtime': '装置の操作者がランタイムの入れ替えを許可しませんでした',
  'the operator of the device did not allow this project (it can do other things than the one that runs there)': '装置の操作者がこのプロジェクトを許可しませんでした（今動いているものと違うことができるため）',
  'the device did not install it in time': '装置が時間内に入れ替えませんでした（装置の画面で確認が出ていないか見てください）',
});
I18N.PATTERNS_JA.push(
  [/^cannot connect to (.*) \(is \"Receive projects\" on at the device, System > Deploy\?\)$/, '$1 につながりません（装置のシステム設定「保守」>「デプロイ」で「プロジェクトを受け取る」がオンか確かめてください）'],
  [/^the device refused: (.*)$/, '装置が断りました: $1'],
  [/^the device: (.*)$/, '装置: $1'],
  [/^unknown host '(.*)'$/, 'ホスト「$1」が見つかりません（アドレスを確かめてください）'],
  [/^the device at (.*) is not the one that was confirmed before.*$/, '$1 の装置は、前に確認したものと違います（入れ直したか、別の装置です）。何も送っていません'],
  [/^the runtime was not installed: (.*)$/, 'ランタイムは入れ替えませんでした: $1'],
  [/^the project was not installed: (.*)$/, 'プロジェクトは入れ替えませんでした: $1'],
  [/^the connection broke while sending (.*)$/, '送っている途中で接続が切れました（$1）'],
  [/^cannot read (.*)$/, '$1 を読めません'],
  [/^open failed: (.*)$/, '開けませんでした: $1'],
  [/^save failed: (.*)$/, '保存できませんでした: $1'],
  [/^this designer is not accepted at the device yet\. Switch on \"Add a designer\" there \(System > Deploy\) and deploy again$/, 'このデザイナーはまだ装置で承認されていません。装置で「デザイナーを追加」をオンにして（システム設定「保守」>「デプロイ」）、もう一度デプロイしてください'],
);
I18N.PATTERNS_JA.push([/^failed: (.*)$/s, '失敗しました: $1']);
Object.assign(I18N.TEXT_JA, {
  'what it does: the actions a button can run': 'すること: ボタンと同じ動作を選びます',
  'Send every night (add a schedule)': '毎晩送る（スケジュールを追加）',
  'a schedule that runs every upload of this list at 02:00 every day (change the time under Schedules)': '毎日 2:00 に、この一覧のアップロードをすべて実行するスケジュールを足します（時刻は「スケジュール」で変えられます）',
});
Object.assign(I18N.TEXT_JA, {
  'trend: choose a data log group (group), or enter the tags and press "New log group for these tags": it records the tags the trend shows': 'トレンド: ロギンググループ（group）を選ぶか、タグを入れて「このタグのロギンググループを作る」を押してください。トレンドに出すタグを記録するものです',
  'bar_chart: choose a data log group (group), or enter the tag and press "New log group for these tags": it records the tag the chart shows': '棒グラフ: ロギンググループ（group）を選ぶか、タグを入れて「このタグのロギンググループを作る」を押してください。グラフに出すタグを記録するものです',
  'Add tag "{0}"': 'タグ「{0}」を追加',
  'Tag "{0}" was added ({1}), connected by its row in the Drivers tab': 'タグ「{0}」を追加しました（{1}）。「ドライバー」タブの行で、機器に割り付け済みです',
  'Tag "{0}" was added ({1}). To connect it to a device, map it in the Drivers tab': 'タグ「{0}」を追加しました（{1}）。機器への割り付けは「ドライバー」タブで行います',
  'Tag "{0}" was added ({1}), connected by this row': 'タグ「{0}」を追加しました（{1}）。この行で機器に割り付け済みです',
  'Use "{0}"': '「{0}」に直す',
  '"{0}" was changed to the tag "{1}" (Undo puts it back)': '「{0}」をタグ「{1}」に直しました（元に戻すで戻せます）',
  'Nothing was changed: the project changed since': '変更していません: その後にプロジェクトが変わっています',
  'Make write_ranges from the map': '「書き込みを許す範囲」を割り付けから作る',
  'write_ranges is now {0}. Add a range in the Drivers tab when the HMI writes more': '書き込みを許す範囲を {0} にしました。ほかにも書き込むときは「ドライバー」タブで範囲を足してください',
});
Object.assign(I18N.TEXT_JA, {
  'no data log group "{0}"': 'ロギンググループ「{0}」がありません',
  'no data log group chosen': 'ロギンググループが選ばれていません',
});
Object.assign(I18N.TEXT_JA, {
  'No scripts. Add one on the left; it can run at startup, periodically, when a tag changes, when a screen is shown / hidden, or from a widget event (action "script").':
    'スクリプトはまだありません。左で追加します。起動時、一定の間隔、タグが変わったとき、画面を出したときと閉じたとき、または部品のイベント（動作「script」）で動かせます。',
});
Object.assign(I18N.TEXT_JA, {
  'only for a widget whose height is "content": it grows with what is in it up to this height, and scrolls beyond it': '高さが「content」の部品だけに効きます。中身に合わせてこの高さまで伸び、それを超えるとスクロールします',
});
Object.assign(I18N.TEXT_JA, {
  'a schedule sends the uploads already (Schedules)': 'スケジュールがすでにアップロードを送ります（「スケジュール」）',
  'Sent by a schedule (see Schedules)': 'スケジュールで送っています（「スケジュール」を参照）',
  'The schedule "upload_nightly" was added (02:00 every day): see Schedules': 'スケジュール「upload_nightly」を追加しました（毎日 2:00）。「スケジュール」で確かめてください',
});
I18N.PATTERNS_JA.push([/^schedule (.*): no upload "(.*)" \(upload\.run\)$/, 'スケジュール $1: アップロード「$2」がありません（upload.run）']);
Object.assign(I18N.TEXT_JA, {
  'Letters that the font of the project does not have are shown as empty boxes. "European languages": Latin with all accents (ä é ñ ł ő ş …), Greek, Cyrillic, the euro sign. It can be added later on the Project tab.':
    'プロジェクトのフォントにない文字は、空の四角で表示されます。「ヨーロッパの言語」: すべてのアクセント付きのラテン文字（ä é ñ ł ő ş …）、ギリシャ文字、キリル文字、ユーロ記号。あとから「プロジェクト」タブで追加できます。',
  'empty = every day': '空欄 = 毎日',
});
// the problems of schedules, uploads, alarms and the bar chart (they stayed English)
I18N.PATTERNS_JA.push(
  [/^schedule (.*) is not a schedule$/, 'スケジュール $1 はスケジュールの形になっていません'],
  [/^schedule (.*) is defined twice$/, 'スケジュール $1 が 2 回定義されています'],
  [/^schedule (.*): "at" is HH:MM, or YYYY-MM-DD HH:MM for once$/, 'スケジュール $1: 時刻は HH:MM（1 回だけなら YYYY-MM-DD HH:MM）'],
  [/^schedule (.*): "(.*)" is not a day \(mon tue wed thu fri sat sun\)$/, 'スケジュール $1: 「$2」は曜日ではありません（mon tue wed thu fri sat sun）'],
  [/^schedule (.*): no day is named$/, 'スケジュール $1: 曜日が 1 つもありません（空欄にすると毎日）'],
  [/^schedule (.*): "do" is an action of a screen, or a list of them$/, 'スケジュール $1: 動作がありません（「+ 動作を追加」で選びます）'],
  [/^schedule (.*): unknown screen "(.*)"$/, 'スケジュール $1: 画面「$2」がありません'],
  [/^schedule (.*): ((?:popup )?set: .*)$/, 'スケジュール $1: $2'], [/^scanner: ((?:popup )?set: .*)$/, 'スキャナー: $1'],
  [/^(popup set|set): (.*) is outside the limits of "(.*)" \((.*) \.\. (.*)\): it is not written$/, '$1: $2 はタグ「$3」の範囲（$4 〜 $5）の外です。装置では書き込まれません'],
  [/^(popup set|set): (.*) has a fraction, "(.*)" is int: it is not written$/, '$1: $2 には小数があります。タグ「$3」は整数なので、装置では書き込まれません'],
  [/^(popup set|set): (.*) is not true or false \("(.*)" is bool\)$/, '$1: $2 は true / false ではありません（タグ「$3」は bool）'],
  [/^(popup set|set): (.*) is not a number \("(.*)" is (int|float)\)$/, '$1: $2 は数ではありません（タグ「$3」は $4）'],
  [/^(.*): (.*) is not a colour \("#rrggbb", "#rgb" or a palette name or "none"\)$/, '$1: $2 は色ではありません（"#rrggbb"、"#rgb"、パレットの名前、"none"）'],
  [/^(.*): (.*) is not a colour \("#rrggbb", "#rgb" or a palette name\)$/, '$1: $2 は色ではありません（"#rrggbb"、"#rgb"、パレットの名前）'],
  [/^schedule (.*): unknown script "(.*)"$/, 'スケジュール $1: スクリプト「$2」がありません'],
  [/^schedule (.*): (goto|popup) without a screen$/, 'スケジュール $1: $2 に画面が選ばれていません'],
  [/^schedule (.*): (set|toggle|inc|dec) without a tag$/, 'スケジュール $1: $2 にタグが選ばれていません'],
  [/^(on_\w+) \((set|toggle|inc|dec)\): no tag$/, '$1 ($2): 書き込むタグが選ばれていません'],
  [/^scanner: on_scan \((set|toggle|inc|dec)\): no tag$/, 'スキャナー: on_scan ($1): 書き込むタグが選ばれていません'],
  [/^upload (.*): not an upload$/, 'アップロード $1 はアップロードの形になっていません'],
  [/^upload (.*): the name: letters, digits, _ and - \(32 at most\)$/, 'アップロード $1: 名前は英数字と _ と -（32 文字まで）'],
  [/^upload (.*): the name is used twice$/, 'アップロード $1: 名前が 2 回使われています'],
  [/^upload (.*): "url" is https:\/\/server\/dir\/, http:\/\/\.\.\. or ftp:\/\/server\/dir\/ \(no user name, no "\?", no "\.\."\)$/, 'アップロード $1: 送り先は https://サーバー/フォルダー/、http://… または ftp://サーバー/フォルダー/（ユーザー名、「?」、「..」は不可）'],
  [/^upload (.*): (https?|ftp):\/\/ is not secured: the files can be read on the network \(https:\/\/ secures them\)$/, 'アップロード $1: $2:// は暗号化されません。ネットワーク上でファイルを読まれます（https:// なら暗号化されます）'],
  [/^upload (.*): "method" has no meaning for ftp:\/\/$/, 'アップロード $1: ftp:// では送り方（method）は使われません'],
  [/^upload (.*): "method" is put or post$/, 'アップロード $1: 送り方（method）は put か post'],
  [/^upload (.*): "logs" names what is sent: data:<group>, alarms, operation, system$/, 'アップロード $1: 送るログを選んでください（data:<グループ>、alarms、operation、system）'],
  [/^upload (.*): logs: "(.*)" is not data:<group>, alarms, operation or system$/, 'アップロード $1: 「$2」は data:<グループ>、alarms、operation、system のどれでもありません'],
  [/^upload (.*): logs: the data log has no group "(.*)"$/, 'アップロード $1: ロギンググループ「$2」がありません'],
  [/^upload (.*): logs: the project has no alarms$/, 'アップロード $1: プロジェクトにアラームがありません'],
  [/^upload (.*): logs: the project has no (operation|system) log$/, 'アップロード $1: プロジェクトに $2 ログがありません'],
  [/^upload (.*): the password is in the project file: everybody who gets the project can read it\. Set it on the device instead \(System > Upload\)$/, 'アップロード $1: パスワードがプロジェクトのファイルに入っています。プロジェクトを受け取った人は誰でも読めます。装置で設定してください（システム設定「アップロード」）'],
  [/^upload (.*): "verify": false: the certificate of the server is not checked$/, 'アップロード $1: verify が false です。サーバーの証明書を確かめません'],
);
Object.assign(I18N.TEXT_JA, {
  'a schedule has no name': '名前のないスケジュールがあります',
  'bar_chart: no tag': '棒グラフ: タグが選ばれていません',
});
// (a reason after these is a sentence of the designer or of the device: looked up too - $t1, see I18N.t)
for (const e of I18N.PATTERNS_JA)
  if (/^\^(save failed|open failed|run failed|reload failed|Preview failed|Deploy failed|Deployed, but|Check failed|Register key|failed|the device refused|the device|the runtime was not installed|the project was not installed|cannot save the local settings|The files were changed, but cannot be read): \(\.\*\)\$$/.test(e[0].source))
    e[1] = e[1].replace(/\$1/g, '$t1');
Object.assign(I18N.TEXT_JA, {
  'Against a value that wavers around its limit: delay_ms - raised only when the condition has held this long (ms); clear_delay_ms - cleared only when it has been gone this long; deadband - once raised, a comparison (gt lt ge le) clears only this far back over the value (gt 80 with 2: cleared at 78).':
    'しきい値の前後でばたつく値には: 発生の遅延 - 条件がこの時間（ms）続いてから発生。復帰の遅延 - 条件が外れてこの時間たってから復帰。不感帯 - 発生したあと、比較（gt lt ge le）は値からこの幅だけ戻るまで復帰しない（gt 80 で 2 なら 78 で復帰）。',
});
// Deploy: what the device answers, and the notes that need a look (they stayed English inside the Japanese lines)
Object.assign(I18N.TEXT_JA, {
  'Project → {0} (TLS) → replaces the project the target runs': 'プロジェクト → {0}（TLS）→ ターゲットで動いているプロジェクトと入れ替え',
  'runtime → replaces the runtime of the target': 'ランタイム → ターゲットのランタイムと入れ替え',
  'the file arrived damaged': 'ファイルが壊れて届きました。もう一度送ってください',
  'this device cannot replace its runtime': 'この装置はランタイムを入れ替えられません',
  'the device is busy installing': '装置は入れ替えの最中です。少し待ってから送ってください',
  'the device cannot store the file': '装置がファイルを保存できません（空き容量を確かめてください）',
  'the project arrived, but the device did not say whether it was installed': 'プロジェクトは届きましたが、入れ替えたかどうかの返事がありません。装置の画面を確かめてください',
  'the runtime arrived, but the device did not say whether it was installed': 'ランタイムは届きましたが、入れ替えたかどうかの返事がありません。装置の画面を確かめてください',
  'the device did not confirm the project': '装置がプロジェクトを受け取ったと返しませんでした',
  'the device did not confirm the runtime': '装置がランタイムを受け取ったと返しませんでした',
  'unexpected answer from the device': '装置から思わぬ返事がありました（版の違う装置かもしれません）',
  'the project': 'プロジェクト',
  'the runtime': 'ランタイム',
  "the device's runtime is older: it kept its own settings (project.local.json). Send the runtime too, or use SSH": '装置のランタイムが古いため、装置の設定（project.local.json）は残しました。ランタイムも送るか、SSH を使ってください',
});
I18N.PATTERNS_JA.push(
  [/^the device runs 0\.4\.0 or older \(it does not say its version\): send the runtime along \(Options > send runtime\)$/, '装置のランタイムは 0.4.0 以前です（版を答えません）。ランタイムも送ってください（オプション > ランタイムを送る）'],
  [/^the versions differ: the device runs (.*), this designer is (.*) - send the runtime along \(Options > send runtime\)$/, '版が違います。装置は $1、このデザイナーは $2 です。ランタイムも送ってください（オプション > ランタイムを送る）'],
  [/^runtime file not found: (.*)$/, 'ランタイムのファイルが見つかりません: $1'],
  [/^project name: (.*)$/, 'プロジェクト名: $1'],
);
// (several notes after "Deployed, but: ", one per line; the connection broke while sending "the project" / "the runtime")
for (const e of I18N.PATTERNS_JA) if (e[0].source === '^the connection broke while sending (.*)$') e[1] = e[1].replace('$1', '$t1');
I18N.PATTERNS_JA.unshift([/^Deployed, but: ([^\n]*)\n([\s\S]*)$/, 'デプロイしましたが、注意があります: $t1\n$t2']);
// (the hints of the logs said command lines and JSON keys: #317)
Object.assign(I18N.TEXT_JA, {
  'Tag values over time, in groups, for trends and bar charts. A group is recorded at a fixed interval, when one of its tags changes, when a tag turns on, or only when a button asks for it. To take the records out as a CSV file, put the action call data_log.export on a button.':
    '値の移り変わりを、グループごとに記録します（トレンドや棒グラフに使います）。記録するのは、一定の間隔ごと、グループのタグが変わったとき、あるタグがオンになったとき、またはボタンで指示したときだけ、のどれかです。CSV ファイルに書き出すには、ボタンに動作 call data_log.export を置きます。',
  'A condition on a tag: while it holds, the alarm is raised; every raise and clear is recorded. "true" means the tag is on; the others compare the tag with a value, or with another tag. To take the records out as a CSV file, put the action call alarm_log.export on a button.':
    'タグの条件です。条件が成り立つ間アラームが発生し、発生と復帰をすべて記録します。「true」はタグがオンのとき、ほかは値（または別のタグ）と比べます。CSV ファイルに書き出すには、ボタンに動作 call alarm_log.export を置きます。',
  'What the operator did on the screens: values written (old and new), screen changes, scripts and functions started from buttons. What is typed into a password field is never stored. To take the records out as a CSV file, put the action call operation_log.export on a button.':
    '操作者が画面でしたことを記録します。書き込んだ値（前と後）、画面の切り替え、ボタンから動かしたスクリプトや機能です。パスワードの欄に入力したものは記録しません。CSV ファイルに書き出すには、ボタンに動作 call operation_log.export を置きます。',
  'What the runtime says about itself: script errors, devices connected and lost, messages from loading the project, and what scripts write with log() and warn(). To take it out as a CSV file, put the action call system_log.export on a button.':
    'ランタイム自身の記録です。スクリプトのエラー、機器との接続と切断、プロジェクトの読み込みのメッセージ、スクリプトが log() と warn() で書いたものです。CSV ファイルに書き出すには、ボタンに動作 call system_log.export を置きます。',
});
// ---- conditions, MQTT messages as forms
Object.assign(I18N.TEXT_JA, {
  'true while the condition does NOT hold': '条件が成り立たない間に真', 'Invert': '反転',
  'only while this holds (optional): a tag that is true, or a tag compared with a value': 'これが成り立つ間だけ（省略可）: 真のタグ、またはタグと値の比較',
  'One JSON message of several tags: the places in the message and their tags': '複数のタグを 1 つの JSON メッセージにする: メッセージの中の場所とタグ', '{0} tags': '{0} タグ',
  'Publish (tag values to the broker; { }: one JSON message of several tags - "fields", "const", "ts")': '送信（タグの値をブローカーへ。{ }: 複数のタグを 1 つの JSON メッセージに - "fields", "const", "ts"）',
  'Subscribe (commands: only these tags can be written; { }: the values of one JSON message - "fields")': '受信（指令: ここにあるタグだけ書き込まれる。{ }: 1 つの JSON メッセージの中の値 - "fields"）',
  'Publish: one JSON message': '送信: 1 つの JSON メッセージ', 'Subscribe: one JSON message': '受信: 1 つの JSON メッセージ',
  'The tags are sent together in one JSON message: "/oven/temp" puts the value at {"oven": {"temp": 211.5}}. It goes out again when any of them changes (mode "change") or every interval.':
    'タグをまとめて 1 つの JSON メッセージで送ります。"/oven/temp" なら {"oven": {"temp": 211.5}} の位置に値が入ります。どれかが変わったとき（mode "change"）、または一定の間隔で送り直します。',
  'The values are taken from one JSON message: "/oven/setpoint" reads {"oven": {"setpoint": 180}}. Only these tags can be written from outside; a place that is missing or null leaves its tag as it is.':
    '1 つの JSON メッセージから値を取り出します。"/oven/setpoint" なら {"oven": {"setpoint": 180}} を読みます。外から書けるのはここにあるタグだけです。メッセージに無い場所や null はタグをそのままにします。',
  'Places in the message and their tags': 'メッセージの中の場所とタグ', 'Fixed values (sent as they are)': '固定の値（そのまま送る）', 'The time (ms) at': '時刻（ミリ秒）の場所',
  'Remove all the places to make the row one tag again.': '場所をすべて消すと、1 つのタグの行に戻ります。', 'remove': '削除',
  '"{0}" is not a place in the message: it starts with / (/oven/temp)': '"{0}" はメッセージの中の場所ではありません。/ で始めます（/oven/temp）',
  'Each place needs a tag': '場所ごとにタグを入れてください',
});
I18N.PATTERNS_JA.push([/^(.*): a JSON message \((publish|subscribe)\) needs a topic$/, '$1: JSON メッセージ（$2）にトピックがありません']);
I18N.PATTERNS_JA.push([/^(.*): "(.*)" is not a place in a message \(it starts with \/\)$/, '$1: "$2" はメッセージの中の場所ではありません（/ で始めます）']);
I18N.PATTERNS_JA.push([/^(.*): a JSON message \((publish|subscribe)\) without tags$/, '$1: JSON メッセージ（$2）にタグがありません']);
// ---- questions with buttons that say what they do; the close button
Object.assign(I18N.TEXT_JA, {
  'Please confirm': '確認', 'The project has changes that are not saved. Discard them?': 'プロジェクトに保存していない変更があります。変更を捨てますか？',
  'Discard the changes': '変更を捨てる', 'Keep editing': '編集を続ける', 'Close the designer': 'デザイナーを閉じる',
  'The project has changes that are not saved.': 'プロジェクトに保存していない変更があります。', 'Close without saving': '保存せずに閉じる', 'Save and close': '保存して閉じる',
  'Restore': '復元する', 'Discard them': '捨てる', 'Replace the part': '部品を置き換える', 'Keep the old one': '今のままにする',
  'Remove': '外す', 'Keep it': '残す', 'Delete': '削除する', 'Cancel': 'キャンセル', 'OK': 'OK',
});
// ---- a reader that types
Object.assign(I18N.KEYS_JA, { scanner_tag: '書き込むタグ', on_scan: '読み取ったとき', gap_ms: '文字の間隔 (ms)', min_length: '最短の長さ' });
Object.assign(I18N.TEXT_JA, {
  'Barcode / card reader': 'バーコード / カードリーダー', 'Use a reader': '読み取り機を使う',
  'a barcode or card reader that types like a keyboard (USB): what it reads goes to sys.scan.code, wherever the focus is': 'キーボードとして動くバーコード / カードリーダー（USB）: 読んだものは、どこにフォーカスがあっても sys.scan.code に入ります',
  'also written into this tag (a string tag; optional)': 'このタグにも書き込む（文字のタグ。省略可）', 'what happens at each scan (optional)': '読み取るたびに起こす動作（省略可）',
  'enter: the reader ends a code with Enter (most do). timeout: a pause ends it': 'enter: 読み取り機が Enter で終える（ほとんどがこれ）。timeout: 間が空いたら終わり',
  'ms between the characters of a reader at most: a person types slower': '読み取り機の文字の間隔の上限（ミリ秒）。人が打つのはもっと遅い',
  'the shortest code': '最短の長さ',
  'sys.scan.code holds the last code, sys.scan.count counts the scans (the same code twice is seen). The reader must type a US keyboard layout.': 'sys.scan.code に最後に読んだもの、sys.scan.count に読み取りの回数が入ります（同じものを続けて読んでも分かります）。読み取り機は英語配列のキーボードとして送る設定にしてください。',
});
Object.assign(I18N.KEYS_JA, { card_max_level: 'カードだけで入れる上限のレベル' });
Object.assign(I18N.TEXT_JA, { 'the highest level a card alone logs in (a card reader, "scanner"); above it the PIN is needed (default: one below system_level)': 'カード（カードリーダー、scanner）だけでログインできる上限のレベル。これより上は PIN が要ります（既定: system_level の 1 つ下）' });
Object.assign(I18N.KEYS_JA, { scanner_pcsc: 'IC カードリーダー（PC/SC）' });
Object.assign(I18N.TEXT_JA, { 'also IC card readers through PC/SC (PaSoRi, ACR122U ...): the number of a card put on the reader (Linux: pcscd and libpcsclite1 on the device)': 'PC/SC の IC カードリーダー（PaSoRi、ACR122U など）も使う: 置いたカードの番号を読みます（Linux では装置に pcscd と libpcsclite1 が要ります）' });
// ---- tags from a PLC file (plc_import.js)
Object.assign(I18N.TEXT_JA, {
  'From a PLC file …': 'PLC のファイルから …', 'Tags from a PLC file': 'PLC のファイルからタグを取り込む',
  '… or paste the exported text here': '… または書き出した文字をここに貼り付け',
  'filter': '絞り込み', 'into': '取り込み先', 'all / none (of those shown)': '全部 / なし（表示中のもの）',
  'in the PLC': 'PLC での名前', 'type': '型', 'address': 'アドレス', 'comment': 'コメント',
  'No tag is chosen': 'タグが選ばれていません',
  'OPC UA node id': 'OPC UA のノード ID', 'PLCopen XML (CODESYS ...)': 'PLCopen XML（CODESYS など）',
  'no type': '型がありません', 'nested too deep': '入れ子が深すぎます', 'an array with bounds that are not numbers': '範囲が数でない配列です',
  'Read only (ro): make the rows that write rw afterwards (and put them in write_ranges, where the driver has it)': '読むだけ（ro）にする: 書く行は、あとで rw にしてください（ドライバーに write_ranges があれば、そこにも入れます）',
  '{path} = GVL.Var, {name} = Var. CODESYS: put the name of the device in, and the variables in the Symbol Configuration (only those are published)': '{path} = GVL.変数、{name} = 変数。CODESYS では、デバイスの名前を入れ、変数をシンボル設定に入れてください（入れたものだけが公開されます）',
  'Rockwell L5X (Studio 5000)': 'Rockwell L5X（Studio 5000）', 'Siemens TIA Portal tag table': 'Siemens TIA Portal のタグテーブル',
  'Mitsubishi GX Works labels / device comments': '三菱 GX Works のラベル / デバイスコメント',
  'Read the tags and their addresses from what the PLC software exports: an L5X of Studio 5000 (EtherNet/IP), a tag table of TIA Portal (XML, or the table copied as text; S7), the global labels or device comments of GX Works (CSV; SLMP), PLCopen XML of CODESYS and others (OPC UA). Choose the tags, then Import: the tags are made and the rows go into the driver\'s map. Ctrl+Z undoes it.':
    'PLC のソフトが書き出したファイルから、タグとアドレスを読み込みます: Studio 5000 の L5X（EtherNet/IP）、TIA Portal のタグテーブル（XML か、表をコピーした文字。S7）、GX Works のグローバルラベルかデバイスコメント（CSV。SLMP）、CODESYS などの PLCopen XML（OPC UA）。タグを選んで「取り込む」を押すと、タグができ、ドライバーの割り付けに行が入ります。Ctrl+Z で元に戻せます。',
  'Not a file this can read: an L5X (Studio 5000), a TIA Portal tag table (XML, or the table pasted as text), or GX Works labels / device comments (CSV) or PLCopen XML':
    '読めない形式です: L5X（Studio 5000）、TIA Portal のタグテーブル（XML か、表を貼り付けた文字）、GX Works のラベル / デバイスコメント（CSV）、PLCopen XML が読めます',
  'There are no tags in it': 'タグがありません',
  'External Access is None: the HMI cannot read it': 'External Access が None です: HMI からは読めません',
  'no address': 'アドレスがありません',
  'no device assigned (SLMP reads devices: assign one in GX Works)': 'デバイスが割り付けられていません（SLMP はデバイスを読みます。GX Works で割り付けてください）',
  'a bit label on a word device: write the bit, e.g. D10.3': 'ワードデバイスにビットのラベルです: D10.3 のようにビットを書いてください',
  'an array of bits of a word: map them by hand': 'ワードのビットの配列です: 手で割り付けてください',
  'an InOut parameter (a reference to another tag)': 'InOut パラメーターです（別のタグへの参照）',
});
I18N.PATTERNS_JA.push(
  [/^a new (.*) driver$/, '新しい $1 ドライバー'], [/^(\d+) chosen$/, '$1 個を選択'],
  [/^(\d+) tag\(s\), (\d+) cannot be imported$/, '$1 個のタグ、うち $2 個は取り込めません'],
  [/^(\d+) more: narrow the filter to see them$/, 'ほかに $1 個: 絞り込むと出ます'],
  [/^(\d+) row\(s\) in (.*)$/, '$2 に $1 行'], [/^renamed: (.*)$/s, '名前を変えたもの: $1'],
  [/^an array of (\d+) elements: map the elements you need by hand$/, '要素が $1 個の配列です: 要る要素を手で割り付けてください'],
  [/^an alias \(of (.*)\): its type is not in the file - map it by hand$/, '別名（$1 の）です: 型がファイルにないので、手で割り付けてください'],
  [/^type (.*) is not read by the driver \(map its members by hand\)$/, '型 $1 はドライバーが読めません（メンバーを手で割り付けてください）'],
  [/^type (.*) is not read by the driver$/, '型 $1 はドライバーが読めません'],
  [/^address (.*) is not one of I, Q, M \(peripheral and DB addresses are mapped by hand\)$/, 'アドレス $1 は I、Q、M ではありません（周辺機器と DB のアドレスは手で割り付けてください）'],
  [/^device (.*) is not one SLMP reads$/, 'デバイス $1 は SLMP で読めません'],
  [/^type (.*) is not in the file$/, '型 $1 がファイルにありません'],
);
// ---- the procedure of an alarm
Object.assign(I18N.KEYS_JA, { procedure: '対処手順の印' });
Object.assign(I18N.TEXT_JA, {
  'alarms with a procedure get a mark; a tap on it opens the steps': '対処手順のあるアラームに印を出し、押すと手順が開きます',
  '(no picture)': '（写真なし）', 'Procedure': '手順', 'Step': '手順', 'Picture': '写真', '+ Step': '+ 手順', 'Contact': '連絡先',
  'e.g. Check that valve V-3 is open': '例: バルブ V-3 が開いているか見る', 'e.g. Maintenance, ext. 123': '例: 保全 内線 123',
  'Procedure: what the operator can do about this alarm (steps with a text and a picture, a contact) - shown on the device from the alarm list and the banner':
    '対処手順: このアラームのときに作業者ができること（文と写真の手順、連絡先）。装置ではアラーム一覧とバナーから開きます',
  'What the operator can do before calling maintenance, one step per page on the device: a text (or @id of the texts) and a picture of the project (PNG is fitted to the panel; a JPEG is shown in its own size). The alarm list and the banner mark the alarm; a tap on the mark opens it. Opening it and finishing it are written to the operation log.':
    '保全の人を呼ぶ前に作業者ができることを、装置で 1 ページに 1 手順ずつ出します: 文（多言語テキストの @ID も可）と、プロジェクトの写真（PNG は画面に合わせて縮めます。JPEG はそのままの大きさ）。アラーム一覧とバナーでそのアラームに印が付き、押すと開きます。開いたことと最後まで進めたことは操作ログに残ります。',
});
I18N.PATTERNS_JA.push([/^(\d+) steps$/, '手順 $1'], [/^Procedure of "(.*)"$/, '「$1」の対処手順']);
// ---- what changed (before a deploy)
Object.assign(I18N.TEXT_JA, {
  'Compare versions': '版を比べる', 'What changed …': '変更を見る …', 'What changed': '変更の内容',
  'What changed against the last commit (Git) or another project file: the screens before and after, and the other changes':
    '前のコミット（Git）や別のプロジェクトファイルと比べて、何が変わったか: 画面の前と後、それ以外の変更',
  'The last commit (Git)': '前のコミット（Git）', 'Another project file …': '別のプロジェクトファイル …',
  'Could not compare:': '比べられませんでした:', 'Nothing changed.': '変わったところはありません。', 'new screen': '新しい画面',
  'Before': '前', 'After': '後', '(not there)': '（なし）', 'Other changes': '画面以外の変更',
  'area': '種類', 'change': '変更', 'name': '名前', 'what': '内容', 'added': '追加', 'changed': '変更', 'removed': '削除',
  'screen': '画面', 'tags': 'タグ', 'alarms': 'アラーム', 'drivers': 'ドライバー', 'scripts': 'スクリプト', 'schedules': 'スケジュール',
  'data log groups': 'データログのグループ', 'recipe books': 'レシピのブック', 'users': 'ユーザー', 'project': 'プロジェクト', 'texts': '多言語テキスト',
  'theme': 'テーマ', 'display': '画面の大きさ', 'font': 'フォント', 'languages': '言語', 'language': '言語', 'locale': '地域の書式', 'styles': 'スタイル',
  'Rendering both versions …': '両方の版を描いています …', 'Compare first': '先に比べてください', 'date': '日時', 'target': '送り先',
  'approved by': '承認した人', 'No screen changed.': '変わった画面はありません。', 'before': '比べる相手', 'Compare': '比べる',
  'Save record …': '記録を保存 …', 'Save the project first': '先にプロジェクトを保存してください',
  'on the target now': '装置で今動いている版', 'the target has no copy of this project yet': '装置には、まだこのプロジェクトがありません',
  'the target is not confirmed yet: press Check in the deploy dialog first': '送り先がまだ確かめられていません: 先にデプロイのダイアログで「確認」を押してください',
  "the device's runtime is older than 0.8: it cannot give its project (send the runtime along once, or compare with the last commit or another project file)": '装置のランタイムが 0.8 より古く、プロジェクトを取り出せません（一度ランタイムも一緒に送るか、前のコミットや別のプロジェクトファイルと比べてください）',
});
I18N.PATTERNS_JA.push(
  [/^What (.*) runs now \(asked from the target\)$/, '$1 で今動いている版（装置から取り出す）'],
[/^Git HEAD (.*)$/, '前のコミット（Git） $1'],
  [/^Before: (.*)\. After: this project as saved\.$/, '前: $t1。後: 保存した今のプロジェクト。'],
  [/^(\d+) screen\(s\) changed, (\d+) other change\(s\)\.$/, '変わった画面 $1、画面以外の変更 $2。'],
  [/^template (.*)$/, 'テンプレート $1'], [/^Deploy record: (.*)$/, 'デプロイの記録: $1'], [/^Saved: (.*)$/s, '保存しました: $1'],
);
Object.assign(I18N.KEYS_JA, { comm_warning: '通信が切れたら知らせる', comm_warning_reopen_min: 'たたんだ印がまた開くまで（分）' });
Object.assign(I18N.TEXT_JA, { 'the operator can fold the badge to a small symbol with a tap; while the problem lasts it opens again after this many minutes (default 10; 0 = only when something new goes wrong)': '印は触れると小さな記号にたためます。問題が続いている間、この分数がたつとまた開きます（既定 10。0 = 新しい問題が起きたときだけ）' });
Object.assign(I18N.TEXT_JA, { 'a red "No connection" badge on every screen while a PLC / device does not answer (default on; values of it are greyed either way)': 'PLC や機器が答えない間、どの画面にも赤い「通信できません」を出す（既定: 出す。その値はどちらでも薄く表示）' });
I18N.PATTERNS_JA.push([/^more than (\d+) tags in the file: export a part of the program \(a program or some tags\)$/, 'ファイルのタグが $1 個を超えています: プログラムの一部（1 つのプログラムや一部のタグ）を書き出してください']);
I18N.PATTERNS_JA.push(
  [/^(.*): allow_system_write: the system areas of the PLC \(SM \/ SD \.\.\.\) can be written$/, '$1: allow_system_write: PLC のシステム領域（SM / SD など）に書き込めます'],
  [/^(.*): no write_ranges: a wrong address in the map writes anywhere in the PLC \(give the ranges the HMI may write\)$/, '$1: 「書き込みを許す範囲」（write_ranges）が空です。空でも書き込めますが、割り付けのアドレスを間違えると PLC のどこにでも書き込みます（HMI が書き込んでよい範囲を入れてください）'],
);
Object.assign(I18N.TEXT_JA, { 'the OPC UA node id needs {path} or {name} (else every tag gets the same node)': 'OPC UA のノード ID には {path} か {name} が要ります（ないと、すべてのタグが同じノードになります）' });

// ---- review 3 (D-U6): what was left in English
Object.assign(I18N.TEXT_JA, {
  // PLC files
  'Not a file this can read: an L5X (Studio 5000), a TIA Portal tag table (XML, or the table pasted as text), GX Works labels / device comments (CSV) or PLCopen XML':
    '読めない形式です: L5X（Studio 5000）、TIA Portal のタグテーブル（XML か、表を貼り付けた文字）、GX Works のラベル / デバイスコメント（CSV）、PLCopen XML が読めます',
  'a comment is not closed': 'コメントが閉じていません', 'a CDATA section is not closed': 'CDATA が閉じていません', 'a tag is not closed': 'タグが閉じていません',
  'a tag without a name': '名前のないタグがあります', 'not XML': 'XML ではありません',
  'not an L5X file (no RSLogix5000Content)': 'L5X のファイルではありません（RSLogix5000Content がない）',
  'the L5X has no Controller (export the whole controller, or a program, a routine or a tag)': 'L5X に Controller がありません（コントローラー全体、プログラム、ルーチン、タグのどれかを書き出してください）',
  'the table needs the columns Name, Data Type and Logical Address': '表には Name、Data Type、Logical Address の列が要ります',
  'no heading line (Label Name / Device Name)': '見出しの行（Label Name / Device Name）がありません',
  'no column of the devices (Assign (Device/Label) / Device)': 'デバイスの列（Assign (Device/Label) / Device）がありません',
  'not a PLCopen XML file (no project)': 'PLCopen XML のファイルではありません（project がない）',
  'No file is read yet: choose an export of the PLC software, or paste its text.': 'まだファイルを読んでいません: PLC のソフトの書き出しを選ぶか、中身を貼り付けてください。',
  // "What changed" (from the designer's host)
  'hml_runtime not found': 'hml_runtime が見つかりません', 'project.json not found (save the project first)': 'project.json がありません（先にプロジェクトを保存してください）',
  'choose a project file (.hmlproj) or a project.json': 'プロジェクトファイル（.hmlproj）か project.json を選んでください',
  'the older version has no project.json': '比べる相手に project.json がありません', 'hml_runtime did not finish rendering (timeout)': 'hml_runtime が描き終わりませんでした（時間切れ）',
  'the target has no copy of this project yet': '装置には、まだこのプロジェクトがありません', 'unexpected answer from the target': '装置から思わぬ返事がありました',
  'on the target now': '装置で今動いている版',
  // the run question (what a project can do) - the lines come from hml_runtime --capabilities-json
  'It only draws screens.': '画面を描くだけです。',
  // hints
  'pixels a finger may wander without anything moving (0 = off; 12 for a resistive panel)': '指がこれだけ動いても何も動かさない距離（px。0 = なし。抵抗膜のパネルなら 12）',
  'readings averaged (1 = as they come; 3)': '平均する読み取りの数（1 = そのまま。3 など）',
  'first readings of a touch left out (0; 1)': 'タッチの最初に捨てる読み取りの数（0 か 1）',
  'last readings of a touch left out (0; 1). Every reading is passed on that many samples late': 'タッチの最後に捨てる読み取りの数（0 か 1）。読み取りはその数だけ遅れて渡ります',
  'a lift shorter than this is not a lift (0 = off; 60): a finger dragged over a resistive panel loses contact for a moment, and the drag became a tap': 'これより短い離れは離れと見なさない（ms。0 = なし。60 など）: 抵抗膜のパネルでは、なぞる指が一瞬離れ、なぞりがタップになっていました',
  'pixels before a list scrolls (10; 8 with jitter, which already takes the wander out)': '一覧がスクロールし始めるまでの距離（px。10。jitter を使うなら 8）',
  'one line per touch in the system log: how far the readings wandered': 'タッチごとに 1 行、システムログに読み取りのぶれを書く',
  'dashed lines across the chart at a value: the upper and the lower limit (a name is optional: else the value)': 'グラフを横切る破線を、決めた値の高さに引く（上限と下限など）。名前は省略でき、省略すると値を出す',
  'current: the newest first, or the most severe first (a critical alarm stays on top when newer warnings come)': '現在の一覧: 新しい順か、重大な順（後から軽い警報が来ても、重大な警報が一番上に残る）',
  'the names under the chart; a name that does not fit next to the buttons goes on below': 'グラフの下に名前を出す。ボタンの横に入らない名前は下の行へ',
  'increase: what the tag grew by in each bar (a counter: production per hour); value: its last value in each bar': 'increase: 棒ごとのタグの増え分（カウンター: 1 時間ごとの生産数）。value: 棒ごとの最後の値',
  'one bar = this many seconds, on the clock (3600 = whole hours)': '1 本の棒 = この秒数（時計に合わせる。3600 = 1 時間ごと）',
  'the newest on the right': '右が新しい',
  'now: the last bars up to now; day: from midnight on': 'now: 今までの直近の棒。day: 0 時から',
  'the top of the scale (empty: the largest bar)': '目盛りの上限（空: いちばん大きい棒）',
  'a line at this value': 'この値に線を引く',
  'the time under each bar (strftime: %H = hour, %H:%M, %m/%d); empty: by bucket_s': '各棒の下の時刻（strftime: %H = 時、%H:%M、%m/%d）。空: bucket_s に合わせる',
  'in this order, from: time, severity, equipment, message, state': 'この順に、time、severity、equipment、message、state から',
  'its private key': 'その秘密鍵',
  'sign_encrypt: only signed and encrypted sessions; sign: signed too; none: anybody on the network can read the values (writing is refused, unless allow_insecure_write is on)': 'sign_encrypt: 署名と暗号化のあるセッションだけ。sign: 署名だけも可。none: ネットワークの誰でも値を読める（書き込みは断る。allow_insecure_write をオンにしたときだけ書ける）',
  'with security "none" only: clients may change the values too. Anybody on the network can then write the tags, and through them the PLC': 'security が none のときだけ: クライアントが値を書き換えることも許す。ネットワークの誰でもタグに、タグを通して PLC に書き込めるようになる',
  'take a retained message of a subscribed topic as a command too. Off (default): it is ignored - the broker hands it out again at every connect, and it would be written again each time': '受信するトピックの保持 (retain) メッセージも指令として受ける。オフ（既定）: 無視する - ブローカーは接続のたびに同じものを渡すので、そのたびに書き込まれてしまう',
  'the device is busy with another designer. Try again in a moment': '装置はほかのデザイナーとやり取りの最中です。少し待ってからもう一度送ってください',
  'the device is asking its operator about another designer. Try again afterwards': '装置はほかのデザイナーを承認するかどうか、操作する人に尋ねている最中です。それが済んでからもう一度試してください',
  'the certificates (DER) of the clients it lets in, relative to project.json; more can be put in pki/trusted/ on the device. Nobody else gets in': '受け入れるクライアントの証明書（DER。project.json からの相対）。装置の pki/trusted/ にも置けます。ほかは入れません',
  'the certificate of this server (DER). Empty: the device makes one at the first start (pki/own/opcua_server.der); the clients have to trust it': 'このサーバーの証明書（DER）。空: 装置が最初の起動で作ります（pki/own/opcua_server.der）。クライアントがそれを信頼する必要があります',
  'must be the URI in the server certificate': 'サーバー証明書の URI と同じにします',
  'a login instead of anonymous; the password is set on the device (System > Driver)': '匿名の代わりにログインを使う。パスワードは装置で決めます（システム設定 > ドライバー）',
  'up': '上へ', 'down': '下へ', 'Remove this row (Ctrl+Z brings it back)': 'この行を消す（Ctrl+Z で戻せます）',
  // F1
  'Ctrl+N / Ctrl+O / Ctrl+S': 'Ctrl+N / Ctrl+O / Ctrl+S', 'Drag on the background': '背景をドラッグ', 'Right click': '右クリック',
  'Ctrl+click, Shift+click': 'Ctrl+クリック、Shift+クリック', 'Drag onto a panel / out of it': 'パネルへ / パネルから外へドラッグ',
  'Alt + drag': 'Alt + ドラッグ', 'Alt + click': 'Alt + クリック', 'Select the widget under the selected one there (again: the next one below)': 'そこで選んでいる部品の下にある部品を選ぶ（続けて押すとさらに下）', 'Double-click a label / button': 'ラベル / ボタンをダブルクリック', 'Ctrl + wheel, Ctrl+ / Ctrl- / Ctrl+0': 'Ctrl + ホイール、Ctrl+ / Ctrl- / Ctrl+0',
});
I18N.PATTERNS_JA.push(
  // PLC files: the XML reader
  [/^<\/(.*)> does not close what is open$/, '</$1> が、開いているものを閉じていません'], [/^<(.*)> is not closed$/, '<$1> が閉じていません'],
  // "What changed"
  [/^not in a Git repository \(or git is not installed\): ([\s\S]*)$/, 'Git のリポジトリーの中ではありません（または git が入っていません）: $1'],
  [/^git archive: ([\s\S]*) \(is the project committed\?\)$/, 'git archive: $1（プロジェクトはコミットされていますか？）'],
  [/^cannot read (.*)$/, '$1 を読めません'], [/^(.*): not a project \(JSON\)$/, '$1: プロジェクト（JSON）ではありません'],
  [/^the target could not pack its project: ([\s\S]*)$/, '装置がプロジェクトをまとめられませんでした: $1'],
  [/^cannot unpack what came from the target: ([\s\S]*)$/, '装置から来たものを展開できませんでした: $1'],
  [/^Asking (.*) …$/, '$1 に問い合わせています …'],
  [/^(.*): no client is trusted yet \(client_certs, or pki\/trusted\/ on the device\): every client is refused$/, '$1: 信頼するクライアントがまだありません（client_certs、または装置の pki/trusted/）: どのクライアントも断られます'],
  // what a project can do (the run question; the same as on the device)
  [/^(.*): can write (\d+) of (\d+) value\(s\) \((.*)\)$/, '$1: $3 個のうち $2 個の値を書き込める（$4）'],
  [/^OPC UA server on port (\d+): anybody on the network can read and change the values \(no security\)$/, 'ポート $1 の OPC UA サーバー: ネットワークの誰でも値を読み書きできる（暗号なし）'],
  [/^OPC UA server on port (\d+): anybody on the network can read the values \(no security; writing is refused\)$/, 'ポート $1 の OPC UA サーバー: ネットワークの誰でも値を読める（暗号なし。書き込みは断る）'],
  [/^(.*): allow_insecure_write with "security": "none": anybody on the network can change the values, and with them what the PLC gets$/, '$1: security が none のまま allow_insecure_write: ネットワークの誰でも値を書き換えられ、それが PLC に届きます'],
  [/^OPC UA server on port (\d+): the clients the device trusts can read and change the values$/, 'ポート $1 の OPC UA サーバー: 装置が信頼するクライアントが値を読み書きできる'],
  [/^MQTT broker (.*): publishes (\d+) topic\(s\) with values of tags$/, 'MQTT ブローカー $1: $2 個のトピックにタグの値を送る'],
  [/^MQTT broker (.*): takes values for tags from (\d+) topic\(s\)$/, 'MQTT ブローカー $1: $2 個のトピックからタグに値を受け取る'],
  [/^mail through (.*) to (.*): alarms, with values of tags$/, 'メール（$1 経由で $2 へ）: アラームとタグの値'], [/^mail through (.*) to (.*)$/, 'メール（$1 経由で $2 へ）'],
  [/^uploads the recorded logs to (.*)$/, '記録したログを $1 へ送る'],
  [/^VNC on port (\d+) \(view only\), from other machines once a password is set on the device$/, 'ポート $1 の VNC（見るだけ）。装置でパスワードを決めるとほかの機械から'],
  [/^VNC on port (\d+): the screen can be operated, from other machines once a password is set on the device$/, 'ポート $1 の VNC: 画面を操作できる。装置でパスワードを決めるとほかの機械から'],
  [/^(\d+) script\(s\) run by themselves and can write any tag: (.*)$/, '$1 本のスクリプトがひとりでに動き、どのタグにも書き込める: $t2'],
  [/^(\d+) transfer\(s\) copy values from tag to tag: (.*)$/, '$1 件の転送がタグからタグへ値をコピーする: $2'],
  [/^(\d+) simulated value\(s\) change by themselves: (.*)$/, '$1 個のシミュレーションの値がひとりでに変わる: $2'],
  [/^(\d+) script\(s\) on the screens run when a button is pressed and can write any tag$/, '画面の $1 本のスクリプトがボタンで動き、どのタグにも書き込める'],
  // the parts of "By itself" (#638): the interval of a script, the days of a schedule, what it does
  [/^([^,]+?) \(every (\d+) ms\)(, [\s\S]*| \.\.\.)?$/, '$1（$2 ms ごと）$t3'],
  [/^([^,]+?) \(startup\)(, [\s\S]*| \.\.\.)?$/, '$1（起動時）$t2'],
  [/^([^,]+?) \(tag\)(, [\s\S]*| \.\.\.)?$/, '$1（タグが変わったとき）$t2'],
  [/^writes ([^,]+)(, [\s\S]*| \.\.\.)?$/, '$1 に書き込む$t2'],
  [/^calls ([^,]+)(, [\s\S]*| \.\.\.)?$/, '$1 を呼ぶ$t2'],
  [/^runs the script ([^,]+)(, [\s\S]*| \.\.\.)?$/, 'スクリプト $1 を動かす$t2'],
  [/^runs a script(, [\s\S]*| \.\.\.)?$/, 'スクリプトを動かす$t1'],
  [/^, ([\s\S]+)$/, '、$t1'],
  [/^ \.\.\.$/, ' …'],
  [/^daily$/, '毎日'],
  [/^weekdays$/, '平日'],
  [/^weekend$/, '土日'],
  [/^ ?sun((?: (?:sun|mon|tue|wed|thu|fri|sat))*)$/, '日$t1'],
  [/^ ?mon((?: (?:sun|mon|tue|wed|thu|fri|sat))*)$/, '月$t1'],
  [/^ ?tue((?: (?:sun|mon|tue|wed|thu|fri|sat))*)$/, '火$t1'],
  [/^ ?wed((?: (?:sun|mon|tue|wed|thu|fri|sat))*)$/, '水$t1'],
  [/^ ?thu((?: (?:sun|mon|tue|wed|thu|fri|sat))*)$/, '木$t1'],
  [/^ ?fri((?: (?:sun|mon|tue|wed|thu|fri|sat))*)$/, '金$t1'],
  [/^ ?sat((?: (?:sun|mon|tue|wed|thu|fri|sat))*)$/, '土$t1'],
  [/^schedule (.*?) at (\d{4}-\d\d-\d\d \d\d:\d\d|\d\d:\d\d) \(((?:daily|weekdays|weekend|(?:sun|mon|tue|wed|thu|fri|sat)(?: (?:sun|mon|tue|wed|thu|fri|sat))*))\): ([\s\S]+)$/, 'スケジュール $1（$t3 $2）: $t4'],
  [/^schedule (.*?) at (\d{4}-\d\d-\d\d \d\d:\d\d|\d\d:\d\d) \(((?:daily|weekdays|weekend|(?:sun|mon|tue|wed|thu|fri|sat)(?: (?:sun|mon|tue|wed|thu|fri|sat))*))\)$/, 'スケジュール $1（$t3 $2）'],
  [/^schedule (.*?) at (\d{4}-\d\d-\d\d \d\d:\d\d|\d\d:\d\d): ([\s\S]+)$/, 'スケジュール $1（$2）: $t3'],
  [/^schedule (.*?) at (\d{4}-\d\d-\d\d \d\d:\d\d|\d\d:\d\d)$/, 'スケジュール $1（$2）'],
  [/^schedule (.*) at (.*)$/, 'スケジュール $1（$2）'],
);
Object.assign(I18N.TEXT_JA, {
  'a function of the runtime (choose from the list): alarm.ack, data_log.export, recipe.write, sound.play, mail.send ... - README "call"': 'ランタイムの関数（一覧から選べます）: alarm.ack、data_log.export、recipe.write、sound.play、mail.send など。README の「call」',
  'what the function takes (an alarm, a group, "book,recipe" ...)': '関数に渡すもの（アラーム名、グループ名、"ブック,レシピ" など）',
});
Object.assign(I18N.TEXT_JA, { 'Removed (Ctrl+Z brings it back)': '消しました（Ctrl+Z で戻せます）', 'delete': '削除' });
I18N.PATTERNS_JA.push([/^Delete the driver "(.*)" with its (\d+) row\(s\)\?$/, 'ドライバー「$1」を、割り付けの $2 行と一緒に消しますか？'], [/^Delete the user "(.*)"\?$/, 'ユーザー「$1」を消しますか？']);
Object.assign(I18N.TEXT_JA, {
  'recipe table: choose its recipe book (book)': 'レシピ表: レシピブック（book）を選んでください',
  'What changed against the last commit (Git) or another project file: the screens before and after, and the other changes (saves the project first)':
    '前のコミット（Git）や別のプロジェクトファイルと比べて、何が変わったか: 画面の前と後、それ以外の変更（先にプロジェクトを保存します）',
});
I18N.PATTERNS_JA.push(
  [/^alarm "(.*)": the procedure has no steps \(it is not shown\)$/, 'アラーム「$1」: 対処手順に手順がありません（出ません）'],
  [/^alarm "(.*)": a step of the procedure has neither text nor picture$/, 'アラーム「$1」: 対処手順に、文も写真もない手順があります'],
);
// review 3 (#393): unknown keys, the "set" of a popup, a log group from a trend
Object.assign(I18N.KEYS_JA, { set: '開く前に書き込む値' });
Object.assign(I18N.TEXT_JA, {
  'value': '値', '+ value': '+ 値', 'a widget without "type"': '"type" のない部品',
  'a tag and the value it gets before the popup opens': 'ポップアップが開く前に書き込むタグと値',
  'values written to tags before the popup opens (which unit the popup is for)': 'ポップアップが開く前にタグへ書き込む値（どの号機のポップアップか、など）',
  'New log group for these tags': 'このタグのロギンググループを作る',
  'Enter the tags: then a group can be made for them': 'タグを入れると、それを記録するグループを作れます',
  'Enter the tag: then a group can be made for it': 'タグを入れると、それを記録するグループを作れます',
  'Record {0} in "{1}"': '{0} も「{1}」で記録する',
  'Data log group "{0}" records the tags': 'ロギンググループ「{0}」がタグを記録します',
  'a data log group that records the tags of this widget every second (Logs tab: when and how often)': 'この部品のタグを 1 秒ごとに記録するロギンググループ（いつ、どの間隔で記録するかは「ログ」タブで変えられます）',
  'a data log group that records the tag of this widget every second (Logs tab: when and how often)': 'この部品のタグを 1 秒ごとに記録するロギンググループ（いつ、どの間隔で記録するかは「ログ」タブで変えられます）',
});
I18N.PATTERNS_JA.push(
  [/^unknown key "(.*)" \(ignored by the runtime\)$/, '知らないキー「$1」（ランタイムは無視します）'],
  [/^(.*): unknown style property "(.*)"$/, '$1: 知らないスタイル項目「$2」'],
  [/^unknown widget type "(.*)"$/, '知らない部品の種類「$1」'],
);

// ---- review 4, the low findings (#417): PINs kept with PBKDF2, a project.local.json that came with the folder, files nested too deep
Object.assign(I18N.TEXT_JA, {
  'Settings that came with the folder': 'フォルダーに付いてきた設定',
});
I18N.PATTERNS_JA.unshift(
  [/^"(.*)": the PIN is kept in the older, quick form\. Type it again to keep it in the slow form \(it still works as it is\)$/,
    '「$1」: PIN が古い形（すぐに総当たりできる形）で保存されています。もう一度入力すると、時間のかかる形で保存し直します（今のままでも使えます）'],
  [/^parse error: (.*): its widgets are nested deeper than (\d+) levels \("children"\): the runtime does not build such a screen$/s,
    '読み込みエラー: $1: 部品の入れ子が $2 段を超えています（"children"）。ランタイムはこの画面を作りません'],
  [/^The files were changed, but cannot be read: (.*): its widgets are nested deeper than (\d+) levels \("children"\): the runtime does not build such a screen$/s,
    'ファイルが変更されましたが、読めません: $1: 部品の入れ子が $2 段を超えています（"children"）。ランタイムはこの画面を作りません'],
  [/^JSON: its widgets are nested deeper than (\d+) levels \("children"\): the runtime does not build such a screen$/,
    'JSON: 部品の入れ子が $1 段を超えています（"children"）。ランタイムはこの画面を作りません'],
  [/^parse error: (.*)nested deeper than (\d+) levels$/s, '読み込みエラー: $1入れ子が $2 段を超えています'],
  [/^The files were changed, but cannot be read: (.*)nested deeper than (\d+) levels$/s, 'ファイルが変更されましたが、読めません: $1入れ子が $2 段を超えています'],
  [/^JSON: nested deeper than (\d+) levels$/, 'JSON: 入れ子が $1 段を超えています'],
  [/^not a library file: nested deeper than (\d+) levels$/, 'ライブラリのファイルではありません: 入れ子が $1 段を超えています'],
  [/^project\.local\.json in the folder has (remote viewing \(VNC\) allowed, with a password|settings of remote viewing \(VNC\)) that this device did not set \(the file came with the folder, or was edited by hand\): not used until it is set at System > Remote\. The rest of the file is used; it sets: (.*)\.$/,
    'フォルダーの project.local.json に、この機器で設定していないリモート表示（VNC）の設定があります（フォルダーに付いてきたか、手で書き換えられたファイルです）。システム > リモートで設定するまで使いません。ファイルのほかの設定は使います: $2'],
);
Object.assign(I18N.KEYS_JA, { comm_alarm: '通信が切れたらアラームにする' });
Object.assign(I18N.TEXT_JA, { 'an alarm "No connection: <name>" of its own when the connection is lost for 5 s (critical; needs the Alarms section; in project.json it can be an object: severity, message, delay_ms ...)': '通信が 5 秒切れたら、このドライバーのアラーム「通信できません: <名前>」を出します（重大。アラームの設定が必要です。project.json では severity、message、delay_ms などを持つオブジェクトにもできます）' });
I18N.PATTERNS_JA.push([/^(.*): a lost connection is said nowhere: the "No connection" badge is off and the driver has no alarm for it$/, '$1: 通信が切れてもどこにも出ません: 「通信できません」のバッジを切っていて、このドライバーのアラームもありません']);
// who may operate the target (review 5): the Deploy dialog, the users' problems
Object.assign(I18N.TEXT_JA, {
  'Who may operate the target': 'ターゲットを操作できる人',
  'As this project sets it (as last saved). Users edited on the target stay in effect there. When this gives somebody more than the project the target runs now - a new user, a higher level, another PIN or card, the system settings from a lower level, a login that is easier to get past - the target does not install it by itself: it shows what changes, and a person there presses Install.':
    'このプロジェクトの設定です（最後に保存した内容）。ターゲットで編集したユーザーは、ターゲットでそのまま有効です。ターゲットで今動いているプロジェクトより誰かの権限が広がるとき（新しいユーザー、レベルの引き上げ、PIN やカードの変更、システム設定に必要なレベルの引き下げ、ログインの守りを弱める変更）は、ターゲットは自動では入れ替えません。何が変わるかを画面に出し、その場の人が「入れ替える」を押します。',
  'No users: everybody may operate everything and open the system settings': 'ユーザー管理なし: 誰でもすべてを操作でき、システム設定も開けます',
  'No user is defined: nobody can log in': 'ユーザーが登録されていません: 誰もログインできません',
  'System settings: for everybody, without a login': 'システム設定: ログインなしで誰でも開けます',
  'No corner opens the system settings': '長押しでシステム設定を開く隅はありません',
  'Automatic logout: never': '自動ログアウト: なし',
});
I18N.PATTERNS_JA.push(
  [/^User (.*): level (\d+), PIN and card$/, 'ユーザー $1: レベル $2、PIN とカード'],
  [/^User (.*): level (\d+), PIN$/, 'ユーザー $1: レベル $2、PIN'],
  [/^System settings: from level (\d+)$/, 'システム設定: レベル $1 以上'],
  [/^A card alone logs in up to level (\d+)$/, 'カードだけでログインできるのはレベル $1 まで'],
  [/^Automatic logout: (\d+) s$/, '自動ログアウト: $1 秒'],
  [/^Locked for (\d+) s after (\d+) wrong PINs$/, 'PIN を $2 回誤ると $1 秒ロック'],
  [/^The (.*) corner, held (.*) s, opens the system settings$/, '$1 の隅を $2 秒長押しするとシステム設定が開きます'],
  [/^"(.*)": the PIN is written in the clear in project\.json \("pin"\)\. Type it again here: only its hash is kept then$/,
    '「$1」: PIN が project.json にそのまま書かれています（"pin"）。ここで入力し直すと、ハッシュだけを保存します'],
  [/^"(.*)": the number of the card is written in the clear in project\.json \("card"\)\. Register the card on the device \(System > Users > Register card\): only its hash is kept then$/,
    '「$1」: カードの番号が project.json にそのまま書かれています（"card"）。機器で登録し直すと（システム > ユーザー > カード登録）、ハッシュだけを保存します'],
);

// ---- review 5: a Save loses nothing, unsaved work survives (FR2 - FR5, FR13, FR22)
Object.assign(I18N.TEXT_JA, {
  'About this project': 'このプロジェクトについて',
  'The last Save of this project was stopped in the middle (the designer or the PC stopped). Everything had been written already: the Save was completed now.':
    'このプロジェクトの前回の保存は途中で止まりました（デザイナーか PC が止まりました）。書き込みは終わっていたので、いま保存を完了しました。',
  'The last Save of this project was stopped in the middle (the designer or the PC stopped) before everything was written. The files are as they were before that Save.':
    'このプロジェクトの前回の保存は、書き込みが終わる前に途中で止まりました（デザイナーか PC が止まりました）。ファイルはその保存の前のままです。',
  'The last Save of this project was stopped in the middle, and it cannot be completed now (a file is in use by another program?). Close the other program and open the project again.':
    'このプロジェクトの前回の保存は途中で止まり、いまは完了できません（ほかのプログラムがファイルを使っていませんか）。そのプログラムを閉じて、プロジェクトを開き直してください。',
  'These screen files could not be read. They are shown as empty screens; Save asks before it writes over them. If you have a copy of the files (a backup, Git), close the project, put them back and open it again.':
    '次の画面ファイルは読めませんでした。空の画面として表示しています。保存するときは、上書きする前に確認します。ファイルの控え（バックアップ、Git）があれば、プロジェクトを閉じてファイルを戻し、開き直してください。',
  'This project is open in another designer window as well. The one that saves last writes over the Save of the other: work in one window only.':
    'このプロジェクトは、ほかのデザイナーのウィンドウでも開いています。あとから保存したほうが、もう一方の保存を上書きします。作業は 1 つのウィンドウだけで行ってください。',
  'These whole numbers have more digits than the designer keeps exactly (about 15). They are read rounded, and a Save writes the rounded number:':
    '次の整数は、デザイナーが正確に保てる桁数（約 15 桁）を超えています。丸めて読み込み、保存すると丸めた数を書きます:',
  'not valid JSON': 'JSON として読めません', 'the file is empty': 'ファイルが空です', 'the file is missing': 'ファイルがありません',
  'These files were changed by another program after the designer read them. Saving writes the project as it is here over them; loading the files discards the changes made here.':
    '次のファイルは、デザイナーが読み込んだあとに、ほかのプログラムが変更しました。保存すると、ここでの内容で上書きします。ファイルを読み込むと、ここでの変更は捨てられます。',
  'Save over them': '上書き保存する',
  'Screen files that could not be read': '読めなかった画面ファイル',
  'These screen files could not be read when the project was opened; here they are empty screens (and what was added to them since). Writing them replaces what is in the files now.':
    '次の画面ファイルは、プロジェクトを開いたときに読めませんでした。ここでは空の画面（と、そのあとに足したもの）になっています。書き込むと、いまファイルにある内容は置き換わります。',
  'Save, but leave these files alone': '保存する（これらのファイルは書かない）', 'Write them too': 'これらも書き込む',
  'Unsaved work': '保存されていない作業',
  'a project that was never saved': 'まだ保存していないプロジェクト',
  'A copy of work that was not saved was found for\n{0}\n(kept {1}), but it is damaged and cannot be restored: {2}':
    '保存されていない作業の控えが見つかりました。\n{0}\n（{1} の控え）ですが、壊れていて復元できません: {2}',
  'Keep the copy': '控えを残す', 'Delete the copy': '控えを削除する', 'Discard the copy': '控えを捨てる', 'Open the copy as a new project': '控えを新しいプロジェクトとして開く',
  'Changes that were not saved were found for\n{0}\n(project "{1}", kept {2}). Restore them?':
    '保存されていない変更が見つかりました。\n{0}\n（プロジェクト「{1}」、{2} の控え）。復元しますか？',
  'A copy of work that was not saved was found for\n{0}\n(project "{1}", kept {2}). The files there are not the ones it was made on: they were saved again since, or another project ("{3}") is there now. The copy is not put over them. It can be opened as a new project (Save then asks where to put it; images are not copied).':
    '保存されていない作業の控えが見つかりました。\n{0}\n（プロジェクト「{1}」、{2} の控え）。そこにあるファイルは、控えを取ったときのものではありません。そのあとに保存し直されたか、別のプロジェクト（「{3}」）が置かれています。控えをそのファイルに重ねることはしません。新しいプロジェクトとして開くことはできます（保存するときに場所を聞きます。画像はコピーされません）。',
  'What was being typed': '入力中だった内容',
  'This was being typed when the designer stopped, and its field is not open now. Copy what you need.': 'デザイナーが止まったときに入力中だった内容です。入力していた欄はいま開いていません。必要なものをコピーしてください。',
  'not a copy of a project': 'プロジェクトの控えではありません', 'no project in it': 'プロジェクトが入っていません', 'no screens in it': '画面が入っていません',
  'a screen in it is not a screen': '画面として読めないものが入っています',
});
I18N.PATTERNS_JA.push(
  [/^screen file "(.*)" could not be read \(empty\): it is shown as an empty screen, and Save asks before it writes over the file$/,
    '画面ファイル「$1」が読めませんでした（ファイルが空です）。空の画面として表示しています。保存するときは、上書きする前に確認します'],
  [/^screen file "(.*)" could not be read \(missing\): it is shown as an empty screen, and Save asks before it writes over the file$/,
    '画面ファイル「$1」が読めませんでした（ファイルがありません）。空の画面として表示しています。保存するときは、上書きする前に確認します'],
  [/^screen file "(.*)" could not be read \(not valid JSON\): it is shown as an empty screen, and Save asks before it writes over the file$/,
    '画面ファイル「$1」が読めませんでした（JSON として読めません）。空の画面として表示しています。保存するときは、上書きする前に確認します'],
  [/^"screens" of project\.json has (\d+) entry\(ies\) that are neither a file name nor a screen: kept as they are, ignored by the runtime$/,
    'project.json の "screens" に、ファイル名でも画面でもないものが $1 個あります。そのまま残します（ランタイムは無視します）'],
  [/^"(tags|drivers|scripts)" is not a list$/, '"$1" がリストではありません'],
  [/^a screen file outside the project: (.*)$/, 'プロジェクトの外の画面ファイル: $1'],
);
// Review 5, the boxes of the designer (#434 D-U1 ... D-U10): a Save that failed or is half done, a project that cannot
// be opened, copies of unsaved work that were left behind, the reasons the host gives
Object.assign(I18N.TEXT_JA, {
  'The project cannot be opened': 'プロジェクトを開けません',
  'A box is open with text typed into it that is not in the project yet:': '開いているダイアログに、まだプロジェクトに入っていない入力があります:',
  'Save failed': '保存できませんでした', 'The Save is not complete': '保存が途中で止まっています', 'Try again': 'もう一度保存する',
  'The project was not saved. The changes are still here in the designer.': 'プロジェクトは保存されていません。変更はデザイナーの中に残っています。',
  'Not every file could be written: one of them is in use by another program (a virus scanner, an editor, a tool that copies files?). Nothing is lost: the changes are still here in the designer, and the files that were written stay. Close the other program or wait a moment, then press "Try again".':
    '一部のファイルを書き込めませんでした。ほかのプログラム（ウイルス対策ソフト、エディター、同期ツールなど）がファイルを使っています。変更は失われていません。デザイナーの中に残っていて、書き込めたファイルもそのままです。ほかのプログラムを閉じるか少し待ってから、「もう一度保存する」を押してください。',
  '{0} is the root of a drive: a project is a folder with a name.': '{0} はドライブの直下です。プロジェクトは名前のあるフォルダーに保存します。',
  'The copy of unsaved work could not be written ({0}). If the designer stops now, the changes since the last Save are lost: save the project.':
    '保存していない作業の控えを書き込めませんでした（{0}）。いまデザイナーが止まると、最後に保存してからの変更が失われます。プロジェクトを保存してください。',
  'Unsaved work that was left behind': '残っている、保存されていない作業',
  'Copies of work that was not saved are kept on this PC, and no designer that is open works with them: of a project that was moved, renamed or deleted since, or of a window whose project was never saved. Open one as a new project (Save then asks where to put it; images are not copied), or delete it. "Close" keeps them; a copy that belongs to a project is also offered when that project is opened.':
    '保存されなかった作業の控えがこの PC に残っていて、いま開いているどのデザイナーも使っていません。あとで移動されたか、名前を変えられたか、削除されたプロジェクトのもの、または一度も保存しなかったウィンドウのものです。新しいプロジェクトとして開く（保存するときに場所を聞きます。画像はコピーされません）か、削除できます。「閉じる」を押すと残します。プロジェクトがもとの場所にあれば、そのプロジェクトを開いたときにも控えを戻すか聞きます。',
  'Open as a new project': '新しいプロジェクトとして開く',
  'Delete the copy of "{0}" ({1})? The changes in it are lost.': '「{0}」（{1}）の控えを削除しますか？ 控えの中の変更は失われます。',
  'This copy is damaged and cannot be opened: {0}': 'この控えは壊れていて開けません: {0}',
  'cannot complete the save that was interrupted before (a file is in use?)': '前に途中で止まった保存を完了できません（ファイルがほかのプログラムで使われていませんか？）',
  'project.json is not valid JSON': 'project.json が JSON として読めません',
  'unknown error': '原因不明のエラー',
});
I18N.PATTERNS_JA.push(
  [/^cannot write: (.*) \(read-only; nothing was changed\)$/s, '書き込めません: $1（読み取り専用です。何も変更していません）'],
  [/^cannot write: (.*) \(the path is too long: (\d+) characters, Windows takes 259\) \(nothing was changed\)$/s, '書き込めません: $1（パスが長すぎます: $2 文字。Windows で使えるのは 259 文字までです。何も変更していません）'],
  [/^cannot write: "(.*)" is not a folder \(nothing was changed\)$/s, '書き込めません: 「$1」はフォルダーではありません（何も変更していません）'],
  [/^cannot write: (.*) \(nothing was changed\)$/s, '書き込めません: $1（何も変更していません）'],
  [/^cannot write into (.*) \(nothing was changed\)$/s, '$1 に書き込めません（何も変更していません）'],
  [/^cannot write: (.*?) ?\(in use by another program\? Save again to complete it\)$/s, '書き込めません: $1（ほかのプログラムが使っていませんか？ もう一度保存すると完了します）'],
  [/^cannot replace (.*) \(in use by another program\?\)$/s, '$1 を置き換えられません（ほかのプログラムが使っていませんか？）'],
  [/^cannot create (.*)$/s, '$1 を作れません'],
  [/^cannot copy (.*) \(the path is too long: (\d+) characters, Windows takes 259\): (.*)$/s, '$1 をコピーできません（パスが長すぎます: $2 文字。Windows で使えるのは 259 文字までです）: $3'],
  [/^cannot copy (.*): (.*)$/s, '$1 をコピーできません: $2'],
  [/^parse error: (.*)$/s, '読み込めません: $1'],
);
Object.assign(I18N.TEXT_JA, {
  'These files were changed by another program after the designer read them. Saving writes the project as it is here over them.':
    'デザイナーが読み込んだあとで、ほかのプログラムがこれらのファイルを変更しました。保存すると、ここにあるプロジェクトで上書きします。',
});
// review 5, Q2: a setting that was offered and never used
I18N.PATTERNS_JA.push([/^(.*): "(.*)" among the settings of the driver is not used, and never was: the values the project reads are the ones it always read - remove it \(that changes nothing\)$/,
  '$1: ドライバーの設定 "$2" は使われていません（これまでも使われていませんでした）: プロジェクトが読む値はこれまでと同じです - 削除してください（何も変わりません）']);
// issue #452: the PLC's "jog active" of a held button (held_feedback)
Object.assign(I18N.KEYS_JA, { held_feedback: '押しボタンの返り (PLC)', after_ms: '許す時間 (ms)' });
Object.assign(I18N.TEXT_JA, {
  'Held button: PLC feedback': '押しボタン（寸動）: PLC の返り',
  'the tag of the PLC that says its jog is active (not the tag the button writes): when it stays ON while nobody holds the button, an alarm (critical; needs the Alarms section). Empty: not checked':
    'PLC の「寸動中」を表すタグ（ボタンが書き込むタグとは別）: 誰もボタンを押していないのに ON のままなら、アラームを出します（重大度 critical。アラームの設定が要ります）。空: 確かめません',
  'how long it may stay ON after the button was let go': 'ボタンを離してから ON のままでよい時間',
  'off: not checked, the tag is kept (a site that jogs from another panel too)': 'オフ: 確かめません。タグは残ります（別の操作盤からも寸動する現場向け）',
});
I18N.PATTERNS_JA.push(
  [/^held_feedback: unknown key "(.*)" \(ignored by the runtime\)$/, '押しボタンの返り: 不明なキー「$1」（ランタイムは無視します）'],
  [/^held_feedback: no "tag" \(the tag that says the PLC's jog is active\)$/, '押しボタンの返り: "tag"（PLC の寸動中を表すタグ）がありません'],
  [/^held_feedback: no tag$/, '押しボタンの返り: タグがありません'],
  [/^held_feedback: "enabled" is true or false$/, '押しボタンの返り: "enabled" は true か false です'],
  [/^held_feedback: a tag, or \{ "tag", "after_ms", "enabled" \} \(false: off\)$/, '押しボタンの返り: タグ、または { "tag", "after_ms", "enabled" } です（false: オフ）'],
  [/^held_feedback: the widget is not a held button \(it needs on_press and on_release\): nothing is checked$/, '押しボタンの返り: この部品は押しボタン（寸動）ではありません（on_press と on_release が要ります）: 何も確かめません'],
  [/^held_feedback: the project has no "alarms": the alarm "ON while nobody holds the button" cannot be raised$/, '押しボタンの返り: プロジェクトにアラームの設定がありません: 「誰も押していないのに ON」のアラームを出せません'],
);
I18N.PATTERNS_JA.push([/^held_feedback: not checked: held_feedback with a template parameter \("(.*)"\) - name the tag itself$/, '押しボタンの返り: 確かめません: テンプレートの引数（「$1」）は使えません - タグそのものを書いてください']);
// the heartbeat of a PLC driver (README: Heartbeat)
Object.assign(I18N.KEYS_JA, { heartbeat_tag: 'ハートビートのタグ', heartbeat_ms: 'ハートビートの間隔 (ms)' });
Object.assign(I18N.TEXT_JA, {
  'an int tag the HMI counts up (0, 1, 2 ... 32767, then 0) and writes to the PLC: map it to a word that is written (rw / wo, inside write_ranges). The PLC watches it and drops the jog / held outputs when it stops changing (README: Heartbeat). Empty = no heartbeat':
    'HMI が数え上げて（0, 1, 2 … 32767 の次は 0）PLC に書く int のタグ。書き込むワードに割り付けます（rw / wo、write_ranges の中）。PLC はこれを見張り、変わらなくなったら寸動や押している間だけの出力を落とします（README の「ハートビート」）。空欄 = ハートビートなし',
  'how often the heartbeat counts up': 'ハートビートを数え上げる間隔',
  'the screens have buttons that are held down (on_press / on_release) and no PLC driver has a heartbeat: if the HMI freezes or its connection goes while one is held, only the PLC can drop the output - give the driver a "heartbeat_tag" and let the PLC watch it (README: Heartbeat)':
    '画面に押している間だけ ON にするボタン（on_press / on_release）があり、どの PLC ドライバーにもハートビートがありません: 押している間に HMI が止まったり通信が切れたりすると、出力を落とせるのは PLC だけです - ドライバーに「ハートビートのタグ」を設定し、PLC で見張ってください（README の「ハートビート」）',
});
I18N.PATTERNS_JA.push(
  [/^(.*): heartbeat_tag "(.*)" is a (bool|string) tag: the heartbeat counts 0, 1, 2 \.\.\. \(an int tag\)$/, '$1: ハートビートのタグ「$2」は $3 のタグです: ハートビートは 0, 1, 2 … と数えます（int のタグにしてください）'],
  [/^(.*): heartbeat_tag "(.*)": its limits \(min \/ max\) do not take 0 and 1 - the heartbeat counts 0, 1, 2 \.\.\.$/, '$1: ハートビートのタグ「$2」: 最小から最大までの範囲に 0 と 1 が入っていません - ハートビートは 0, 1, 2 … と数えます'],
  [/^(.*): heartbeat_tag "(.*)": the heartbeat must be a word: a bit never changes - map it to a register \/ word, not a coil or a bit$/, '$1: ハートビートのタグ「$2」: ハートビートはワードに割り付けます。ビットは変わりません - コイルやビットではなく、レジスタやワードに割り付けてください'],
  [/^(.*): heartbeat_tag "(.*)": this driver does not write it - put it in the map of this driver, on a word that is written \(access rw or wo\)$/, '$1: ハートビートのタグ「$2」: このドライバーはこのタグを書きません - このドライバーの割り付けに、書き込むワード（access rw か wo）として入れてください'],
);
// the risky defaults and the advice of #452
I18N.PATTERNS_JA.push(
  [/^(.*): access (.*) is not ro, rw or wo \(it is taken as ro: the value is not written\)$/, '$1: access $2 は ro、rw、wo のどれでもありません（ro として扱います: 値は書き込まれません）'],
  [/^(.*): access "(.*)": write it in small letters \("(.*)"\)$/, '$1: access「$2」: 小文字で書いてください（"$3"）'],
  [/^system_access: hold "(.*)" is not top_left, top_right, bottom_left, bottom_right or none \(it is taken as none: no corner opens the system settings\)$/, 'system_access: hold「$1」は top_left、top_right、bottom_left、bottom_right、none のどれでもありません（none として扱います: どの角もシステム設定を開きません）'],
  [/^the project talks to a PLC and has no users: without users anybody who holds the (.*) corner for (.*) s opens the system settings \(the driver's settings, Deploy, Storage \.\.\.\) - add users where that matters \(Users tab\)$/, 'このプロジェクトは PLC とつながっていて、ユーザーがありません: ユーザーがないと、$v1の角を $2 秒押さえた人は誰でもシステム設定（ドライバーの設定、配置、保存領域 …）を開けます - 必要な現場ではユーザーを追加してください（ユーザー タブ）'],
  [/^the project talks to a PLC and has no users: without users anybody who presses a button with \{ "action": "system" \} opens the system settings \(the driver's settings, Deploy, Storage \.\.\.\) - add users where that matters \(Users tab\)$/, 'このプロジェクトは PLC とつながっていて、ユーザーがありません: ユーザーがないと、{ "action": "system" } のボタンを押した人は誰でもシステム設定（ドライバーの設定、配置、保存領域 …）を開けます - 必要な現場ではユーザーを追加してください（ユーザー タブ）'],
  [/^call: (.*) is an internal function: a project cannot use it$/, 'call: $1 は内部用の関数です: プロジェクトからは使えません'],
  [/^call: (.*) is the same as the action (.*): use the action$/, 'call: $1 は動作 $2 と同じです: その動作を使ってください'],
  [/^textarea on "(.*)", a tag of a PLC: use a data display with "input": true: a textarea writes the tag at every change$/, 'PLC のタグ「$1」につないだ textarea: データ表示に "input": true を付けて使ってください（textarea は変わるたびにタグを書きます）'],
);

// how the parts are connected (#491; model_connect.js, as --check)
I18N.PATTERNS_JA.push(
  [/^(.*?)( "(.*)")?: pressing it does nothing - give it an action \(on_click\), or make it a label$/, '$w1$2: 押しても何もしません - 動作（on_click）を付けるか、ラベルにしてください'],
  [/^(.*?)( "(.*)")?: pressing it does nothing - give it an action, or take its empty on_click out$/, '$w1$2: 押しても何もしません - 動作を付けるか、空の on_click を外してください'],
  [/^tag "(.*)": it is shown \(or used by an alarm\), but nothing gives it a value - map it to a PLC address, add it to "simulation", or write it from an action, a script or a transfer$/, 'タグ「$1」: 表示（またはアラーム）に使われていますが、値の出どころがありません - PLC のアドレスに割り当てるか、シミュレーションに足すか、動作かスクリプトか転送で書いてください'],
  [/^tag "(.*)": it is written, but nothing uses it - show it, use it in an alarm or a data log, map it to a PLC address, or delete it$/, 'タグ「$1」: 書かれていますが、どこにも使われていません - 表示するか、アラームやデータ記録に使うか、PLC のアドレスに割り当てるか、削除してください'],
  [/^screen "(.*)": nothing opens it - make it the start screen, or open it with a goto or popup action \(or from a script\), or delete it$/, '画面「$1」: どこからも開けません - 開始画面にするか、goto か popup の動作（またはスクリプト）で開くか、削除してください'],
);

// the equipment (#491 stage 3; model_connect.js equipmentFindings, as --check)
I18N.PATTERNS_JA.push(
  [/^equipment: a list of \{ "id", "name", "screens", "tags" \}$/, 'equipment: { "id", "name", "screens", "tags" } のリストにしてください'],
  [/^(equipment\[\d+\](?: \([^)]*\))?): an object \{ "id", "name", "screens", "tags" \}$/, '$1: { "id", "name", "screens", "tags" } のオブジェクトにしてください'],
  [/^(equipment\[\d+\](?: \([^)]*\))?): unknown key "(.*)" \(ignored by the runtime\)$/, '$1: 知らないキー「$2」（ランタイムは無視します）'],
  [/^(equipment\[\d+\](?: \([^)]*\))?): no "id" \(letters, digits and _, not the id of other equipment\)$/, '$1: "id" がありません（英数字と _ で、ほかの設備と重ならない名前）'],
  [/^(equipment\[\d+\](?: \([^)]*\))?): id "(.*)": letters, digits and _ only \(the name shown goes in "name"\)$/, '$1: id「$2」: 英数字と _ だけにしてください（表示する名前は "name" に書きます）'],
  [/^(equipment\[\d+\](?: \([^)]*\))?): id "(.*)" is also the id of (equipment\[\d+\])$/, '$1: id「$2」は $3 の id と同じです'],
  [/^(equipment\[\d+\](?: \([^)]*\))?): "name" is a text$/, '$1: "name" は文字列にしてください'],
  [/^(equipment\[\d+\](?: \([^)]*\))?): "tags" is an object \{ "role": "tag name" \} \("fault" may be a list of tag names\)$/, '$1: "tags" は { "役割": "タグ名" } のオブジェクトにしてください（"fault" はタグ名のリストにもできます）'],
  [/^(equipment\[\d+\](?: \([^)]*\))?): tags: fault: a tag name or a list of tag names$/, '$1: tags: fault: タグ名か、タグ名のリストにしてください'],
  [/^(equipment\[\d+\](?: \([^)]*\))?): tags: (.*): a tag name$/, '$1: tags: $2: タグ名にしてください'],
  [/^(equipment\[\d+\](?: \([^)]*\))?): "screens" is a list of screen names$/, '$1: "screens" は画面名のリストにしてください'],
  [/^(equipment\[\d+\](?: \([^)]*\))?): screens: a screen name$/, '$1: screens: 画面名にしてください'],
  [/^(equipment\[\d+\](?: \([^)]*\))?): screens: unknown screen "(.*)"$/, '$1: screens: 存在しない画面「$2」'],
  [/^equipment "(.*)": tag "(.*)" \((.*)\) is shown on no screen - show it, or take it out of "tags"$/, '設備「$1」: タグ「$2」（$3）がどの画面にも表示されていません - 表示するか、"tags" から外してください'],
  [/^equipment "(.*)": screen "(.*)" does not show its running tag "(.*)" - show it there, or take the screen out of "screens"$/, '設備「$1」: 画面「$2」に運転状態のタグ「$3」が表示されていません - その画面に表示するか、"screens" からその画面を外してください'],
  [/^equipment "(.*)": no alarm watches its fault tag "(.*)" - add an alarm with "tag": "(.*)"$/, '設備「$1」: 異常のタグ「$2」を見ているアラームがありません - "tag": "$3" のアラームを足してください'],
);

// the hints whose defaults and ranges are now the table's (schema.js; issue #452, U1)
Object.assign(I18N.TEXT_JA, {
  'database file, relative to project.json': 'データベースファイル（project.json からの相対パス）',
  'oldest rows are deleted above this (0 = unlimited)': 'これを超えたら古い行から削除（0 = 無制限）',
  'how often it reads the log again while it shows now': '「今」を表示している間、ログを読み直す間隔',
  'how often it reads the log again': 'ログを読み直す間隔',
  'how often the curves are drawn again': '曲線を描き直す間隔',
  'how often it reads the log again (0 = only when it is opened)': 'ログを読み直す間隔（0 = 開いたときだけ）',
  'how often it reads the log again (0 = only when an alarm changes)': 'ログを読み直す間隔（0 = アラームが変わったときだけ）',
  // the words of the line the table adds to a tooltip: "default 50 · 1 .. 500 ms"
  default: '既定', on: 'オン', off: 'オフ', 'a whole number': '整数', or: 'または',
});

// the words of ONE check of range, whole number and values (schema.js SCHEMA.valueProblems, as --check says them; #452 U1):
// "<where>: <key> <value>: ..." - the place in front stays as it is
I18N.PATTERNS_JA.push(
  [/^(.*) (\S+) (".*"|\S+): write "(.*)" \(another name of it\)$/, '$1 $2 $3: 「$4」と書いてください（その別名です。機器は同じに扱います）'],
  [/^(\S+) (".*"|\S+): write "(.*)" \(another name of it\)$/, '$1 $2: 「$3」と書いてください（その別名です。機器は同じに扱います）'],
  [/^(.*?)(\S+) (".*"|\S+): write "(.*)" \(the same for the device\)$/, '$1$2 $3: 「$4」と書いてください（機器には同じです）'],
  [/^(.*) is not one of (.*) - the device uses (.*)$/, '$1 は $2 のどれでもありません。機器は $3 を使います'],
  [/^(.*) is not one of (.*) \(it is taken as (\w+)(.*)\)$/, '$1 は $2 のどれでもありません（$3 として扱われます$4）'],
  [/^(.*) is not one of (.*)$/, '$1 は $2 のどれでもありません'],
  [/^(.*) is not a number \((.*)\)$/, '$1 は数ではありません（$2）'],
  [/^(.*) (-?[\d.e+]+): (.*) - the device uses (-?[\d.e+]+)$/, '$1 $2: $3。機器は $4 を使います'],
  [/^(.*) (-?[\d.e+]+): (-?[\d.e+]+) \.\. (-?[\d.e+]+) \(a whole number\)$/, '$1 $2: $3 〜 $4 の整数です'],
  [/^(.*) (-?[\d.e+]+): (-?[\d.e+]+) \.\. (-?[\d.e+]+)$/, '$1 $2: $3 〜 $4 です'],
  [/^(.*) (-?[\d.e+]+): (-?[\d.e+]+) or more$/, '$1 $2: $3 以上です'],
  [/^(.*) (-?[\d.e+]+): at most (-?[\d.e+]+)$/, '$1 $2: $3 以下です'],
);

// one way to simulate values: "simulation"; a sim driver of an older project is offered to move there (#452)
Object.assign(I18N.TEXT_JA, {
  'Move the sim drivers to Simulation?': 'sim ドライバーをシミュレーションへ移しますか？',
  'This project has {0} driver(s) of type "sim". Simulated values are now written under "Simulation" (the "simulation" section of project.json; on the Drivers tab), apart from the drivers.':
    'このプロジェクトには種類「sim」のドライバーが {0} 個あります。シミュレーションの値は、いまはドライバーとは別の「シミュレーション」（project.json の "simulation"。ドライバーのタブにあります）に書きます。',
  'Moving them puts their {0} item(s) into "Simulation", as they are, and takes the sim driver(s) out of the drivers. The values move as before.':
    '移すと、その {0} 個の項目をそのまま「シミュレーション」に入れ、sim ドライバーをドライバーの一覧から外します。値はこれまでと同じに動きます。',
  'The project has no "simulation" yet: it is made.': 'このプロジェクトにはまだ "simulation" がないので、作ります。',
  'The project has no "simulation" yet: it is made, off as the drivers are.': 'このプロジェクトにはまだ "simulation" がないので、ドライバーと同じくオフで作ります。',
  'Nothing is written until you save. The runtime goes on reading sim drivers: leaving them is fine as well.':
    '保存するまでファイルには何も書きません。ランタイムはこれからも sim ドライバーを読むので、このままでもかまいません。',
  'Leave them': 'このままにする', 'Move the items': '項目を移す',
});
I18N.PATTERNS_JA.push(
  [/^(.*): type "(.*)": write "(.*)" \(another name of it\), with "name": "(.*)" \(the name it has now\)$/, '$1: type「$2」: 「$3」と書き、"name": "$4" を付けてください（その別名です。名前はいまのままになります）'],
  [/^(.*): a driver of type "sim": write its items under "simulation" \(the same items\)$/, '$1: 種類「sim」のドライバーです。項目は "simulation" に書いてください（項目は同じです）'],
);
// two drivers of one name (src/check_drivers.cpp; #483: a driver's name is its ID)
I18N.PATTERNS_JA.push(
  [/^(.*): "name": "(.*)" is also the name of drivers\[(\d+)\] - a driver's name is its ID \(its tags, its "No connection" alarm, (\S+), its settings on the device\): give each driver its own "name"$/,
   '$1: "name"「$2」は drivers[$3] の名前でもあります。ドライバーの名前は ID です（タグ、「通信なし」のアラーム、$4、機器に残す設定もこの名前で決まります）。ドライバーごとに別の "name" を付けてください'],
  [/^(.*): no "name", and its type is also the name of drivers\[(\d+)\] - a driver's name is its ID \(its tags, its "No connection" alarm, (\S+), its settings on the device\): give each driver its own "name"$/,
   '$1: "name" がなく、種類名が drivers[$2] の名前と同じです。ドライバーの名前は ID です（タグ、「通信なし」のアラーム、$3、機器に残す設定もこの名前で決まります）。ドライバーごとに別の "name" を付けてください'],
);
// one tag, one device (#483; src/check_drivers.cpp check_tag_devices)
I18N.PATTERNS_JA.push(
  [/^(.*): (\w+)\[(\d+)\]: tag "(.*)" is already in (\w+)\[(\d+)\] \(one tag, one row: give the other row its own tag\)$/,
   '$1: $2[$3]: タグ「$4」はもう $5[$6] にあります（1 つのタグは 1 行だけ。もう一方の行には別のタグを付けてください）'],
  [/^(.*): (\w+)\[(\d+)\]: tag "(.*)" is also in (drivers\[\d+\] \(.*\)): (\w+)\[(\d+)\] - one tag, one device: give each its own tag \(a transfer or a script copies a value from one to the other\)$/,
   '$1: $2[$3]: タグ「$4」は $5: $6[$7] にもあります。1 つのタグは 1 つの機器だけにつなぎます。それぞれに別のタグを付けてください（値を一方から他方へ写すには転送かスクリプトを使います）'],
);
// "overflow" of a panel (#487)
Object.assign(I18N.KEYS_JA, { overflow: 'はみ出し表示' });
Object.assign(I18N.TEXT_JA, {
  'shows the children up to this many px outside the panel, and they can be pressed there; beyond it they are cut. The larger, the more is drawn again. Such a panel does not scroll. Empty: cut at the edge of the panel':
    'パネルの外へこの px まで子を表示し、そこでも押せます。それより外は切れます。大きいほど描き直しが重くなります。このパネルはスクロールしません。空: パネルの縁で切れます',
});
// the point a widget turns around (pivot_x / pivot_y; #487)
Object.assign(I18N.KEYS_JA, { pivot_x: '回転軸 X', pivot_y: '回転軸 Y' });
Object.assign(I18N.TEXT_JA, {
  'the point it turns and grows around (rotation, zoom, animation): px from the left, or 50%. Empty: the centre. An image: on the picture':
    '回転と拡大の軸（回転、拡大率、アニメーション）: 左端からの px、または 50%。空欄は中心。画像では画像の上で測ります',
  'the point it turns and grows around (rotation, zoom, animation): px from the top, or 50%. Empty: the centre. An image: on the picture':
    '回転と拡大の軸（回転、拡大率、アニメーション）: 上端からの px、または 50%。空欄は中心。画像では画像の上で測ります',
  'A pivot is pixels or a percent (50%): left as it was': '回転軸は px の数字か 50% のような割合です。元のままにしました',
  'pivot_x / pivot_y: the widget neither turns nor grows (no rotation or zoom of an image, no rotation or zoom of "animate"): the pivot does nothing':
    'pivot_x / pivot_y: この部品は回転も拡大もしません（画像の回転と拡大率も、アニメーションの回転と拡大もありません）。回転軸は効きません',
  'a keyboard on a screen with no field to type into (a text field, a data display with "input": true, a password field): it is never used':
    'この画面には文字を入力する欄（テキスト入力欄、"input": true のデータ表示、パスワード欄）がありません。キーボードは使われません',
});
I18N.PATTERNS_JA.push(
  [/^(pivot_[xy]): a number \(px\) or a percent \("50%"\) - the centre is used$/, '$1: px の数字か、"50%" のような割合を書きます（今は中心が使われます）'],
  [/^(pivot_[xy]) (.*) is outside (.*) - the device uses (.*)$/, '$1 $2 は範囲 $3 の外です。装置では $4 が使われます'],
);

// Shape and line (#542)
Object.assign(I18N.TEXT_JA, { 'Shape': '図形' });
Object.assign(I18N.KEYS_JA, { shape: '形', rx: '角の丸み (横)', ry: '角の丸み (縦)', fill: '塗り', empty_fill: '空の部分の塗り', fill_from: '満ちる向き', stroke: '線の色', stroke_width: '線の太さ',
  stroke_dasharray: '破線 (線, 間)', stroke_linecap: '線の端', stroke_linejoin: '線の角', marker_start: '始点の印', marker_end: '終点の印' });
Object.assign(I18N.VALUES_JA, { rect: '四角', ellipse: '楕円', polygon: '多角形', butt: '平ら', round: '丸', square: '四角', miter: '尖らせる', bevel: '面取り', arrow: '矢印' });
Object.assign(I18N.KEYS_JA, { write_on: '書くとき' });
// the usability check's settings (#368; model_problems.js usabilityProblems, as --check)
I18N.PATTERNS_JA.push(
  [/^usability: unknown key "(.*)" \(ignored by the runtime\)$/, '使いやすさの点検: 不明なキー「$1」（ランタイムは無視します）'],
  [/^usability: gloves: true or false$/, '使いやすさの点検: gloves は true か false です'],
  [/^usability: "danger" is true or false$/, '使いやすさの点検: "danger" は true か false です'],
  [/^usability: "skip" is a list of rules: small, close, danger, colour, contrast, text$/, '使いやすさの点検: "skip" は規則の一覧です: small, close, danger, colour, contrast, text'],
  [/^usability: skip: (.*) is not a rule \(small, close, danger, colour, contrast, text\)$/, '使いやすさの点検: skip: $1 は規則ではありません（small, close, danger, colour, contrast, text）'],
  [/^usability: an object \{ "touch_mm": \.\.\., "skip": \[\.\.\.\] \}$/, '使いやすさの点検: { "touch_mm": ..., "skip": [...] } の形のオブジェクトにしてください'],
  [/^usability: \{ "danger": true, "skip": \["small"\] \}$/, '使いやすさの点検: { "danger": true, "skip": ["small"] } の形にしてください'],
);
// the usability check in the designer (#368; app_tools.js, canvas.js)
Object.assign(I18N.TEXT_JA, {
  'Check usability': '使いやすさの点検',
  'Check usability: mark where the screens are hard to press or to read (hml_runtime checks the saved project)': '使いやすさの点検: 画面の押しにくい所・見にくい所に印を付けます（保存したプロジェクトを hml_runtime が点検します）',
  'Checking…': '点検中…',
  'Usability: {0}': '使いやすさ: {0}',
  'Usability ({0})': '使いやすさ（{0}）',
  'Usability check': '使いやすさの点検',
  'Not up to date: as of the last Save ({0}) - Save to check again. Click: off': '古い結果です: 最後に保存したとき（{0}）のもの - 保存すると点検し直します。クリック: オフ',
  '{0} found, as of {1}. The list: the problems at the bottom. Click: off': '{0} 件（{1} の時点）。一覧は下の問題から開きます。クリック: オフ',
  'Save the project first: the check reads the saved files': '先にプロジェクトを保存してください: 点検は保存したファイルを読みます',
  'this hml_runtime has no usability check (it is older than the designer)': 'この hml_runtime には使いやすさの点検がありません（デザイナーより古い版です）',
});
// the words of the check itself (src/usability.cpp, as the runtime says them)
I18N.PATTERNS_JA.push(
  [/^(\d+) px \(([\d.]+) mm\) high with the space around it - (\d+) px \(([\d.]+) mm\) to press with a finger$/, '周りも含めた高さ $1 px（$2 mm） - 指で押すには $3 px（$4 mm）'],
  [/^(\d+) px \(([\d.]+) mm\) wide with the space around it - (\d+) px \(([\d.]+) mm\) to press with a finger$/, '周りも含めた幅 $1 px（$2 mm） - 指で押すには $3 px（$4 mm）'],
  [/^(\d+) px \(([\d.]+) mm\) high - (\d+) px \(([\d.]+) mm\) to press with a finger$/, '高さ $1 px（$2 mm） - 指で押すには $3 px（$4 mm）'],
  [/^(\d+) px \(([\d.]+) mm\) wide - (\d+) px \(([\d.]+) mm\) to press with a finger$/, '幅 $1 px（$2 mm） - 指で押すには $3 px（$4 mm）'],
  [/^(\d+) px \(([\d.]+) mm\) high - (\d+) px \(([\d.]+) mm\) to press with a finger; (\d+) px \(([\d.]+) mm\) wide - (\d+) px \(([\d.]+) mm\)( for a widget with a text)?$/,
    '高さ $1 px（$2 mm） - 指で押すには $3 px（$4 mm）。幅 $5 px（$6 mm） - $7 px（$8 mm）'],
  [/^(\d+) px \(([\d.]+) mm\) wide - (\d+) px \(([\d.]+) mm\) for a widget with a text$/, '幅 $1 px（$2 mm） - 文字のある部品は $3 px（$4 mm）'],
  [/^(\d+) px \(([\d.]+) mm\) from (.*) - (\d+) px \(([\d.]+) mm\) between two widgets to press$/, '$3 から $1 px（$2 mm） - 押す部品の間は $4 px（$5 mm）'],
  [/^on top of (.*) - (\d+) px \(([\d.]+) mm\) between two widgets to press$/, '$1 と重なっています - 押す部品の間は $2 px（$3 mm）'],
  [/^(\d+) px \(([\d.]+) mm\) from (.*) - (\d+) px \(([\d.]+) mm\) next to an action that stops, resets or deletes$/, '$3 から $1 px（$2 mm） - 止める・リセットする・消す操作の隣は $4 px（$5 mm）'],
  [/^only its colour follows "(.*)" - add a text or a symbol that changes with it$/, '「$1」に従うのは色だけです - 一緒に変わる文字か記号を足してください'],
  [/^contrast ([\d.]+) : 1 \((#[0-9a-f]+) on (#[0-9a-f]+)\)(.*) - ([\d.]+) or more$/, '明暗の比 $1 : 1（$3 の上の $2）$4 - $5 以上に'],
  [/^contrast not checked: a picture behind the text$/, '明暗の比は測っていません: 文字の後ろに画像があります'],
  [/^contrast not checked: a gradient behind the text$/, '明暗の比は測っていません: 文字の後ろにグラデーションがあります'],
  [/^font (\d+) px \(([\d.]+) mm\) - (\d+) px \(([\d.]+) mm\) or more$/, '文字 $1 px（$2 mm） - $3 px（$4 mm）以上に'],
  [/^cut in ([\w-]+): "(.*)" needs (\d+) px( high)?, (?:it|the .*) has (\d+)$/, '$1 で切れます: 「$2」には $3 px 要ります。あるのは $5 px'],
  [/^cut: "(.*)" needs (\d+) px( high)?, (?:it|the .*) has (\d+)$/, '切れます: 「$1」には $2 px 要ります。あるのは $4 px'],
);
// (#728: the colours of the alarm list and the banner, edited as a list of colours - not as JSON)
Object.assign(I18N.TEXT_JA, {
  'the colours of the rows, to match the project (empty: the built-in ones)': '行の色。プロジェクトの色に合わせるとき（空欄: 組み込みの色）',
  'the colours of the banner, to match the project (empty: the built-in ones)': 'バナーの色。プロジェクトの色に合わせるとき（空欄: 組み込みの色）',
});
Object.assign(I18N.KEYS_JA, { colors: '色' });
Object.assign(I18N.TEXT_JA, {
  'keep the value over a restart and a power cut (a tag of the HMI: a device keeps its own)': '再起動や停電のあとも値を残す（HMI のタグ。装置のタグは装置が値を持つ）',
});

// (texts that had no Japanese, found by tools/i18n_check.js)
Object.assign(I18N.TEXT_JA, {
  '{0} screen(s) changed, {1} other change(s).': '画面 {0} 枚と、ほかに {1} 件の変更があります。',
  '{0} tag(s), {1} cannot be imported': 'タグ {0} 個（うち {1} 個は取り込めません）',
  '{0} chosen': '{0} 個を選択中',
  '{0} more: narrow the filter to see them': 'ほかに {0} 件あります。絞り込むと表示されます',
  '{0} row(s) in {1}': '{1} に {0} 行',
  'Delete the driver "{0}" with its {1} row(s)?': 'ドライバー「{0}」を、その {1} 行ごと削除しますか？',
  '{0} steps': '手順（{0} 件）',
  '(all)': '（すべて）',
  'Lua, e.g.  tag.count = tag.count + 1': 'Lua。例:  tag.count = tag.count + 1',
  'name is empty or already used': '名前が空か、すでに使われています',
  'the lines, at most 8 (empty: every tag of the group); a colour and a name are optional': '線（8 本まで。空ならグループの全タグ）。色と名前は省略できる',
  'first wait before connecting again; doubles up to 5 s, back to this once the PLC was read. Units behind a gateway: also how long one that did not answer a read is left out of the rounds (doubling likewise)':
    '再接続までの最初の待ち。5 秒まで倍に延び、PLC を読めるとこの値へ戻る。ゲートウェイの先の装置では、読み出しに答えなかった装置を巡回から外す時間にもなる（同じく倍に延びる）',
  'a wait after each answer before the next request (0 = none) - for a device or an RS-485 converter that misses a request sent right after its answer':
    '応答を受けてから次の要求を送るまでの待ち（0 = なし）。応答の直後に送った要求を取りこぼす装置や RS-485 変換器のため',
  'first wait before opening the line again (the port failed, or no unit has answered its latest read); doubles up to 5 s, back to this once the line was read. Also how long a unit that did not answer a read is left out of the rounds (doubling likewise)':
    '回線を開き直すまでの最初の待ち（ポートの異常、またはどの装置も直近の読み出しに答えなかったとき）。5 秒まで倍に延び、回線を読めるとこの値へ戻る。読み出しに答えなかった装置を巡回から外す時間にもなる（同じく倍に延びる）',
  'first wait before connecting again; doubles up to 5 s, back to this once the PLC was read': '再接続までの最初の待ち。5 秒まで倍に延び、PLC を読めるとこの値へ戻る',
  'UDP: this side\'s port, fixed (empty = any). For a PLC whose connection names the HMI\'s port; use frame 4e with it': 'UDP: こちら側のポートを固定する（空 = 任意）。接続設定で HMI のポートを指定する PLC 向け。フレーム 4e と組み合わせて使う',
  'FINS/UDP: this side\'s port, fixed (empty = any). For a PLC that answers one port only': 'FINS/UDP: こちら側のポートを固定する（空 = 任意）。決まったポートにしか応答しない PLC 向け',
});
I18N.PATTERNS_JA.push([/^(alarm_list|alarm_banner|alarm_summary): the project has no "alarms" \(Logs, Alarms: tick "record" and add them\)$/,
  '$w1: プロジェクトにアラームがありません（ログのアラームで「記録する」に印を付けて、アラームを足す）']);
Object.assign(I18N.TEXT_JA, { 'the name of the line (empty: the tag)': '線の名前（空 = タグ名）' });
I18N.PATTERNS_JA.push([/^e\.g\. (.+)$/, '例: $1']);
Object.assign(I18N.TEXT_JA, { 'On the screens: {0}': '見つかった画面: {0}' });
Object.assign(I18N.TEXT_JA, { 'Locate hml_runtime': 'hml_runtime の場所', 'Choose the SSH private key': 'SSH の秘密鍵を選ぶ',
  'Choose the hml_runtime built for the target (Linux)': '転送先（Linux）用の hml_runtime を選ぶ', 'Open a project': 'プロジェクトを開く',
  'Save the project': 'プロジェクトを保存' });
// (names of keys a Japanese designer still showed as they are: the colours of the alarm widgets, the drivers' wait, the
// locale's decimal sign, the mail switch)
Object.assign(I18N.KEYS_JA, { send_wait_ms: '応答後の待ち', decimal: '小数点', mail: 'メール', critical: '重大', warning: '警告', info: '情報',
  cleared: '復旧', history: '履歴', history_text: '履歴の文字' });
Object.assign(I18N.TEXT_JA, { 'put right after the number as it is written: " rpm" (a space first) shows 12 rpm, "rpm" shows 12rpm':
  '数値のすぐ後ろに、書いたとおりに付く。「 rpm」（先頭に空白）なら 12 rpm、「rpm」なら 12rpm' });
Object.assign(I18N.TEXT_JA, { 'The last project could not be opened: {0}': '前回のプロジェクトを開けませんでした: {0}' });
Object.assign(I18N.KEYS_JA, { connected: '割り付け' });
Object.assign(I18N.TEXT_JA, { 'Open the driver': 'ドライバーを開く', 'connection status': '接続状態', 'Not connected to a device: a value of the HMI only': '機器に割り付けていない（HMI の中だけの値）' });
Object.assign(I18N.TEXT_JA, { 'the most registers one read asks for (1 = one item a request, as before). More: items whose addresses touch are read together (a gap is never read) - fewer requests, faster with many items. A unit that refuses or does not answer a longer request is read item by item again (said in the system log)':
  '1 回の読み出しで求めるレジスタ数の上限（1 = これまでどおり 1 行に 1 要求）。2 以上: アドレスが続く行をまとめて読む（間のあいたアドレスは読まない）。要求が減り、行が多いときに速くなる。長い要求を断る・答えないユニットは 1 行ずつに戻る（システムログに出る）' });
Object.assign(I18N.KEYS_JA, { read_max: 'まとめ読みの上限' });
Object.assign(I18N.TEXT_JA, {
  'Part of the template "{0}": double-click to open it': 'テンプレート「{0}」の部品です。ダブルクリックで開きます',
  'Open the template "{0}"': 'テンプレート「{0}」を開く',
  'double-click': 'ダブルクリック' });
Object.assign(I18N.TEXT_JA, { 'The {1} text of "@{0}" (the other languages stay). To change the id itself: the "text" field of the property panel': '「@{0}」の {1} の文字を編集します（ほかの言語はそのまま）。ID そのものを変えるときは、プロパティの「テキスト」欄で変えます',
  'Text "{0}" in {1} - the Texts page has every language': '多言語テキスト「{0}」の {1}。すべての言語は「多言語テキスト」で編集します', '{0}: no text yet': '{0}: まだありません' });

// where a tag is used, in "unknown tag "x" (map)" (I18N.where; else the property's or the widget's name)
Object.assign(I18N.WHERE_JA, {
  set: '値を書き込むアクション', toggle: 'オン・オフを反転するアクション', inc: '増やすアクション', dec: '減らすアクション', 'popup set': 'ポップアップを開く前に書き込む値',
  trend: 'トレンド', bar_chart: '棒グラフ', xy_chart: 'XY グラフ', table: '表', filter: '絞り込みのタグ', series: '系列',
  transfer: 'データ転送', schedule: 'スケジュール', scanner: 'バーコード / カードリーダー', equipment: '設備', simulation: 'シミュレーション',
  map: 'ドライバーの割り付け', publish: 'ドライバーの送信', subscribe: 'ドライバーの受信', items: '項目', when: '条件',
  trigger: 'スクリプトのきっかけ', data_log: '変数ロギングのグループ', alarms: 'アラーム',
});
// a data log group's trigger: "tag" is trigger_tag turning on (src/data_log.cpp TagEdge), not a change of a tag (a script's "tag")
I18N.VALUES_IN_JA['data_log.trigger'] = { interval: '一定の周期', change: 'グループのタグが変化したとき', tag: 'トリガータグがオンになったとき', manual: '要求されたときだけ' };
// how a simulated value moves ("square" is not a line cap's)
I18N.VALUES_IN_JA['simulation.mode'] = { sine: '正弦波', triangle: '三角波', ramp: 'のこぎり波', square: '方形波', random: 'ランダム', counter: 'カウンター', cycle: '値を順に', follow: '追従' };
Object.assign(I18N.TEXT_JA, { '(none yet)': '（まだありません）' });
