# Changelog

What changed from one release to the next, for the people who use Tsukuraku. The newest is on top.
The rules for the numbers are in the README ("Versions").

Each release lists, where there is something to say:
**Changed** - what behaves differently and may need a look at your projects or devices (always read this part);
**Added**; **Fixed**; **Security**.

(For contributors: a change is written into a file in changelog.d/, not here - see changelog.d/README.md.)

## Unreleased

Nothing yet: the entries wait in changelog.d/ until the release.

## 0.19.0 - 2026-12-21

The designer is easier to use, found by a sixth round of trying it as a new user and as a daily user: multilingual texts
keep their link when edited on the canvas, a misspelled tag is offered the tag it means, the palette's widgets come big
enough to press, flex layouts say what they do, and more advice matches `hml_runtime --check`.

**Changed**

- Designer: a click on what is inside a button (an icon, a label) selects the button, as with a group; a second click
  selects the widget inside. It selected the label, and Ctrl+C copied the label without its button. A drag moves the button
  whole, and a double-click on a button with its own text still edits the text.
- Designer, a driver's page: the settings that are seldom changed (timeout, reconnect wait, the wait after an
  answer, the size of a read, the word order of every row, routing) are folded under "More settings", which names the ones
  that hold a value and stays open or shut as it was left. The register map comes right after the connection; it began at
  the bottom of a laptop's window. "+ row" of every table puts the cursor in the first field of the new row.
- Designer: switching on "flex" for a panel whose widgets are placed by align / x / y says now how many of them the layout
  ignores (it places them by their order; the places stay in the file and come back when flex is switched off).

**Added**

- `--check` and the designer advise a tag made `"type": "float"` on a Modbus register read as a 16-bit integer (no
  `"dtype"`, or a 16-bit one, and no `"scale"`): a real number of the PLC needs `"dtype": "float"`, a value in tenths a
  `"scale"`. The default stays uint16, so a project reads as before; the designer's map table now shows it as
  "uint16 (default)".
- Designer: "Numeric input" in the widget list, beside "Numeric display": a numeric display with "input" ticked, 48 px
  high, for a setpoint. The filter finds it by "numeric input", "input" or "setpoint" (数値入力, 入力, 設定値). On the canvas a small
  pen at the left now marks a data display that takes input; display-only ones keep their dashed border.
- Designer: the Texts tab has a filter (the ID or a translation in any language) and shows how often each text is used;
  the count opens where. A project with texts in two or more languages has a language list above the canvas, so the
  screen editor shows which language the canvas is in and can switch it.
- Designer: the problem "no write_ranges" of a Modbus driver has a button "Make write_ranges from the map" in the list of
  problems. It fills write_ranges with the coils and holding registers the map writes (rows that are not read-only;
  addresses next to each other become one range), in one undo step.

**Fixed**

- A `comm_badge` widget: a short message over it (the band that says an automatic logout, a note under a field) sent the
  sign and its open lines to the corner of the screen for a moment. The sign stays in its place now; only a popup or
  another window over it sends it to the corner.
- Designer: a "Connection status" widget (`comm_badge`) added from the palette landed mid-screen, over what was there. It
  goes to the top right now - into the header row when the screen has one, as high as the row, else into the top band of
  the screen, beside the widgets there. Dropped at a point, it stays where it is dropped.
- The advice about a widget under the runtime's corner sign (`--check` and the designer) looked only at a screen's own
  template for a `comm_badge`: one in the template's template was missed, and the advice was given anyway. The whole
  chain of templates counts now.
- Designer: a "set", "toggle", "inc" or "dec" action with no tag in a widget's event (as "+ action" adds it) or in the
  scanner's "on_scan" showed no problem, while `hml_runtime --check` reported "on_click (set): no tag". The list of
  problems says it now, in the same words.
- Designer: a project with held buttons (on_press / on_release, a jog) and no PLC driver with a heartbeat now gets the same
  advice as `hml_runtime --check` (give the driver a "heartbeat_tag" and let the PLC watch it). The designer said nothing
  before. The advice opens the drivers page.
- Designer: a widget in a panel with a layout (flex) had no handles to resize it when selected, and a drag from its edge
  selected its neighbours instead. It has the handles at the right, the bottom and the bottom-right corner now; they change
  w / h only (the layout places it). A side whose size `flex_grow` sets has no handle.
- Designer: a panel with `"flex": "row"` (or `"column"`) whose children are longer than the panel said "No problems",
  though the last of them were cut off by the panel. It is advice now, with what to do: `"row_wrap"` / `"column_wrap"`,
  a larger panel, or `"scrollable": true` when the panel is meant to scroll. (`--check` does not measure this.)
- Designer: the status bar showed "x=0 y=0" for a selected widget in a flex panel, although the layout places it and its
  x / y are not used. It shows "placed by flex (3 of 5)" now.
- Designer: choosing a font size in the properties made two undo steps, and one Ctrl+Z left the size in the file as a text
  ("24"). One choice is one undo step now, and the size is kept as a number.
- Designer: a double-click on a label, button or check box whose text is a multilingual text (`"@id"`) showed `@id`, and
  typing replaced it with a plain text: the link to the other languages was lost. The editor now shows and changes the text
  of the language the canvas shows, and the widget keeps `"@id"`. The property panel shows that text under the field.
- Designer in Japanese: words left in English or unclear. A data log group's trigger "tag" reads
  「トリガータグがオンになったとき」 (it was 「タグの変化」, which sounded like "change"); the other triggers and the modes of a
  simulated value have Japanese names too. A problem says where an unknown tag is used in Japanese (「ドライバーの割り付け」,
  「変数ロギングのグループ」, not "map", "data_log"); the advice about the system settings names the corner as 「左上の角」; a
  choice with nothing set shows its meaning in Japanese (「無効にする (disable)」); the Simulation entry of the Drivers list
  shows 「1 項目」 or 「（まだありません）」.
- Designer: a selected screen keyboard drew its band (the field's name, the value typed, the cross, the range) inside its
  height, so the keyboard looked shorter than on the device. The band is drawn now where the device puts it: on top of the
  keys, outside the keyboard's height (below them for a keyboard at the top edge), kept inside the display, dashed because
  it is there only while a value is typed. On a 480 x 320 display a 212 px keyboard takes 276 px with its band.
- Designer: a keyboard on a screen with no field to type into (no text field, no data display with `"input": true`, no
  password field, in the screen or its template) was "no problems". The advice says now that the keyboard is never used.
- Example projects demo and lcd35: the screen "recipes" had a keyboard that was never used (its recipe table brings its
  own); it is gone.
- Designer, Drivers: "+" beside an unknown tag in a row of a driver's map made an int tag whatever the row said. The tag
  now takes the row's type: a coil, a discrete input or a bit address is a bool, a float / real dtype a float, a string
  dtype a string. The note after it says the row already connects the tag, and is shown where it does not cover the row;
  the note after "Add tag" elsewhere points to the Drivers tab (the Tags tab cannot connect a tag).
- Designer: a button, switch, dropdown, text area or password input placed from the palette as it comes
  was too small to press by the usability check (`--check --usability`): a button 40 px high, "Next" 79 px wide, a
  switch 30 px. They come 48 px high now (a button 100 x 48, a switch 96 x 48), the size a finger needs at 130 dpi.
  Widgets already on a screen keep their size.
- Designer: a switch or a slider set higher than it came was drawn with its small knob at the top or in the middle; the
  knob follows the height now, as on the device.
- Designer: a widget copied out of a flex panel (it has no x / y: the layout places it) and pasted on another screen went to
  the top left corner, over a header. It goes where it was drawn now, moved inside the screen or panel it is pasted into.
- Designer: the ready-made buttons of the palette ("Go to a screen", "Back", "System settings", "Login / logout") put
  English words ("Next", "Back") on the HMI of a Japanese project. Their text is now in the project's start language, or
  the designer's language when the project has no languages (Japanese, German and Chinese; English when the project has
  no font, as the built-in font has Latin letters only).
- Designer: "Go to a screen" in a project of one screen went to the screen it is on, and nothing said so. It now has no
  screen until one is chosen, and a button's goto without a screen is shown as a problem, as `hml_runtime --check` does.
- Designer: a new screen named in Japanese (or with spaces) closed the dialog without making the screen, and said "left as
  it was". The name dialog (new screen, rename) now stays open, says what a screen name can be, and offers a free name
  (`screen2`, ...) to take with one click.
- Designer: the list of where a tag is used names each place: the alarm, the data log group, the transfer, the schedule,
  the equipment, the recipe book, the row of a driver's table ("#3 holding:100") and of the simulation. Two alarms on one
  tag both read "Logs / alarms" before. A tag field of a widget (a bind, an action) shows beside it how many places use the
  tag; a click lists them, as the count in the Tags tab does.
- Designer: a click on a widget that comes from the screen's template did nothing and said nothing. It now says which template
  it belongs to (in a nested template, the one it really comes from); a double-click, or right-click > "Open the template",
  opens that template screen with the widget selected.
- Designer: a misspelled tag name ("Level_sp" where the tag "level_sp" exists) was offered only "Add tag", which made a
  second tag that never changes. The list of problems now offers the close tag first ("Use "level_sp"": changes that place,
  one undo step); "Add tag" is the second choice.
- `--check --usability` did not look at the start screen: a widget too small to press there was not said (a project of
  one screen got "0 found").

## 0.18.2 - 2026-12-20

The "No connection" / "Not sent" badge no longer takes the taps of a button in the top right corner: it folds by itself,
and a new `comm_badge` widget gives it a place of the project's choosing. A keyboard always comes up inside the display.

**Changed**

- The "No connection" / "Not sent" badge folds by itself on the project's screens too, 10 seconds after it opened; the
  symbol in the corner stays and says it on. Opened by something new (or after `comm_warning_reopen_min`), its lines
  took the next tap meant for a button in the top right corner. Nothing to do: a tap on the symbol opens it again.

**Added**

- A `comm_badge` widget ("Connection status" in the palette) gives the "No connection" / "Not sent" badge a place on a
  screen of the project, e.g. in a top band: the folded symbol is drawn in it and the lines open under it, so the top
  right corner stays free for a button (#722). A screen without one keeps the corner badge; `--check` and the designer
  advice about a widget under the corner name the new widget.

**Fixed**

- Designer: a keyboard on a screen or a panel with `"flex"` was drawn in the flow, after the widget before it, and
  pushed the next ones down. It is drawn where it is aligned now, over the screen, as the device shows it since 0.18.1.
- A keyboard placed outside the display (below the end of a long screen, `"y": 600` on a display 480 high) came up out
  of reach since 0.18.1, which keeps a keyboard in its place while the screen scrolls. It comes in by as much as it was
  out now.

## 0.18.1 - 2026-12-20

Fixes from the review of 0.18.0: the keyboard on a screen with `"flex"` comes up at the bottom of the display (its OK key
was out of reach), and the designer's Tags tab, problem list and start are easier to read in Japanese and more exact.

**Fixed**

- Designer: a Modbus `read_max` or a `send_wait_ms` outside its range (`300`, `0`, `2.5`) was said by `--check` only. The
  designer's problem list says it too now, in the same words.
- Designer: a tag that got another name stayed under its old name in the `"from"` of the tags made from it, and the
  problem list then had "no tag" problems. The `"from"` follows the new name now, and the Tags tab counts it as a use.
- Designer: when the project used last could not be opened at the start, its lock stayed, and another designer window
  then said it was open in another window. The note that it could not be opened came at every start; it comes once now.
- Designer, Tags tab: in the "connected" column an OPC UA server that gives all the tags came first and pushed the
  device's address out of the narrow cell. A device's own rows come first now, and the cell's tooltip lists all of them.
  A status tag is named in the designer's language ("接続状態" in Japanese, it was "status").
- Designer in Japanese: a problem or an advice about a kind of widget began with its key in English
  (`alarm_banner: プロジェクトにアラームがありません…`, `button "A": 押しても何もしません…`). It begins with the name the
  palette uses now (アラームバナー, ボタン).
- Manual and designer, Modbus RTU / ASCII: `timeout_ms` says now that it has to be longer than the slowest answer of the
  units - an answer that comes later can be taken for the answer to the next request (RTU and ASCII frames carry no
  transaction id). It was said only at the end of a long paragraph.
- A keyboard on a screen with `"flex"` (its own, or the one given to a screen with a field to type into) came up after
  the last widget, below the display, and its OK key could not be pressed. It comes up where it is aligned now, over
  the screen, as on a screen without `"flex"`.

## 0.18.0 - 2026-12-20

Drawing in the designer is easier: snapping to neighbours while resizing, groups ("Group into a panel"), Undo that
works while a field has the focus, the type of a widget changed in place, Try values that can press buttons, and a Tags
tab that says where each tag is connected. A numeric display no longer jitters while it counts, and Modbus can read
rows whose addresses touch with one request (`read_max`, off by default). **Read "Changed" before you update**: a
screen with a field to type into and no `keyboard` gets one by itself; the words the alarm, log, recipe and trend
widgets show by themselves follow the language of the system screens; and `--check --render` draws on a clock of its
own (the same picture at every run, `--at` 1000 by default).

**Changed**

- `hml_runtime --check --render`: the check runs on a clock of its own that moves only as the check goes on. The same
  project draws the same picture at every run (charts, simulations, `math.random` of the scripts, log views), and a
  check no longer waits `--at` for each screen (lcd35: 15 s before, under 1 s now). With `--time`, what the logs record
  and `os.time` / `os.date` of the scripts are at that time too. Nothing to change in projects (#800).
- CI: the comparison with the previous release runs against v0.17.0.
- Designer: a widget added by a click in the widget list goes to the free spot nearest to the middle of the view, where
  it covers nothing that is drawn. It was put in the middle, over what was there. A screen without such a spot: the
  middle, as before.
- Designer: a widget added by a click goes into the selected panel only when it fits in it; else into the panel (or
  screen) around it. Panel clicked three times made three panels each inside the one before, as big as it and cut;
  now they stand side by side. In a panel, too, it goes to a free spot (labels were put at 10,10 / 22,22 / 34,34, over
  each other).
- Designer: the Alarms of the Logs page show the table first, with their settings (acknowledge, shelve, flood, the
  database) folded under it. A new row has a name, "greater than" and no tag yet (it was the first tag with "true": an
  alarm whenever the tag was not 0), is scrolled into view with its name to type; choosing an on / off tag makes it
  "true". The name, value and message fields are wide enough to read.
- Designer: a drag from the background of a panel with widgets in it, when the panel is not selected, draws a
  rectangle that selects widgets in it, as on the screen's background. It moved the panel: a big background panel
  went away under the mouse with all in it. A click selects the panel; once selected, a drag moves it.
- Designer: a widget that shows a tag and has none yet (a new bar, a numeric display, a lamp) has its Bind section
  open, and the field of a new bind says a tag name can be typed there (a new one too). It was folded, and the field
  of a new project offered an empty list.
- Designer (Japanese): a button's "checkable" is 「押すたびにオン・オフ」 and the action "toggle" is
  「タグのオン・オフを反転する」. They were 「トグル動作」 and 「反転する」, side by side, and read as the same thing.
- Designer: Ctrl + click (or Shift + click) on a widget of another panel starts a new selection, as before, and now says
  so: the widgets selected before were dropped without a word.
- Designer: once a panel is selected, a drag anywhere inside it moves the panel. It took the widget under the mouse and
  moved that out of its place, so a full card could be moved only by its few pixels of padding. A click inside it
  without a drag still selects the widget there.
- Designer: a widget dragged on the canvas goes into a panel only when it fits in it, whole. A card moved over another
  card of its size went into it (its middle was over it) and was cut. While dragging, the panel it would go into says
  so: "Into this panel (Alt: not)" - Alt keeps it out, as before.
- Designer: Esc selects the panel the selected widget is in (again: the panel around it; on the screen itself: none).
  A panel filled with its widgets could hardly be clicked. Several widgets selected: Esc clears them, as before.
- Designer: a click on a widget of a group (made by "Group into a panel") selects the group, and a drag moves it
  whole; once the group is selected, a click selects the widget in it. A drag took one widget out of the group.
  "Ungroup" works with a widget of the group selected too. The group is marked in the file as
  `"designer": { "group": true }` (read by the designer only). A group whose widgets are all deleted or taken out
  goes (an invisible panel stayed and took the clicks); with one widget left, the widget takes its place.
- Designer: what the device does not show - a hidden widget, one whose visible binding is false with the values tried,
  the keyboard - is no longer drawn faint over the screen (the keyboard covered half of it; two labels of one place
  read as one). Select it in the tree to see it.
- Designer: with a grid on, an arrow key moves the selected widgets to the next line of the grid (Shift: 1 px), and
  Ctrl+D puts the copy one grid step away. Arrows moved by 1 px (two presses: x 296 to 298, off the grid) and a copy
  went 10 px away. Without a grid: as before.
- Designer: a thin line on the canvas can be clicked a few pixels beside it (a 2 px line at 75 % was 1.5 px to hit),
  and Shift while drawing a line or a polygon puts the next point straight across, straight down or at 45 degrees from
  the one before.
- Designer: presses of an arrow key one after another (under a second apart) are one step of Undo. Moving a widget 5 px
  with the arrows needed 5 Undo to take back.
- Designer: started without a project, it opens the project used last (the first of Recent projects); one that is gone
  or cannot be read gives an empty project and a short note, as before.
- Designer: the ▲ ▼ buttons over the tree say what they do on the canvas: "One step back" (up in the list: drawn under
  the widget after it) and "One step forward". "Move up" read as "to the front", which is the other way round.
- Designer: Paste in the right-click menu of the canvas puts the widgets where you clicked (their top left corner at the
  pointer). It put them where they were copied from, far from the click. Ctrl+V still pastes in the same place.
- Designer: Preview draws the screen with the values tried in Try values (it showed the init values, so the canvas and
  the preview could not be compared). The runtime draws it as `--check --render` does: nothing runs and nothing connects,
  so Preview no longer asks "Start this project?".
- Designer: resizing a widget snaps the moved edge to an edge or the middle of a neighbour, or to the edge of the panel
  or screen it is in, and shows a guide line - as moving it does. A header resized to 3 px short of the screen's edge
  stayed 796 wide. Alt: freely.
- Designer: deleting a screen that buttons, schedules, templates or scripts open or use says how many places do so.
  The question named only the screen, and afterwards those places pointed at a screen that was not there.
- Designer: the value of a "set" action is kept as its tag takes it: true / false for a bool tag (from true, on, 1 /
  false, off, 0), a number for a number tag. It was always kept as text ("false", "0"); the device read it right, but
  a value the tag cannot hold ("abc" for a float tag) went unsaid. Such values are now listed as problems, as
  `--check` lists them.
- Designer: a moved or resized widget snaps to the others within 5 px of the view but at most 4 px of the screen: at
  a fitted 45 % it was 11 px, and small moves could not be made. The widget it snapped to is outlined, and the status
  line says that Alt + drag does not snap.
- Designer: Shift + click in the widget tree selects the widgets from the one selected to the one clicked, as in a
  list of files (it added one, as Ctrl + click does). Ctrl + click still adds or takes out one.
- Designer: the Try values panel can be moved by its head and folded (▾). It covered the top right of the canvas, and the
  widgets and handles there could not be reached. It opens again where it was put.
- Designer: Ctrl+Z / Ctrl+Y work while a field has the focus, once what is typed is taken (Enter, a select, a check
  box): they undo and redo the edit, as on the canvas. They did nothing there. While typing they undo the typing, as
  before.
- Designer: the unit of a numeric display says that it is put right after the number as it is written (" rpm" with a
  space first shows 12 rpm, "rpm" shows 12rpm).
- Designer: zoom + / - (and Ctrl + / Ctrl -) go by the usual steps (50, 67, 75, 100, 125, 150 % ...) around the
  selected widget, and a click on the % gives 100 %. They went by x 1.25 from the fitted zoom (45, 56, 70, 88, 110 %:
  100 % could not be had) around the corner, and the selected widget went out of view.
- Runtime: a screen with a field to type into and no `keyboard` gets one by itself (at the bottom, the whole width, as
  the designer's palette places it). Before, a press on the field only selected its text, and nothing said that a
  keyboard was missing; put a `keyboard` on the screen to choose another place or size. A popup with a field still needs
  its own.
- System > Date and time: the date and the time are chosen on rollers (year, month, day / hour, minute), as
  `datetime_input` does - they were typed on the text keyboard, with "-" and ":" to find (#805).

**Added**

- For contributors: the fake devices of the comparison with the previous release (`tools/compare`) have the plan steps
  `cut` / `whole`: every answer goes out cut off half way (its header says the whole length, the rest never comes, the
  connection stays). Scenarios `mb_cut`, `slmp_cut`, `fins_cut`, `s7_cut`, `enip_cut` use them, and `mb_long_short` has a
  Modbus device that answers a longer read with fewer registers (#801). All are the same as 0.16.0.
- For contributors: the fake SLMP, FINS and S7 devices of the comparison with the previous release (`tools/compare`)
  refuse a read longer than a PLC takes (SLMP more than 960 words: end code C051; FINS more than 999 words: 1104; S7 an
  answer longer than the PDU length: header error 8500), and scenarios `slmp_maxlen`, `fins_maxlen`, `s7_maxlen` read
  exactly the most one request may carry and one word more (#801). All are the same as 0.16.0.
- For contributors: the comparison with the previous release (`tools/compare`) has scenarios of a FINS, S7 and
  EtherNet/IP PLC that stops answering for a while (`fins_noanswer`, `s7_noanswer`, `enip_noanswer`) and of one whose
  answers carry another request's number - SID, PDU reference, sender context (`fins_other_answer`, `s7_other_answer`,
  `enip_other_answer`), with an inc pressed before, during and after (#801). All are the same as 0.16.0.
- CONTRIBUTING.md: issues in English or Japanese, building and testing, what a pull request needs (one change, the
  changelog piece, README en / ja line-parallel, the table of keys) (#191).
- For contributors: the workflow "Coverage" reports the line and branch coverage of `src/` by the unit tests, file by
  file (gcovr), once a week and by hand. A report, not a gate (#802).
- Designer: a tag field (an action's tag, a bind's tag) with a name the project has no tag of has a "+" beside it that
  makes the tag, of the type its uses ask for. It could be made only from the problems list or the Tags tab.
- Designer: Alt + click selects the widget under the one selected at that point (again: the next one below, then round
  from the top). A widget behind another could be reached only in the tree.
- Designer: the type of a widget can be changed in the head of its properties (a label into a text display, a button into
  a switch). Its place, size, name, styles, events, access and the binds the new type acts on stay; what the new type
  does not have is taken out and said (Undo puts it back). It had to be deleted and made again, by hand.
- Designer: Duplicate (Ctrl+D) of a copy just made and moved puts the next copy as far again: a row of blocks is
  duplicate, move it into place, then Ctrl+D, Ctrl+D. Each copy came 10 px off and was moved by hand.
- Designer: "Duplicate with tag numbers + 1" (right-click menu, Ctrl+Shift+D): the copy's binds, actions and
  conditions take the next tag (tank1_level -> tank2_level); it says which of them the project has no tag of yet.
  The copies of a block were bound again by hand.
- Designer: in a panel with a layout (flex) a widget can be dragged before or after the others on the canvas; a line
  shows where it goes. It did nothing and said nothing. Dragged out of the panel it stays, and a note says how to take
  it out (⇤ above the tree, or the tree).
- Designer: "Group into a panel" and "Ungroup" in the right-click menu. Group puts the selected widgets into a new panel
  of their size, with no background, border or padding, so nothing moves; Ungroup puts the widgets of a panel back into
  its parent, where they are drawn. Several widgets could be put into a panel only one by one, or in the tree.
- Designer: the right-click menu of the canvas has "One step forward" and "One step back", and with several widgets
  selected the align and space-out commands. They were only in the tree's buttons and in the properties.
- Designer: a click on a widget in the Preview picture closes it and selects that widget on the canvas. Going from "this
  looks wrong in the preview" to the widget meant closing it and finding the widget by eye.
- Designer: with several widgets selected, the properties have the tag they show (one type that shows a tag), X and Y,
  and the type, for all at once (one undo step). Twelve tanks were bound again, or changed, one by one.
- Designer: the Tags tab has a column with where each tag is connected (the driver and its address, e.g.
  "plc1: holding:100", an MQTT topic, an OPC UA server); a click on it opens that driver. "—": a value of the HMI only.
- Designer: the border between the widget tree and the properties can be dragged (double-click: back). The tree was a
  third of the side panel: 9 rows of a screen with 75 widgets.
- Designer: "Operate" in Try values. While it is on, a click on the canvas presses a button (its set / toggle / inc /
  dec actions), flips a switch or a checkbox, and moves a slider or an arc, with the values tried; nothing is edited.
  A click selected the widget, and a drag on a slider moved the whole slider.
- Designer: a "Vertical bar" beside the bar in the palette (24 x 150). A bar is upright when it is higher than wide -
  as a tank level is - and nothing said so: it came 200 x 10, lying.
- For contributors: fuzz targets for what the devices answer (`tests/fuzz`: Modbus RTU / ASCII, FINS, SLMP, S7,
  EtherNet/IP), libFuzzer with AddressSanitizer and UndefinedBehaviorSanitizer: built with `-DHML_FUZZ=ON` (clang), run
  every night by the workflow "Fuzz". Every build runs each target over its seeds and the inputs that once broke it
  (`hml_tests`) (#798).
- For contributors: a fuzz target for a project's Lua code (`fuzz_lua`: compiled and run in the runtime's sandbox, with
  its time limit), in the nightly workflow "Fuzz" and, over its seeds (the Lua code of `projects/`), in every build (#798).
- For contributors: a fuzz target for what a Modbus TCP device answers (`fuzz_modbus_tcp`: the driver itself, its rounds,
  writes, transaction ids and late answers, over a stream of the input's bytes), in the nightly workflow "Fuzz" and, over
  its seeds, in every build (#798).
- For contributors: a fuzz target for a project.json (`fuzz_project`: checked as `--check` does, loaded, every screen
  built and shown, unloaded), in the nightly workflow "Fuzz" and, over its seeds (the projects of `projects/` and
  `tests/compare/` with their screens written in), in every build (#798).
- For contributors: every screen of the projects in `projects/` is drawn by `hml_runtime --check --render` and compared,
  pixel for pixel (a colour channel may differ by 2 of 255: the rounding of MSVC and gcc), with its picture in
  `tests/golden/` (test `hml_runtime_golden`). A difference leaves a picture with the changed pixels in magenta (a CI
  artifact); `tools/update_goldens.sh` draws the pictures again (#800).
- The on-screen keyboard has the letters in the order German users know (QWERTZ: y and z change places) when the system
  screens are in German; else QWERTY as before (#191). The letters with accents stay behind the key äé.
- Modbus TCP / RTU / ASCII: `read_max` - rows whose addresses touch are read with one request of up to that many
  registers (default 1: one request per row, as before). A gap is never read. A unit that refuses, does not answer or
  answers short a longer request goes back to one row a request by itself, and the system log says so; a unit that was
  away is read with merged requests again once it answers.

**Fixed**

- Designer: a widget with max not above min (a bar of 100 .. 0, a numeric display of 0 .. -5) is listed as a problem.
  The designer said "no problems". `--check` says it for a numeric display too (for the others it did already).
- `--check --render` (and the designer's preview picture): with the clock of the check (new in this release) the
  picture was the first 200 ms of the project - an alarm raised by an initial value was not there yet, a log view
  showed "...". The project now runs 3 s of its start before the first picture, and `--at` is 1000 by default.
- `--check`: a colour the runtime cannot read in a style (`style.bg_color: "lightblue"`, `style_pressed.text_color: "#12"`)
  or in a widget (`needle_color`) was not said, and the device drew a colour of its own. It is a problem now, as in the
  designer.
- Designer: "+ bind" bound the first tag of the list at once, and offered every kind of bind on every widget ("options" on a
  label, "src" on a button). It now opens an entry that is written when a tag is chosen, and offers only the kinds the
  widget acts on and no other entry has.
- Designer: a widget added from the palette while a group was selected, or dropped inside a group's box, went into the
  group (a click then took it with the group). It goes beside the group now.
- Designer: a widget as wide as its container (trend, table, alarm list, log view, recipe table) added by a click goes
  where it covers nothing, or the least it can. Its free spot was looked for as if it were 120 px wide, and it was put
  over what was on the screen.
- Designer: the alarm banner and the alarm list on the canvas showed sample alarms also while values were tried: a
  tank level tried at 95 changed nothing. With Try values they show the alarms whose condition holds with the values
  tried ("No alarms" when none does).
- Designer: an alarm list, banner or summary in a project whose alarms are not turned on (Logs, Alarms: "record") is
  now listed in the problems, as `--check` says it; the problems said nothing.
- Designer: a rectangle dragged on the background with Shift or Ctrl started a new selection, and what was selected before
  was lost. It adds to the selection now (as a Shift / Ctrl click does).
- Designer: the tag field of a bind with a "+" beside it (a tag not made yet) was 38 px wide: "t" of tank_level. The
  kind takes only its own width now, and the tag the rest.
- Designer: the canvas drew texts in another font than the device (Montserrat was named but not there, so Windows put
  Segoe UI in its place): texts were 14-27 % narrower, and what was lined up by the mouse overlapped or was cut on the
  device. The canvas draws with Montserrat now (it comes with the designer), or with the project's font file when the
  project has one, as the device does.
- Designer: dragging a widget out over the edge of the screen moved the whole screen in the view (about 10 px), under
  the mouse. The screen stays where it is now.
- Designer: the canvas did not show what the device starts with. A bar, a slider, an arc or a meter bound to a tag was
  drawn at 40 % (not at the tag's init), a numeric display showed "0.0", an unbound bar was 40 % full (the device shows
  it empty) and a lamp with no "on" was lit (the device has it off). They are drawn as the device starts now.
- Designer: a colour field takes only what the device can draw: "#rrggbb", "#rgb" or a palette name (red, blue_grey,
  ...), and "none" for a shape's fill and stroke. Anything else (navy, #12, rgb(255,0,0)) is refused with a note. It
  was kept without a word, and the device drew its own colour. Such colours already in a project are listed as
  problems.
- Designer: the titles of the system's file dialogs (open and save a project, locate hml_runtime, choose an SSH key) are
  in the designer's language; they were always English.
- Designer: a click on a widget moved it when the hand shook by a pixel between press and release (and made an undo
  step). A move starts 4 px away from the press now.
- Designer: a widget placed by a tried value (bind x / y with Try values on) stayed still when it was dragged, while its
  place in the project moved unseen, even off the screen. It follows the mouse now, and a note says that its place
  follows the tag while values are tried.
- Designer: a widget the device does not show now ("hidden", or a visible binding that is false) could not be seen or
  clicked on the canvas, so other widgets were put over it unseen. A dotted box shows where it is, and a click there
  selects it.
- Designer: importing a driver's map with "Also make the tags that are not in the project yet" made a tag `int` even
  when its row has a scale or offset with a fraction (0.1): the fractions were cut off. Such a tag is now a `float`.
- Designer (Japanese): the names of a few properties were shown as their keys: the colours of the alarm widgets
  (critical, warning, info ...), a driver's send_wait_ms, the locale's decimal, the mail switch.
- Designer (Japanese): the bind kind "visible" was shown untranslated, and the reset button of Try values was called
  「元に戻す」, the name of Undo. They are 「表示」 and 「初期値に戻す」 now.
- Designer (Japanese): some texts were shown in English - the hints of the retry waits of PLC drivers, of the UDP
  port, of a trend's lines, the counts of the tag import and of a filter, the question when a driver is deleted.
  They are in Japanese now.
- Designer (Japanese): the severities and conditions of alarms, a slider's "write on" and the notes of the system
  tags were in English, and the status line called a bar 「棒」 where the palette says 「バー」. They are in Japanese and
  named alike now.
- A widget the designer marks (locked, hidden, a group) was a problem: `unknown key "designer"`, in the designer's
  problems list and in `hml_runtime --check`. The runtime passes the key over, and it is no longer a problem.
- Designer: a line took the clicks in the whole box round it, so a tank or a label inside an L-shaped pipe could not be
  clicked, and a selection box could not be started there. Only the line itself (and a few pixels beside it) is clicked now.
- Designer: a line written at 0, 0 with its points where it is drawn (as AI and the demo write pipes) counted as a box
  from the corner of the screen to its points: a box select took pipes far away, grouping made a panel from the corner,
  align left sent everything to x 0, a paste at the pointer put the corner there and snapping caught the unseen edges.
  These now take the box of the points.
- Designer: the wide band round a line that takes its clicks covered small widgets at its ends: a click on a valve
  lamp at the end of a pipe selected the pipe. Beside the line as drawn, a widget under the pointer wins now; the band
  has square ends.
- Designer: a line changed to another type of widget went to the top left of its box (0, 0 for a line drawn on the
  screen). It stays where the line was drawn, of the size of its points.
- Designer: a new event or action started as "set" on the first bool tag of the project, else on its first tag - a new
  button on a tank screen wrote 0 to the measured level unless the user saw it. It starts with no tag now.
- Designer: letters typed, pasted or put in by an input method into a number field (x, y, a tag's minimum ...) emptied
  the field without a word, and the empty field was taken as "cleared": a widget jumped to x 0. Such text is not let in
  now ("Not a number: left as it was"); full-width digits of a Japanese input method are taken as the number.
- Designer: a numeric display from the palette no longer has `decimals: 1`: an `int` tag showed "0.0". Without
  `decimals` a value is shown as its tag has it (an `int` as a whole number, a float scaled by 0.1 as 63.4).
- Designer: Try values "Operate" - a slider dragged (not only clicked) always ended at its maximum, and the selection
  handles stayed over the widgets, covering a slider's knob or a small lamp and taking the click.
- Designer: names in the widget list were cut ("Numeric dis...", even in a 1920 px window; "スライ..." and "数値..." on a
  laptop). A name that does not fit goes on a second line now, and up to 1360 px the list is one column.
- Designer: Paste on a panel the widgets do not fit in (a right click on a footer bar) put them into it, cut off, with
  nothing said. They go into the panel round it or on the screen now, with a note; a paste into a panel says so.
- Designer: a widget pasted into a panel kept its x and y: a button copied at x 600 and pasted into a 200 px card was
  outside it, cut and not seen (only the tree had it). What would be outside the box it goes into is moved in now, the
  pasted widgets together.
- Designer: a widget pasted into a popup or a panel with no height of its own (a numeric display) is kept inside it by
  the size it is drawn at. It was taken as 20 px high and hung out of the popup's box.
- Designer: Recent projects show each project's title (they showed its folder name, "pump" for 「ポンプ場」).
- Designer: resizing a widget placed from the right, the bottom or the middle of its parent ("align": "bottom_right",
  "center", ...) moved the other edge, and the handle held stayed put. The edge held follows the mouse now.
- Designer: the "not saved" mark made the Save button wider: the toolbar wrapped and Run jumped to the next line, where
  a habitual click on Deploy hit it. The room of the mark is always kept.
- Designer: in the list of screens, the duplicate / rename / delete buttons came up on the row the pointer was over,
  where its name had been: a click to open a screen duplicated it. They are on the open screen's row only now.
- Designer: a screen name with letters other than A-Z, digits, _ and - (for example in Japanese) is refused with a note
  that says what can be used. It was turned into underscores without a word ("タンク監視" became "_____").
- Designer: a selected widget was drawn in front of all the others. It hid the widgets over it and took their clicks
  (a click on a bar over a selected tank moved the tank), and "Send to back" showed nothing until it was unselected. It
  stays in its place of the order now; its handles show where it is.
- Designer: the empty project it starts with was shown at 100 %: on a laptop the right side of its 800x480 screen was
  cut. It is fitted to the window now, as after New and Open.
- Designer: renaming a tag to the name of another tag is refused with a note. It was taken: two tags had one name, and
  what used the old name pointed at a tag that no longer existed.
- Designer: in a window 1180 to about 1700 px wide (a laptop) the project's name in the toolbar was squeezed to "N..."
  and looked like a broken button. It keeps a width it can be read at now; the buttons after it go to the second line.
- Designer: a widget dragged in the tree into another panel, or out of one, kept its x / y and jumped by the panel's
  place (out of a group, to the screen's top left). It stays where it is drawn, as with ⇤ / ⇥.
- Designer (Japanese): the name of a trend's line was labelled 時刻の書式 (the time format of a bar chart, which has a key
  of the same name). It is now 表示名, with a hint; the bar chart's field keeps 時刻の書式.
- Designer: the Try values panel stayed in the old language when the language of the designer was changed.
- Designer: a tag bound while Try values was open got no row in it; to get one the panel had to be closed and opened,
  which dropped every value tried. The panel takes the new tag at once and keeps the values.
- Designer: the Try values panel was 230 px wide: in Japanese its title broke after each letter and the buttons
  wrapped. It is as wide as its head and rows now (up to 420 px).
- Designer: Try values listed only the tags bound to the widgets of the screen: a button that sets a tag nothing shows
  was pressed in Operate and nothing was seen to change. The tags the screen's actions write are listed too.
- Designer: a bind's "two way" box showed off on a slider, which writes its tag by default, and unticking it could not
  stop the writing. It shows what the runtime does now, stores false when unticked, and is shown only where the widget
  can write (not on a bar, a lamp or a display).
- Designer: undoing the delete of a screen brings its tab back where it was. The screen came back only in the list of
  the other screens.
- Designer: the usability check's findings in the problems name the screen and the widget as the tree does (they said
  "/children/2"), and its button's tooltip says on which screens the findings are.
- Designer: the write ranges of a driver are called the same everywhere in Japanese (書き込みを許す範囲: the field, the
  problems, the manual); the problem says that an empty one still writes, and the field shows an example of the
  driver's addresses instead of "a, b, c".
- Runtime: a numeric display no longer jitters while its value counts (its digits are of one width, as the designer
  draws them), and its line sits in the middle of the box: a low box (30 px with a Japanese font) cut the top of the
  number off.
- Runtime: the words the alarm list and banner, the alarm summary, the log view, the recipe table and the trend show by
  themselves ("No alarms", "UNACK", "All", "Now" ...) follow the language of the system screens (Japanese, German,
  Chinese); they stayed English. A project's own `labels` still come first.

## 0.17.0 - 2026-12-15

Tags of the HMI can keep their value over a restart and a power cut (`"retain": true`), System > Date and time sets the
clock and NTP, `"from"` marks a tag made from a device's tags, and `--check --usability` finds what is hard to press or to
read. The runtime on a Raspberry Pi no longer grows about 0.9 MB a day with a data log. **Read "Changed" before you
update**: `slider` and `arc` write once, where the finger lets go (`"write_on": "change"` keeps the old way); the OPC UA
server says Bad / Uncertain for values its PLC does not give now; every log CSV has a last column `utc_offset`; and
`display.width` / `height` are the size after `display.rotation`.

**Changed**

- `slider` and `arc` bound to a tag write the value the finger lets go at, once. They wrote every value on the way while
  dragged (about 20 for one drag; a tap on an arc wrote 4, 8, 12, 16 and stopped at 16): the PLC got values nobody chose.
  An arc now goes where it is touched. Keys and an encoder still write each step. `"write_on": "change"` keeps the old
  behaviour, for a dimmer or a jog that should follow the finger (#721).
- The OPC UA server says the status of each value (#713): `Bad_WaitingForInitialData` before its device was read,
  `Bad_DeviceFailure` when the device refuses its address, `Uncertain_LastUsableValue` while the device is not connected.
  It was always Good, also for a value greyed on the screen. Tags of the HMI stay Good. A client that drops values that are not
  Good shows them no more while the PLC is away: check its settings.
- An automatic logout is said (#729): on the login screen in its message line, else in a band at the top for 5 s. It closed
  an open keyboard or question without a word.
- Less CPU with many tags (#732): the look at which tags a device gives no value for, twice a second, skips the tags that
  were read and not refused first - with 100 000 tags 1.3 ms a look instead of 10.4 ms on a PC.
- For contributors: the job "Compare with the previous release" compares with 0.16.0 (`tools/compare/BASELINE`), not
  0.15.0. The lists of `tools/compare/expected/` name only what changed since 0.16.0.
- Every CSV of the logs (data, alarms, operations, system) has a last column `utc_offset`: the difference of the row's local
  time from UTC, as `UTC+09:00` (#723). The hour that comes twice when summer time ends is told apart. The other columns
  are as before; a tool that reads the columns by position keeps working.
- Designer: the pages (Screen, Tags, Drivers, Scripts, Logs, Users, Recipes, Texts, Project) are a bar down the left side,
  an icon over each name, as in VS Code - they were tabs above the canvas. The canvas and the pages get that row of height.
- Designer (#728): the colours of an alarm list and an alarm banner (`colors`) are a list of colour fields - they were
  edited as JSON only. At 1024 px the toolbar fits again (the ... menu was off the right edge in Japanese). The font
  file's hint is in Japanese; the row numbers of the tables are 12 px.
- The badges are easier to read (#730): the red one is a darker red (white text 5.0 : 1, was 3.7), the orange one has
  dark text (6.2 : 1, white was 3.1). The example text of an empty field (`placeholder`) is the field's text colour
  a third lighter (4.5 : 1 or more; the grey was 1.9 to 2.3). lcd35: the keyboards are 212 px high, so that a key is
  48 px high (was 42).
- lcd35 demo: the bar at the bottom has five buttons a finger wide (88 x 48 px, 8 px apart): Main, Trend, Alarms,
  Recipes and More. More opens a popup with Widgets, Setup and the login; seven 64 px buttons 4 px apart were too
  small for `--check --usability` (#368).
- Each connection to a log (data log, alarms, operation log, system log) keeps a page cache of at most 512 KiB, not SQLite's
  2000 KiB. A Raspberry Pi with a data log every second grew about 0.9 MB a day as the cache filled bit by bit (#727).
- The login screen on a small display (480x320): the PIN keys are 48 px high (were 41) (#730). The message is one line
  that scrolls when it is longer, the PIN's stars are 16 px, and the keys are 4 px apart.
- System > Operation log says what was done in the language of the system screens - "Screen: alarms", "Alarm: All alarms" /
  "Acknowledged" - instead of the keys of the log, and each row is one line: a long text is cut with "…", not wrapped
  (#729). The same on a `log_view` of the operation log without a `kind` column. The log and its CSV are unchanged.
- `display.width` / `height` are the size after `display.rotation` (#751): the PC window for a turned project is the panel
  as mounted, and its screens are drawn at the project's size - as in the designer and `--render`. With 90 / 270 the PC drew
  them the other way round (a 480 x 320 project at 320 x 480: what lay beyond x 320 was gone). On the device a turned panel
  whose size is not the project's is warned at the start: set `width` / `height` to its size after the rotation.
- A tag of a device can have `from` too (#749): a script's value for it is not written while a tag it is made from is not
  current (no connection, not read yet, no value, old) - the PLC keeps the last value. 0.16.0 and before wrote a value made
  from an old one after a reconnect. `--check` advises `from` for such a tag. New in Lua: `tag_ok("name")`, true while the
  tag's value is current.
- A widget whose device is away (or gives no value, or old values) gets a mark of its own besides the grey: a magenta
  dashed edge and a "?" in its top left corner (the corner only under 24 px). On a grey (ISA-101) screen a stale button looked
  like a live grey button; now a shape says it too, as other HMIs do (#735).
- A new project in the designer starts with the primary colour #1976d2 (was #2196f3): white text on it is 4.6 : 1, enough
  for `--check --usability` (it was 3.1 : 1). Projects that exist keep their colour. The demo and lcd35 projects use it
  too (#368).
- BAKERY LINE demo, Manual screen: STOP is 24 px from RUN and FWD (was 8), as the check asks next to a stop.
- `--check --usability` no longer counts two widgets that do the same when pressed (a picture and the one drawn over
  it, both going to one screen) as too close, nor a layer shown by a `visible` bind over the whole of another widget
  (a "tap anywhere to stop the demo" panel) (#368).
- BAKERY LINE demo, Live screen: the name tags are what is pressed (48 px high, 8 px apart), not the pictures of the
  machines, whose rectangles overlap - a press on the clear corner of one picture opened the machine next to it.

**Added**

- `--check` and the designer say an alarm `value` / `suppress_value` written as a text that is no number for a bool or
  number tag: `"x80"` or full-width digits are read as 0 (an alarm always raised, or never). Also `enabled` / `ack` that are
  not true or false, and advice for an alarm switched off (#720).
- `--check` and the designer advise a project whose sound is off from the start (`"mute": true`, `"volume": 0`): an alarm is
  not heard and the screen shows no sign of it (#719). They also advise a widget a person presses that lies under the corner
  sign of the runtime ("No connection", "Not sent", the top right 44 / 48 px): while a device is away a touch there opens the
  sign, not the widget (#722).
- System > Date and time: the clock of the device, its time zone and whether it is synchronised; on Linux (systemd)
  Automatic (NTP) on / off and the date and time set by hand, through root's helper `hml-time` that
  `install_service.sh --sudoers` installs. A touch on the clock in the head of a system screen opens it. The changes go into the
  operation log (#181).
- The check after a recipe write (checked, the values the PLC holds otherwise, not checked) is also kept in the operation
  log, so a recipe the PLC took only in part can be found afterwards. The README says that a refused item leaves a mix of
  recipes and nothing is written back (#724).
- A tag of the HMI marked `"retain": true` keeps its value over a restart and a power cut: a setpoint typed on the screen, a
  counter the HMI keeps, the product chosen last. The values are in `logs/retain.json` (a deploy keeps it), written at most
  every 5 s while they change and when the runtime ends. A tag whose type changed, or whose value is outside its `min` /
  `max` now, starts from `init`. `--check` and the designer say `retain` on a tag of a device; the designer's tag list has
  a column for it (#794).
- `"send_wait_ms"` for the polling PLC drivers (Modbus TCP / RTU / ASCII, SLMP, FINS, S7, EtherNet/IP): a wait after each
  answer before the next request, for a device, gateway or RS-485 converter that misses a request sent right after its
  answer. Default 0 (none, as before). The `--check` estimate of a serial round counts it (#579).
- A tag of the HMI can name the tags it is made from: `"from": ["flow"]` (a script's result, `tag.flow_total = tag.flow * 60`).
  It is greyed while one of them is, and its alarms are not checked then. `--check` and the designer advise it for a tag a
  script writes after reading a device's tag (#718).
- SLMP and FINS over UDP: `"local_port"` fixes this side's UDP port, for a PLC whose connection names the HMI's port (a
  QJ71E71 "Open Setting" with a destination port). A new socket keeps the port; what waits on it is thrown away before each
  request. `--check` and the designer advise `"frame": "4e"` with it for SLMP (#715).
- `hml_runtime --check --usability`: where the screens are hard to press or to read, on the screens as the runtime lays
  them out, in every language (#368). Six rules: a widget smaller than a finger, two too close, a Stop / Reset / Delete
  next to another widget, a state told by colour alone, low contrast, a small or cut text. The limits are millimetres
  through `display.dpi` (48 x 80 px at 130 dpi), set in `"usability"` of project.json; a widget can be marked
  `"danger": true` or leave a rule out. Advice only: the exit code does not change. The skill runs it and fixes what
  it says.
- Designer: "Check usability" in the toolbar marks on the canvas what `--check --usability` finds in the saved project:
  an orange dashed box with a number on each widget, the reasons on hover, a line to the widget it is too close to, and a
  "Usability" group in the problem list that goes to the widget. It checks again after each Save (#368).

**Security**

- SECURITY.md lists a known limitation: the private keys of the device and the designer and the passwords in
  `project.local.json` are stored unencrypted, protected by file access rights only (an SD card taken out of a Pi
  reads them). The README says the same where the keys are described. Encrypting them: #629.

**Fixed**

- An alarm whose `value` was the text `"true"` (as the designer's value field wrote it) on a bool tag was turned round: raised
  when the tag was false, missed when it was true. `"true"` / `"on"` / `"yes"` are now 1 and `"false"` / `"off"` / `"no"` 0, also
  for `suppress_value` (#720).
- A setting file the device writes (project.local.json, deploy.json, the users, recipes, certificates ...) is now on the
  disk before it replaces the old one. A power cut right after a change could leave an empty file, and the settings made
  on the device were gone at the next start (#725).
- System settings at 480x320 (#729): the buttons at the bottom of a page fit in other languages - in German "Löschen" of
  Users was off the screen; when the names do not fit, the room around them and then the text get smaller.
- A refused Apply or Save keeps what was typed on every page (#729): Network, Mail, Uploads, Remote display and Display
  filled the page again with the settings as they were, and Network's "Press Apply again" put the old address back, so
  the second press did not apply the new one.
- Windows: remote display (VNC), deploy and key management started on a port that another program held on one address only
  (such as 127.0.0.1); connections to that address went to the other program. They now say the port is in use and do not
  start, as on Linux (#733).
- The system log deletes its old rows beside the HMI, a part at a time, not before the first screen (#750): after
  `max_rows` was made smaller on a large log, the start waited for the delete (2.9 M rows: 3 s on a PC).
- System settings (#729): the last rows of a page's list scroll up above its message ("Saved.", what went wrong) - on
  Users the message lay over a user that could not be tapped.
- An alarm on a tag a script computed from a value the PLC had not given yet was raised from the initial values at every
  start. It now waits for the PLC's values, as an alarm on a PLC's tag does (#718).
- Designer: a trend line written as `{ "tag", "color", "label" }` showed as "[object Object]" in the `tags` field and was lost
  at the next save. `tags` is now a list (a tag, a colour and a name per line, up to 8); a line that is only a tag stays a
  plain name (#726).
- README: the chart's `update_mode` and `no_points`, the alarm list's `flood_event` / `flood_end_event` labels and a tag's
  `comment` are described (#726).

## 0.16.0 - 2026-12-13

The on-screen keyboard is reworked: a band with the field's name, the value and the range, and a refused value keeps it
open with the reason. Shapes can be pies and fill from any side, a `line` or polygon is drawn and edited by clicks in the
designer, widgets move and turn with a tag (`bind` `x`, `y`, `rotation`), and `image` takes SVG. SLMP and FINS work over
UDP. Every release now has an SBOM. **Read "Changed" before you update**: a VNC viewer from the network must encrypt
(VeNCrypt, as TigerVNC Viewer does); RealVNC Viewer and many phone apps now work only through an SSH tunnel or on the
device itself.

**Changed**

- Remote display (VNC): a viewer from the network must encrypt (VeNCrypt X509Vnc: TLS with the device's certificate, the
  VNC password inside it), as TigerVNC Viewer does. Viewers without it (RealVNC Viewer, many phone apps) now work only on
  the device itself or through an SSH tunnel. System > Remote shows the certificate's pin-sha256 to compare with the viewer.
- For contributors: the job "Compare with the previous release" compares with 0.15.0 (`tools/compare/BASELINE`), not
  0.14.0. The lists of `tools/compare/expected/` name only what changed since 0.15.0.
- Designer: the project settings are a page of the centre tabs ("Project", Ctrl+9), next to Tags, Drivers and the others.
  The left column (Widgets, Screens) belongs to the screen editor: it no longer stays or disappears depending on the tab chosen there.
- Keyboard: every on-screen keyboard has a band on its inner side with the name of the field, the value being typed and a
  ✕ that discards it; the range ("Range 20 - 120") is shown there too, no longer under the field. The Close key and the
  echo bar are gone, the number pad's OK is two rows high, and the letter keyboard's bottom row is `◀ space ▶ OK`.
  The keyboard no longer moves to the other edge to avoid the field. The band adds about 64 px (more with a large field font) to the keyboard's height.
- Keyboard: a value refused at OK (outside the range, not a number, a fraction for an `int`) keeps the keyboard open
  with the value selected (the next key replaces it), does not run the field's `on_ready` actions, and says why in red in the band. ⇧ gives one capital letter, a double tap locks capitals. The corner
  badge is hidden while a keyboard is open.
- Keyboard: on a number field, Clear (or ⌫ down to nothing) and then OK closed the keyboard and kept the old value
  without a word. The keyboard now stays open and the band says in red to type a value; ✕ still closes it unchanged.
- Keyboard: the box in the band shows the number alone; the `unit` of a `numeric_display` stands beside the box. With
  "80 L/min" in the box it looked as if the unit had to be typed too (#650).
- OPC UA server: SourceTimestamp is when the value was read from the PLC (or last changed on the HMI side), not when the
  client reads. A client that wrote a node can tell that a value read back before the next PLC read is older than its write.

**Added**

- `bind` kinds `x`, `y` and `rotation`: a widget moves or turns with a tag value (tag × `scale` + `offset`, px or degrees,
  round `pivot_x` / `pivot_y`). A valve that opens 0 to 100 % turns 0 to 90° with `"scale": 0.9`. The designer shows it with a
  tried value.
- Designer: the points of a `line` and a `polygon` shape are edited on the canvas. Select it and drag the round handle of a point;
  Ctrl + click on a side adds a point, on a point deletes it (also in the right-click menu). The widget's box follows the points.
- `hml_runtime --check --json`: the findings of `--check` as one JSON object (`ok`, `problems`, `items` with `level`,
  `source`, `file`, `where`, `text`, `line`, and `rendered`), for a program or an AI that reads them and fixes the project.
  The exit code is the same as without it.
- Designer: a line or a polygon is drawn by clicks. "Line" / "Polygon" in the palette, a click per point, double click or
  Enter to end (a polygon also on its first corner), Esc to drop.
- FINS driver: `"transport": "udp"` (FINS/UDP). Node addresses default to the last byte of the IP addresses, as OMRON's
  automatic address conversion expects; a late answer is let go.
- `sys.health.fps`: the frames drawn per second, every 5 s like the other `sys.health.*` tags (0 while nothing on the
  screen changes). A screen can show how fast the device draws; before, only `--stats` and the system log said it.
- `sys.idle_s`: the seconds since the screen was last touched (or a key pressed), 0 again at a touch. A script can stop an
  automatic demo at a touch, or go back to the first screen after a time without input. The designer offers it in tag fields.
- `image`: an SVG file can be the `src`. It is drawn as vectors (sharp at any `zoom` and `rotation`), at the size of its
  `<svg>` tag. `--check` says when LVGL would not show it (a comment or a byte order mark before `<svg`, the tag past the
  first 512 bytes, `.SVG` in capitals). The designer's file chooser takes SVG too.
- Every release has an SBOM, `tsukuraku-<version>-sbom.cdx.json` (CycloneDX 1.5): the components linked into the programs,
  with their versions, licences, addresses and SHA-256, attested and in `SHA256SUMS.txt` like the packages. It is made by
  `node tools/sbom.js` from the build files; CI checks it against `NOTICE`.
- `shape`: `fill_from` (`bottom`, `top`, `left`, `right`) is the side a fill level rises from: a horizontal tank or a
  progress shape fills from the left. The designer draws it the same.
- `shape`: `"shape": "pie"`, a slice of the ellipse from `start_angle` to `end_angle` (degrees, 0 at the right, clockwise;
  the same angle is the whole). Its fill level is a share of the slice: bound to a tag, it shows a share as a pie.
- Demo project `projects/showcase35` for a 3.5" 480x320 touch screen (Raspberry Pi): a water plant drawn with shapes,
  120 numbers updated every 100 ms, 120 animated objects, meters and a chart, recipes and settings, alarms, and an
  auto demo that walks the screens (a touch stops it). All values are simulated.
- SLMP driver: `"transport": "udp"` for a MELSEC port set to UDP (one request per datagram).

**Security**

- SECURITY.md says what to expect after a report: a first answer within 14 days, a fix as soon as it can be made, the
  advisory (and a CVE through GitHub) once the fix is released. While the version is 0.x there are no releases with security
  fixes alone; the support period of releases is decided at 1.0.

**Fixed**

- `--check --render ... --set sys.recipe.<book>.written=...`: the value was not drawn (the recipes put the tag back when
  they started). A value given to a `sys.` tag with `--set` is now drawn.
- Demo projects (demo, lcd35): the line on the Widgets screen was too dark to see on the dark background. It is lighter now.
- Designer: started from Explorer, it opened behind the Explorer window. It now comes to the front.
- System settings, Driver page: Apply saved whole-number settings (port, unit, poll interval) as decimals in
  project.local.json (`48272.0`). They are saved as whole numbers now (`48272`). The runtime read both the same.
- Run and deploy confirmation: a project written with other names (`ethernet_ip`, `hr`, `sawtooth` ...) asked again after
  a Save in the designer, which only writes them in their official spelling. The two are now the same project. A project
  that uses such names is asked about once more after this update.
- Japanese: the list of what a project runs by itself (the designer's dialog before a run, System > Deploy on the device)
  left the interval of a script, the days of a schedule and what it does in English (`08:00 (weekdays): writes auto_mode`).
  They are in Japanese now (`平日 08:00`, `auto_mode に書き込む`).
- Keyboard: after a value was typed and the keyboard closed (OK, the band's close, a press beside it), the caret
  stayed in the field, which looked as if it were still being typed into. It goes with the keyboard now (#652).
- Screen keyboard: the new-line key of a one-line input field now works as OK (#646).

## 0.15.0 - 2026-12-12

Shapes, and a check of how the parts of a project fit together. A new `shape` widget draws rectangles, ellipses and
polygons for plant pictures, with a fill level for tanks, and `line` takes dashes at any angle and arrow ends - both drawn
by ThorVG (#542). `--check` and the designer advise on how the parts are connected (a button that does nothing, a tag
nothing gives a value), `--test` runs a scenario against a project without a window, and `equipment` names the tags and
screens of each machine (#491). On a Modbus RTU / ASCII line, a late answer of another unit no longer opens the line
again (the known issue of 0.14.0). **Read "Changed" before you update**: `style.line_color`, `style.line_width` and
`style.line_rounded` of a `line` draw nothing now - move them to `stroke`, `stroke_width` and `"stroke_linecap": "round"`
(`--check` points at them).

**Changed**

- For contributors: the job "Compare with the previous release" compares with 0.14.0 (`tools/compare/BASELINE`), not
  0.13.0. The lists of `tools/compare/expected/` name only what changed since 0.14.0.
- Designer, Japanese: lists in the texts of the designer no longer use the middle dot (・); they use 、, と or や, as
  Japanese text does. The widget "日付・時刻の入力" is now "日付と時刻の入力". Nothing to do in projects.
- Device screen, Japanese: two messages of the system pages (the network address check and the address reader) list
  with 、 in place of the middle dot (・). Nothing to do in projects.
- Line: the `line` widget is drawn by ThorVG now (#542). It takes the SVG names `stroke` (default the text colour),
  `stroke_width` (default 2), `stroke_dasharray` (dashes at any angle), `stroke_linecap` (`butt`, `round`, `square`),
  `stroke_linejoin` and `marker_start` / `marker_end` (`"arrow"`). **Move** `style.line_color`, `style.line_width` and
  `style.line_rounded` of a `line` to `stroke`, `stroke_width` and `"stroke_linecap": "round"`: the old keys draw nothing
  now, and `--check` gives one problem for them that lists `stroke`, `stroke_width` and `stroke_linecap`. `bind.stroke` colours a line by a tag. The demo projects are moved.

**Added**

- `--check`: `bind.fill` on a widget that is not a `shape`, and `bind.stroke` on one that is neither a `shape` nor a `line`,
  are problems now: the runtime takes them and draws nothing. The message names the bind that does it there
  (`bind.bg_color`, `bind.border_color`, or `bind.stroke` for a line).
- `--check` gives advice on how the parts of a project are connected (#491, stage 1): a button that does nothing when
  it is pressed, a tag that is shown or used by an alarm and that nothing gives a value, a tag that is written and that
  nothing uses, a screen that nothing opens. They are `advice:` lines - the project runs as it is written and the check
  still passes. A name that appears in a script counts as used, and a script that builds a name (`tag["m" .. i]`)
  covers every name it may mean: a miss rather than advice that is wrong. The designer's problem list follows.
- Designer: the problem list gives the advice on how the parts are connected that `--check` gives (#491) - a button
  that does nothing, a tag that nothing gives a value or that nothing uses, a screen that nothing opens - in the same
  words, in Japanese too. To know what a script names, the designer reads the script files of the project (inside its
  folder) when it opens it; it does not write them.
- `equipment` in project.json: which tags and screens belong to which machine (#491, stage 3). Names only - the runtime
  does not read it and a project runs the same with it and without it. `--check` and the designer's problem list say
  what cannot be (no `id`, an `id` twice, a tag or a screen that does not exist) and advise on a tag no screen shows,
  a screen of the machine that does not show its `running` tag and a `fault` tag that no alarm watches. The designer
  keeps it when it saves and renames its tags and screens with them.
- The README ("Testing what the project does") and the skill tell how to write a `--test` scenario and read its lines (#491).
- `--test` scenarios press widgets and look at screens and alarms (#491): `{ "press": "<name>" }` presses the widget of
  that `"name"` at its middle, as a finger does (`"hold_ms"` keeps it down); a widget covered by a popup, of a `level`
  the user lacks, disabled or not shown is not pressed, and the step says why. `expect` takes `{ "screen": ... }`,
  `{ "popup": ... }` (`""`: none open) and `{ "alarm": ..., "active": true }` besides a tag.
- `hml_runtime project.json --test tests/x.json` runs a scenario against the project without a window (#491, stage 2):
  `set` (what the PLC gives), `wait` (ms), `expect` (a tag's value, now or `within_ms`). One line a step, exit code 1
  when a step fails. The PLCs' tags are memory: what the HMI writes is there when the driver - made from the project,
  never connected - would send it; a `ro` row, a row outside `write_ranges`, a value its address does not hold are
  refused with the driver's words. `simulation` does not run. Pressing widgets and expecting screens and alarms follow.
- Shapes: a new `shape` widget draws a rectangle (`rx` / `ry` for rounded corners), an ellipse or a polygon (`points`) by ThorVG (#542), for plant pictures. It takes `fill`, `stroke`, `stroke_width`, `stroke_dasharray` and `stroke_linejoin`. With `value`, `min` and `max` (bind `value` to a tag) it is a fill level: the part up to the level is `fill`, the part above is `empty_fill`. The level is a share of the height, not of the volume. Colours are `#rgb` / `#rrggbb` only. `bind.fill` and `bind.stroke` colour a `shape` or a `line` by a tag with a `map` (`"none"` in it paints nothing). The designer has the widget, and the skill, the README and the demo project (a "Plant" screen) show how to draw tanks and pipes.
- Skill: a procedure for a whole HMI (a machine, a line, a specification), `reference/whole-hmi.md`. The AI first writes the
  list of what the HMI does (equipment, operations, alarms, screens, open questions) and has you confirm it before it writes
  any file; then it fills in `equipment` and `alarms`, and proves each line with `--check` and a scenario per operation,
  alarm and screen flow in `tests/` (`--test`), which stay in the project for the next change.

**Fixed**

- `--check --time`: the times of alarms (the banner, `alarm_list`, the history) were those of the real clock, so two
  renders of a screen with an alarm differed by them. They are the time given now, as `sys.date` / `sys.time` are; the
  history's `days` counts back from it too. Delays (`delay_ms`) still run on real time.
- `alarm_banner`: `"more"` of its `labels` (`"他 %d 件"`) was not used; the banner always showed `(+2)`. It uses `more` now
  when the project writes it; without it the banner shows `(+2)` as before.
- `--check`: `"equipment"` in `columns` of an `alarm_list` was reported as a mistake,
  although the list shows that column. The check and the widget now share one list of columns.
- Designer: after "Cancel" in Save's question about files changed by another program, the same change was asked about a
  second time a few seconds later ("Keep my changes / Load the files"). It is not asked about again now; the next Save
  still asks, and a further change (another file, or the same file again) is asked about as before.
- PLC drivers: a driver that reads nothing (every row of its map "access": "wo") was said to have old values - "the
  values are old ... its tags are shown greyed", the badge and sys.comm.old 1 - when its writes kept it busy for more
  than 5 x poll_ms (at least 2 s). A driver with nothing to read has no values to grow old now; its writes are said as
  before (review Q5A-5, #483).
- A script in an action list reads what a `set` before it in the list wrote to a PLC tag: `[set d=5, script tag.d =
  tag.d + 10, inc d]` writes 16. Before, the script read the value last read from the PLC (11 when the PLC held 0) - the
  list is now one run of "a script reads its own writes". The result of an `inc` / `dec` / `toggle` before the script is
  still known only when the PLC is read (#526 Q6-2).
- MQTT commands and writes of OPC UA server clients: with 1024 waiting (the screen held up), a new write of a tag that
  did not wait pushed out the oldest write - the only command of another tag was lost. A taken write is now never pushed
  out by one of another tag: an older write of a tag written again gives its place, and when 1024 tags wait one write
  each the new write is refused (OPC UA: `BadTooManyOperations`; MQTT: counted in the system log) (#526 Q6-1).
- Modbus RTU / ASCII: an answer from another unit than the one asked (the late answer of a unit to an earlier request)
  is thrown away, and the answer of the unit asked is waited for until `timeout_ms`. Before, it counted that unit as not
  answering too, and one late answer could open the whole line again - the PLC OK lamp went off for a moment and the
  values were greyed (the known issue of 0.14.0, #523).

## 0.14.0 - 2026-12-09

Buttons and several PLCs on one line. `inc` / `dec` / `toggle` read the PLC before they write, so quick presses count
(three presses add three) and a press never builds on a value that was not read (#531). Scripts see their own writes for
the rest of the run. On a line or gateway with several units, one unit that does not answer no longer takes the others
down: its tags are greyed, it is asked less often, and the line or connection is made anew only when no unit answers
(#523). **Read "Changed" before you update**: an `inc` on a write-only row or an MQTT subscribe tag is now refused, a
press to a unit that does not answer is refused with a sign, and a held `+` stops when it is released.

**Known issues**

- Modbus RTU / ASCII: when a unit answers once after `timeout_ms`, its late answer can arrive while the next unit is read;
  that unit then counts as not answering too, and the line may be opened again (the PLC OK lamp goes off for a moment,
  values are greyed). No wrong value is shown. Set `timeout_ms` above the slowest unit's answer time; answers from
  another unit than the one asked will be ignored in a later version (#523).

**Changed**

- For contributors: the job "Compare with the previous release" compares with 0.13.0 (`tools/compare/BASELINE`), not
  0.11.0. The lists of `tools/compare/expected/` name only what changed since 0.13.0: `inc` / `dec` / `toggle` read the
  PLC first (rmw-inc-dec-toggle), a silent unit behind a Modbus TCP gateway (unit-timeouts-tcp) and the values of the
  other units that are not old because of it (unit-old-values).
- A held button's repeat (`on_long_press_repeat`) sends the next `inc` / `dec` / `toggle` of a PLC tag only when the one
  before is done - read and written (Q7-2, with the read-modify-write of #531): with a device that answers slowly
  (150 ms, a gateway to a serial line) a held "+" went on counting for 15 s after the release, every repeat a request of
  its own. Now at most one request is left at the release, and the value stops at about what the screen showed. Separate
  presses by a person all count, as before. (0.13.0 wrote the same value at every repeat: +1 in all.)
- `inc` / `dec` / `toggle` of a PLC tag read the PLC first (#531): each press is one request in the driver's queue, in the
  order pressed among the other writes - when its turn comes the driver reads the address, computes from what it read (at
  the tag's `min` / `max`, as before) and writes. Three presses before the next read count three (0.13.0 wrote the same value
  three times: +1). `set 100` then `inc` writes 101; `inc` then `set 100` leaves 100; `[set 5, inc, set 7]` in one action list writes 5, 6, 7
  (a `set` after an `inc` no longer takes the place of one before it). The value read is shown as a read. A
  refused read or write stops that press with the "Not sent" badge; a timeout makes the connection again and drops the
  presses that waited - they are never sent later. A press to a unit whose latest read got no answer (Modbus RTU / ASCII,
  a gateway; also while the unit rests between reads) is refused at once with "Not sent: <tag> (no answer)" - nothing is
  read or written: on a serial line the late answer to the read that timed out was taken as the press's read, and a value
  nobody chose was written (Q7-1). A press whose own read gets no answer is handled as a round's read that got no answer:
  the unit rests between reads, so the round does not take that read's late answer as another tag's value (Q8-1). Once
  the unit answers a read, the presses go to it again. Every PLC driver: Modbus TCP / RTU / ASCII, SLMP, FINS, S7, EtherNet/IP,
  the OPC UA client. Each press now costs one read more on the line.
- `inc` / `dec` / `toggle` of a tag the PLC does not read back (`"access": "wo"`) or of an MQTT `subscribe` tag are refused
  ("Not sent: <tag> (not writable)") and are a `--check` problem: they would count from an old value. Write such a tag with
  `set`. A tag of the HMI counts from what it holds, as before.
- Scripts read their own writes for one run: `tag.x = 5` and then `tag.x` in the same run gives 5 also for a tag the PLC
  reads (0.13.0 gave the old value until the next read). The value is the one the write pipeline wrote (`true` into an
  `int` tag reads `1`), the last of several writes; a refused write (an error, no connection, not read yet) is not kept. It
  lasts for one run (with the scripts it runs on the way): the next run, and a run after an error or the time limit, read
  the tag again; a coroutine resumed in a later run sees that run's writes. It is not a transaction and does not mean the
  PLC took the value: the tag itself does not change - the screen, the alarms, the logs, the data log, MQTT and OPC UA keep
  showing what was read from the PLC until the next read. A script that wrote a PLC tag and then compared it with the old
  value in the same run now sees the new one: read it in a later run to know what the PLC holds.
- Modbus RTU / ASCII, and Modbus TCP with several units behind a gateway (#523): "values old" is decided for each unit,
  by the time since that unit's last complete read (all its rows read in one round). The time spent waiting for a unit
  that does not answer is not counted - up to one `timeout_ms` for each complete read of the unit - so a silent unit does
  not make the other units' values old - in 0.13.0 a `timeout_ms` longer than the limit (5 x `poll_ms`, at least 2 s)
  made every unit's values old, their tags greyed and their alarms "not checked", at each timeout of the silent unit. A
  unit that does not answer is "no answer", not old as well. Several silent units whose timeouts make the rounds longer
  than the limit still make the units that answer old: their values are that old (Q7-3: with five silent units and the
  default `timeout_ms` the values of the unit that answered were 4 - 5 s old and shown as good). The limit is the same;
  rounds that are slow (writes that keep coming, a device that answers slowly) still make every unit that answers old,
  with the same advice in the log. The badge names the units ("line unit 2: values old (last read N s ago)", one line for
  the driver), and so does the log; `sys.comm.old` still counts drivers. One unit (a device addressed directly, SLMP,
  FINS, S7, EtherNet/IP) is as before.
- Modbus RTU / ASCII, and Modbus TCP with several units behind a gateway (#523): a unit that does not answer a read is
  asked less often, so that the other units are read at their pace. After its timeout the rounds leave it out for
  `reconnect_ms`, then twice as long after each further timeout, up to 5 seconds; a read it answers (an exception answer,
  also a gateway's 0x0A / 0x0B, too) brings it back to every round. 0.13.0 asked it in every round, and every round waited
  `timeout_ms` for it. It stays greyed and named in the badge as before. A write to it is not held back: it goes out at
  once, its "no answer" is said as before, nothing is queued or sent again, and a write it answers does not end the rest
  (reads decide). The line / connection is still made anew when no unit has answered its latest read (a resting unit
  counts as not answering), and making it anew clears the rests. One unit (a device addressed directly) is as before:
  its timeout makes the line / connection anew. No new setting: `reconnect_ms` is used.
- Modbus TCP with several units behind a gateway (#523): a unit that does not answer a read within `timeout_ms` is that
  unit's problem, as on a serial line - its tags are greyed ("No value", alarms on them not checked), the badge names it
  ("plc unit 2: no answer"), it is asked again in the next round, and the other units are read on over the same
  connection. 0.13.0 closed the connection and made it anew at every such timeout: `status_tag` went off, every tag of
  the driver was greyed, and the units after the silent one in the map were never read. A write to the silent unit is
  sent and told "Not sent: <tag> (no answer)" without making the connection anew. A device addressed directly (one unit)
  behaves as before: its timeout makes the connection anew.
- One rule for when a line or a connection is made anew, for Modbus TCP, RTU and ASCII: when no unit has answered its
  latest read (an exception answer, also a gateway's 0x0A / 0x0B, counts as an answer; a unit not asked yet does not). With
  one unit that is its timeout. It replaces "a whole round in which no unit answers" of a serial line: a line with one unit
  is opened again at its first timeout (the rest of the round is not asked first), and "unit 1 does not answer" is no
  longer said before the reconnect line. Making it anew is a start: no unit is kept as "not answering".
- Modbus TCP: an answer that comes after `timeout_ms` (it carries the transaction id of the request that was given up)
  is dropped, and the driver goes on waiting for the answer to the request on the wire. The ids of the last 16 requests that
  timed out are remembered until the connection is made anew. An answer with an id that was never given up, a broken
  header or a frame of a wrong length still makes the connection anew, and so does a frame cut short by the timeout
  (0.13.0: "timeout"; now "a frame cut short"). Modbus RTU / ASCII have no transaction id: a unit that answers later than
  `timeout_ms` needs a longer `timeout_ms` (README).

## 0.13.0 - 2026-12-09

Two additions for moving pictures (issue #487): a widget can turn and grow around a point of its own (`pivot_x` /
`pivot_y` - a needle on its hinge, a valve handle), and a panel can show its children a set number of pixels outside
itself (`overflow`). Nothing changes for a project that does not use them.

**Added**

- Panels: `"overflow": N` (px, 1 to 1024) shows the children up to N px outside the panel, and they can be pressed there
  (a badge on a corner, a handle that sticks out); beyond N they are cut as before. Such a panel does not scroll.
  `--check` says when it is written with `"scrollable": true` (a problem) and when a child, or its `x` / `y` animation,
  reaches beyond N (advice). The designer has the field under "Widget" and shows it so on the canvas (#487).
- Widgets: `pivot_x` / `pivot_y` - the point a widget turns and grows around, in px from its left / top or as a percent
  (`"50%"`); without them the centre, as before. They apply to the `rotation` / `zoom` of an `image` (a needle that turns
  around its end) and to a `rotation` / `zoom` of `animate` on any widget. `--check` and the designer's problems list
  say when a value is neither a number nor a percent, and give advice when the widget neither turns nor grows; the
  designer edits them under "Position & size" and its canvas shows a turned image around the same point.

**Fixed**

- For contributors: the test "flow: System > Addresses - after the writes, before the next read" crashed now and then
  (SIGSEGV, more often on a loaded machine): it looked at the event after the address request as soon as the answer was
  taken, before the fake driver's next read had begun, and read past the end of the list. It waits for that read now.
  The drivers were not at fault.

## 0.12.0 - 2026-12-09

Communication made simpler (issue #483). After the quality reviews of 0.10 and 0.11 kept finding problems where rules
met other rules, the rules were cut down: a PLC tag shows only what was read from the PLC; one tag is in the table of
one device; a driver's `name` is its ID; every PLC driver, the OPC UA client and MQTT run one common connection flow
(connect, read everything once, then writes first and reads in rounds; no answer or a broken answer starts over from the
beginning; an error answer is said and the connection goes on); writes from the network are taken by the screen's thread.
**Read "Changed" before you update**: switches and fields now show a written value once it is read back, two drivers of
one name must get names, and the drivers log, retry and time out the same way.

**Before you update a device** whose project has two drivers of one type without `name` (or two drivers with the same
`name`): open the project in this designer and save it - the drivers get the names 0.11 used for them
(`modbus_tcp`, `modbus_tcp#2`), so the device's own settings and the alarms stay with the same PLC - and deploy it.
Until then the second driver of a name is not started (its tags are greyed and the badge says so).

**Known issues** (issue #526)

- MQTT / OPC UA server: when more than 1024 writes from the network wait (the screen's thread held up during a flood),
  a tag with a single waiting command can lose it; the system log says how many were merged or dropped.
- Actions: in a list such as `[set d = 5, script "tag.d = tag.d + 10", inc d]` the script sees the value read from the
  PLC, not the 5 set before it.
- A project of 0.11 with two drivers of one type without `name`, the first switched off: after the update the enabled
  one is not started until the project is saved in the designer (see above).

**Changed**

- For contributors: the job "Compare with the previous release" compares with 0.11.0 (`tools/compare/BASELINE`), not
  0.9.1. The lists of `tools/compare/expected/` name only what changed since 0.11.0: two drivers of one name
  (`mb_same_name`, driver-name-id) and a tag in two drivers' maps (`mb_read_one_write_other`, one-device-per-tag).
- A driver's `name` is its ID (issue #483): its tags, its "No connection" alarm (`comm.<name>`, `sys.comm.lost.<name>`),
  the badge, its System > Driver page and the settings the device keeps for it in project.local.json go by it. A driver
  without `name` takes its type as its name - an old project with one driver of a type keeps working. Two drivers of one
  name - two of a type without `name`, or a name written twice, a switched-off one counted too - are a `--check` problem
  and one of the designer's problem list (0.11.0 advised it and called the second `<name>#2`); such a project is not
  installed on a device. Give each driver its own `name`; a project that names `sys.comm.lost.<name>#2` (an alarm, a
  lamp) while no driver has that name gets `--check` advice to name the drivers.
- Such a project of 0.11.0 that still runs on an updated device: the second driver of a name is not started - its tags
  are greyed, their alarms not checked and their writes refused, and the badge says `Not started: modbus_tcp - two
  drivers named 'modbus_tcp': open the project in the designer and save it` (it keeps the name 0.11.0 gave it,
  `modbus_tcp#2`, so its tags never take the first driver as their device). A key of project.local.json is applied to
  one driver, the first of the name; a key that matches no driver (`modbus_tcp#2`) is said in the log, kept, not used.
- The designer names a driver when it makes it: its type, a second one of the type `<type>2`, `<type>3` ... (written
  into the file at once, also for a driver made by a PLC import). A Save gives every driver without `name`, and every
  driver of a name an earlier one has, the name 0.11.0 ran it under: its type, then `<name>#2`, `<name>#3` in the order
  of the file (a switched-off one counted, a name taken skipped). An old project comes out valid, and the settings the
  device kept (`modbus_tcp#2`), `sys.comm.lost.modbus_tcp#2` and the "No connection" alarm stay with the same driver.
- `--check` looks at the `heartbeat_tag` of a switched-off driver too (whether the driver writes it), as the designer
  does and as every other check of a driver's settings does: System > Driver switches it on.
- EtherNet/IP: the driver uses the common connection flow of the PLC drivers (#483), as SLMP, FINS and S7 do. What
  changes:
  - a route that fails (the module on the way answers the Unconnected Send: no controller in that slot, a wrong
    `path`) is a refusal: the tags of that read are greyed and the connection stays, as for the routing errors of a
    FINS or Modbus gateway (decided in #483). 0.11.0 gave the connection up and connected again and again, and its status
    tag was 0 meanwhile; now it stays 1 (the device that the connection is with answers) and the tags say that they
    have no value. A write meanwhile is sent and told as refused (0.11.0: not sent, "no connection");
  - the connection counts as there once the TCP connection and the session (RegisterSession)
    are there - before the first round reached the controller. As for the other drivers, nothing is written and the
    status tag stays 0 until the PLC was read on that connection;
  - a write is sent at once, also between two rounds of reading (it waited for the next round);
  - the wait before connecting again doubles from `reconnect_ms` (new key, default 500 ms, 100 .. 30000) up to 5 s and
    starts again only once the PLC was read on a connection - not when the TCP connection and the session alone came;
  - the log says "enip <host:port>: communication error (reading: timeout), reconnecting" with what happened (timeout,
    connection closed, invalid session handle, answer to another request / command / service, answer in another
    session, a reply that cannot be parsed) in one line, and "cannot connect (...)" once until a connection came, with
    the reason (no answer to RegisterSession, the device refused the session). The session and the route are an
    information line of their own before "connected".
  Nothing to change in projects; set `reconnect_ms` to try again sooner or later.
- FINS: the driver uses the common connection flow of the PLC drivers (#483), as SLMP does. What changes:
  - a write is sent at once, also between two rounds of reading (it waited for the next round);
  - the wait before connecting again doubles from `reconnect_ms` (new key, default 500 ms, 100 .. 30000) up to 5 s and
    starts again only once the PLC was read on a connection - not when the TCP connection and the node address
    handshake alone came. A PLC that takes the connection and does not answer is tried less often (0.11.0: every 0.5 s);
  - the log says "fins <host:port>: communication error (reading: timeout), reconnecting" with what happened (timeout,
    connection closed, not a FINS/TCP answer, FINS/TCP error, answer to another request, a length that is not the one
    asked for) in one line, and "cannot connect (the PLC refused the connection: 21: ...)" once until a connection came
    (0.11.0 said the handshake's refusal at every try).
  The routing errors of a gateway (end codes 0101 .. 0501) stay what they were: an end code - the tags of that read
  greyed, the connection kept. Nothing to change in projects; set `reconnect_ms` to try again sooner or later.
- For contributors: the fake FINS device of `tools/compare` has the plan step `endall+XXXX` (every command answered
  with that end code), and the scenario `fins_route` uses it for a gateway's routing error.
- Modbus TCP, RTU and ASCII: the driver uses the common connection flow of the PLC drivers (#483), as SLMP, FINS, S7
  and EtherNet/IP do. Each mapped item is still read with a request of its own. What changes:
  - a write to a unit that does not answer (a serial line, or a unit behind a gateway that answers 0x0A / 0x0B) is sent
    all the same, and "Not sent: <tag> (no answer)" is said when it gets no answer (decided in #483). 0.11.0 refused it
    before it went out ("unit 2 does not answer"). The unit is still marked "not answering" by its reads only, and only
    an answer to a read ends that - also for a unit that is only written (`"access": "wo"`): an answered write no
    longer ends the mark (nothing marks such a unit now, as nothing reads it);
  - a serial line on which not one unit answers in a whole round counts as timed out, as the connection of the other
    drivers (decided in #483): the status tag goes to 0, the port (or the converter's TCP connection) is closed and
    opened again after `reconnect_ms`, at growing intervals up to 5 s. 0.11.0 kept the port open and asked again;
  - a unit behind a Modbus TCP gateway that answers 0x0A / 0x0B is a refusal for that unit (decided in #483): its tags
    greyed, the badge names it, the connection stays - and the status tag stays 1 also when every unit is such a one;
  - an answer to another function, and a read answered with fewer bytes than asked for, end the TCP connection (a new
    one is made) - 0.11.0 took the second for a refusal of the address. On a serial line both are a unit that did not
    answer, as a damaged frame always was;
  - a write is sent at once, also between two rounds of reading and before the next read (it waited for the next round
    or for up to 8 reads);
  - the connection counts as there once the TCP connection (or the serial port) is open -
    before the first round was read; nothing is written and the status tag stays 0 until it was, as for the other
    drivers;
  - the wait before connecting again doubles from `reconnect_ms` (new key, default 500 ms, 100 .. 30000; for the serial
    drivers too) up to 5 s and starts again only once the PLC was read on a connection. After the serial port failed the
    driver waited 0.5 s every time;
  - the log says "modbus_tcp <host:port>: communication error (reading: timeout), reconnecting" with what happened
    (timeout, connection closed, an answer to another request / function, a frame of a wrong length, a read answered
    short; on a serial line "no unit answers" when the whole line is quiet), "cannot connect (...)" once until a
    connection came, "<type> <port>: unit 2 does not answer" / "answers again", and the line about a round of reading
    longer than `poll_ms` counts the requests and the time each ("6 request(s), about 20 ms each").
  Nothing to change in projects; set `reconnect_ms` to try again sooner or later.
- MQTT: the driver uses the common connection flow of the PLC drivers (#483), as Modbus, SLMP, FINS, S7, EtherNet/IP and
  the OPC UA client do. Publishing, the commands that come in, retained messages, QoS 1 and the last will work as before.
  What changes:
  - a subscription the broker refuses (SUBACK 0x80) gives its tags no value: they are greyed, counted in
    `sys.comm.no_value`, and alarms on them are not checked, while the other topics go on (0.11.0 only said it in the log
    and showed the tag's old value as good). Only the tags whose device is the broker: a PLC tag that is also commanded
    over MQTT shows what its PLC reads. When a later connection is granted the topic, the tags are back;
  - on a new connection the broker counts as read once it answered the SUBSCRIBE (SUBACK) - without subscriptions, once
    it answered the CONNECT. The status tag says 1 from then (0.11.0: at the CONNACK). A broker that does not answer the
    SUBSCRIBE within `timeout_ms` (default 5000 ms) is connected again (0.11.0 waited without the subscriptions for ever);
  - the keep-alive: a PINGREQ when nothing was sent for half of `keepalive_s`, and the broker has `keepalive_s` from it
    to answer, as before. 0.11.0 counted from the last packet the broker had sent: a client that only published (QoS 0)
    for longer than `keepalive_s` gave up at its first PINGREQ;
  - the wait before connecting again doubles from `reconnect_ms` (default 1000 ms) up to 30 s as before, but starts
    again from `reconnect_ms` at every SUBACK (0.11.0: only after a connection had lasted 30 s);
  - a value to publish that waits while the broker is away is still kept (the newest of each topic) and sent when the
    connection is back: publishing is not a write to a device, so it does not take part in the flow's rule that drops
    what waited when a PLC's connection goes;
  - the log says "mqtt <host>:<port>: communication error (waiting for data: closed by the broker), reconnecting" (or
    "keep-alive: no keep-alive", "broken packet from the broker (...)" ...); "connected" is said at the SUBACK, and tries
    that do not get there are said once per episode ("cannot connect (connection refused: not authorized)", "cannot
    connect (no SUBACK within 5000 ms)" ...) with a summary at most every 10 min, as for the other drivers (0.11.0: a line
    at every try).
  Nothing to change in projects.
- MQTT and the OPC UA server: a write from the network (a command on a subscribed topic, a write of an OPC UA client) is
  written by the screen's thread - the one that starts, stops and reloads the drivers - in the order the writes came; the
  network thread only queues it (#483). The OPC UA server answers with that result and waits for it at most 1 s: not taken
  by then (the screen held up), the answer is `BadTimeout` and the write is not done later. A write still waiting when the
  drivers stop (a reload, Driver Apply, the runtime stops) is not done (OPC UA: `BadTimeout` at once). At most 1024 wait:
  one more is dropped and counted, and the log says how many (`network writes: N dropped ...`, at most once a second);
  the OPC UA server answers it `BadTooManyOperations`.
- A network write to a field of a system settings page is refused before the page's guard is asked (it was refused by
  the guard): the guard takes the screen's thread for the person at the panel.
- The words say what happened while a driver is connected but has not read its device yet (#483): the badge says
  "Connected, reading: <driver>" instead of "No connection: <driver>" (a connection that went again before it was read
  stays "No connection"), the operation log says "(not written: not read yet)" instead of "(not written: no connection)",
  System > Tags says "Not written: the device has not been read yet.", and a recipe "the PLC is connected but not read
  yet (...)". A held button's OFF (or any write) that waited behind a write or read the device did not answer says
  "Not sent: <tag> (no answer)" instead of "(no connection)". Only words change: `sys.comm.down`, `sys.comm.drivers`,
  `sys.comm.lost.<driver>` and the "No connection" alarm of the driver are as before. A project or a script that
  matches these texts (the operation log, `sys.recipe.status`) needs the new words.
- One tag, one device (issue #483): a tag is in the table of one driver, once - one row of one PLC driver's `map`
  (Modbus, SLMP, FINS, S7, EtherNet/IP, the OPC UA client) or one MQTT `subscribe`. A tag read by two drivers, read by
  one and written by another, both an MQTT `subscribe` and a PLC row, or in two rows of one table is a `--check` problem
  and one of the designer's problem list ("tag "x" is also in drivers[0] (A): map[2] - one tag, one device"; "is
  already in map[0] (one tag, one row)"); switched-off drivers count too, since System > Driver switches them on. A
  project with such a problem is not installed on a device. An MQTT `publish` of a PLC tag and the OPC UA server stay
  fine: they pass the tag on. Before, "also written by" was said for two drivers that write a tag only, and two rows of
  one map only by `--check`.
  To rewrite such a project, give each device its own tag and copy the value between them:
  - read from PLC A, written to PLC B (`"access": "ro"` in A, `"wo"` in B): a tag `a_level` in A's map, a tag
    `b_level` in B's map, and `"transfers": [ { "name": "level", "from": "a_level", "to": "b_level" } ]` - the transfer
    writes B only while both are connected and read, as a screen does;
  - a command from MQTT to a PLC (`subscribe` of a tag that is in a PLC's map): subscribe a tag of its own (`cmd_sp`)
    and `{ "name": "sp", "from": "cmd_sp", "to": "sp" }` - a value the PLC cannot take now is not written (System >
    Transfers says why);
  - read from two PLCs: two tags, and a script that chooses (`tag.level = tag.plc1_ok and tag.level1 or tag.level2`);
  - two rows of one map: a tag for each address.
  The runtime follows the same rule: a tag has one driver (`Tag::Device`) instead of a driver a write goes to and a list
  of drivers that feed its value. In a project that has two anyway (run on a PC, without installing), the first PLC row
  in the order of `drivers` is the device, else the first `subscribe`: its value is greyed and its alarms are not
  checked while that driver is away - the other driver's connection no longer counts (0.11.0 greyed a tag read by one
  PLC and written by another while the one that read it was away; now while the first in `drivers` is). A transfer
  from a tag waits for that one driver (0.11.0 waited for every driver that read it), and a recipe is checked against
  it.
- OPC UA client: the driver uses the common connection flow of the PLC drivers (#483), as Modbus, SLMP, FINS, S7 and
  EtherNet/IP do. Values still come by subscription. What changes:
  - the server counts as there while its subscription answers: the client asks for a keep-alive at least every
    `timeout_ms` (maxKeepAliveCount = `timeout_ms` / `publish_ms`, rounded up) and watches it with its own timer. A server
    that hangs is seen after about `timeout_ms` as before (by default 5 s, one publishing interval and up to 0.5 s more), and now also a server that
    stops publishing but still answers reads (review 5, Q4-4) - 0.11.0 asked the server's state every `timeout_ms` / 4,
    which such a server answered, and kept showing the old values as good. A longer `publish_ms` does not make it slower
    (a `publish_ms` longer than `timeout_ms`: every `publish_ms`);
  - on a new connection the nodes count as read when every node delivered its first value with the subscription (0.11.0
    read them all with a Read of its own); a server that sends a keep-alive before that gets the rest read once. Nothing
    is written, and the status tag stays 0, until then - as before;
  - a write is sent at once, before the next delivery of the subscription, and the node is still read back after it. A
    value that does not fit the node's type is not sent and the node is read back too, so the tag shows the server's
    value again;
  - the subscription's own errors end the connection (a new one is made): a Publish answered BadSubscriptionIdInvalid /
    BadNoSubscription, or a status change of the subscription (BadTimeout: its lifetime ran out);
  - the wait before connecting again doubles from `reconnect_ms` (default 1000 ms) up to 30 s as before, but starts
    again from `reconnect_ms` only once the nodes were read on a connection (0.11.0: once it had connected);
  - the log says "opcua_client <endpoint>: communication error (keep-alive: no keep-alive), reconnecting" (or what else
    happened: "writing: sp -> 'ns=2;s=SP': no answer (BadTimeout) - the server may hold it or not", "the subscription:
    BadSecureChannelClosed" ...); "connected" is said once the nodes were read, and tries that do not get there are said
    once per episode ("cannot connect (...)", "connected, but cannot get an answer (...)") with a summary at most every
    10 min, as for the other drivers; open62541's "Received Publish Response for a non-existant subscription" lines after
    a lost connection are gone.
  Nothing to change in projects.
- S7: the driver uses the common connection flow of the PLC drivers (#483), as SLMP and FINS do. What changes:
  - the header errors 0x8500 (wrong PDU length) and 0x8404 (the function was aborted: a serious error in the CPU) give
    the connection up: the driver connects again and sets the PDU length up anew ("setup communication"), as the
    protocol needs after them. 0.11.0 took them as a refusal and went on on the same connection. Every other header
    error (0x8104 PUT/GET not permitted, 0xD241 protection level ...) and every item return code stay a refusal: the
    tags of that read greyed, the connection kept;
  - a write is sent at once, also between two rounds of reading (it waited for the next round);
  - the wait before connecting again doubles from `reconnect_ms` (new key, default 500 ms, 100 .. 30000) up to 5 s and
    starts again only once the PLC was read on a connection - not when the TCP connection, the ISO connection and the
    setup alone came. A CPU that takes the connection and does not answer is tried less often (0.11.0: every 0.5 s);
  - the log says "s7 <host:port>: communication error (reading: timeout), reconnecting" with what happened (timeout,
    connection closed, not a data packet, answer to another request, answer to another function, wrong PDU length, a
    length that is not the one asked for) in one line, and "cannot connect (...)" once until a connection came, with
    the reason (no answer to the connection request, the PLC refused the connection, setup refused). The rack, slot and
    PDU length are an information line of their own before "connected".
  Nothing to change in projects; set `reconnect_ms` to try again sooner or later.
- For contributors: the scenario `s7_hdrerr` of `tools/compare` uses the fake S7 device's `hdrerr+XXXX` plan step for a
  header error that is a refusal (8104) and one that now reconnects (8500).
- A PLC tag shows only what was read from the PLC (issue #483). A write of a tag its device reads - a `ro` / `rw` row of
  Modbus, SLMP, FINS, S7, EtherNet/IP or a node of the OPC UA client - goes to that device and does not change the tag;
  the tag changes at the next read. Before, the tag took the written value at once and the screen showed it as the
  PLC's, also when the PLC then refused it, did not answer or kept another value. A tag the device does not read back
  (`"access": "wo"`) and a tag of the HMI (no device, an MQTT `subscribe`) show what was written, as before. What this
  changes, for every writer alike:
  - **Widgets** (switch, checkbox, checkable button, slider, arc, dropdown, roller, a text / number field, the date / time
    widget): what the person set stays until the result is known, then the widget shows the tag - at the next read, or
    at once when the write is refused, gets no answer, is dropped or does not fit. A refused or kept value does not stay
    on the screen. A slider or an arc held by the finger is not moved by the reads meanwhile; let go, it follows the
    read after the last write. System > Tags says "<tag> = <value written>" and shows the tag's value as read.
  - **`inc` / `dec` / `toggle`** count from the value read: two presses before the next read write the same value (+1,
    not +2; a toggle pressed twice toggles once). Kept so on purpose: counting from a value that was sent and not read
    would build on a value the PLC may have refused. A counter that must count every press belongs in the PLC.
  - **Scripts**: `tag.x = 5` and then `tag.x` in the same run gives the old value for such a tag. Keep what you wrote in
    a local variable (`local sp = 5; tag.sp = sp`). No shipped example relies on reading a PLC tag back in the same run.
  - **Recipes, transfers, MQTT commands, writes of OPC UA clients, `--set`, System > Tags**: the same rule. A recipe is
    checked against the values it wrote (it was the tags' values right after the write). A transfer to such a tag sends a
    new value once and not again while it waits for the read after it.
  - **Alarms and the data log** see read values only (an alarm no longer comes and goes on a value the PLC never took).
    The operation log still records every write, with the value written.
  - **The OPC UA client** reads a node back after a write it sent (as it did after a refused one): the server sends
    changes only, so a value it took without a change would otherwise not come.
  - **Removed**: the "No value" mark after a write without an answer (0.11.0, #475 / #478: `write_done(NoAnswer)` greyed a
    tag its driver reads until the next read, and kept it off for `wo` tags). The tag never showed the unsent value, so
    it keeps the value read last. With it went the special case for "wo" tags in that path (`Tag::read_by` stays for the
    badge). The held button's lasting "Not sent" sign (it ends when the tag is sent or read at the OFF), `held_feedback`,
    the heartbeat and the order of writes (the writes of one action list in the order written, a held button's OFF
    before what follows) are as before.
- SLMP: the driver uses the common connection flow of the PLC drivers (#483). What changes:
  - a write is sent at once, also between two rounds of reading (it waited for the next round);
  - the wait before connecting again doubles from `reconnect_ms` (new key, default 500 ms, 100 .. 30000) up to 5 s and
    starts again only once the PLC was read on a connection - not when the TCP connection alone came. A PLC that takes
    the connection and does not answer is tried less often (0.11.0: every 0.5 s);
  - the log says "slmp <host:port>: communication error (reading: timeout), reconnecting" with what happened (timeout,
    connection closed, not an SLMP response, answer to another request, a length that is not the one asked for) and
    "cannot connect" once until a connection came.
  Nothing to change in projects; set `reconnect_ms` to try again sooner or later.
- The values of a PLC driver that reads in rounds (Modbus, SLMP, FINS, S7, EtherNet/IP) are shown as old when it has
  not completed a round of reading for more than 5 x `poll_ms` (at least 2 s), or its last round took longer (#483) -
  writes that keep coming and leave no time for the reads (writes go first), or a device that answers slowly. Its tags
  are greyed like those of a driver without a connection, the alarms on them are not checked ("Alarms not checked: n",
  one line in the log), the badge says "<driver>: values old (last read N s ago)", and the new tag `sys.comm.old` counts
  the drivers. Writes still go out. It ends with the first round that is read in time again. 0.11.0 showed such values
  as good. MQTT and the OPC UA client (subscriptions with a keep-alive) are not concerned; neither is a driver that is
  connecting or waiting to connect again (its tags are greyed already).
  When the rounds themselves are slow (not the writes), the log says once how long a round takes and what to do: raise
  `poll_ms` (the limit is 5 x `poll_ms`) or read fewer rows. `--check` advises it beforehand for Modbus RTU / ASCII on
  a serial port, from the baud rate and the rows (the line's time alone).
- The comparison with the previous release (tools/compare) records a watched tag the baseline does not have as
  "(none)" instead of losing the whole line of values; `sys.comm.old` is watched in mb_write_storm, fins_reconnect,
  s7_reconnect and slmp_reconnect.

**Added**

- For contributors: the comparison with the previous release (`tools/compare`) has a fake EtherNet/IP controller
  (`fake_enip.py`: RegisterSession, Read Tag / Write Tag / Read Modify Write, the Multiple Service Packet, the
  Unconnected Send through a route; the plan steps of the other fakes and `route+fail`, `encap+XXXX` (an encapsulation
  status such as 0064, invalid session), `nomsp` (no Multiple Service Packet)) and scenarios for it: `enip_rw`,
  `enip_reconnect`, `enip_route`. They are the same as 0.11.0 except what "a PLC tag shows only what was read" changed.
- For contributors: the comparison with the previous release (`tools/compare`) has fake FINS and S7 devices
  (`fake_fins.py`, `fake_s7.py`, with the plan steps of the SLMP one) and scenarios for them (`fins_rw`, `fins_reconnect`,
  `s7_rw`, `s7_reconnect`), and scenarios for what the common connection flow (#483) will touch: a write between two
  rounds (`mb_write_between_rounds`), more writes at once than the queue keeps in order (`mb_write_storm`), a serial line
  whose units are all quiet (`rtu_all_silent`), a gateway that answers exception 0x0B (`mb_gateway_0B`), an SLMP PLC that
  stops answering (`slmp_noanswer`) or answers what cannot be taken (`slmp_broken`). The fakes have new plan steps:
  SLMP `silent` / `answer`, `broken` / `fixed`; Modbus `gw0a` / `gw0b` / `gwok`. All are the same as 0.11.0.

**Fixed**

- Actions: a list of actions that writes the same PLC tag twice in one press, such as `[set d = 5, inc d]`, wrote the
  value read + 1 instead of 6 - the `set` was lost (since a PLC tag shows only what was read). Within one run of a list,
  `inc`, `dec` and `toggle` count from what an earlier action of the same list wrote; the next press counts from the
  value read again, as before. As in 0.11.0.
- For contributors: the comparison with the previous release (`tools/compare`) no longer fails now and then on a read
  that landed on the other side of a step of the fake device's plan (`fins_reconnect`, `slmp_broken`,
  `slmp_noanswer` ...). The fakes take the steps on the runtime's clock of `--click` (they wait for its "running" line
  in the log; it was the first connection, a little earlier) and only between two rounds of reads, never in the middle
  of one or while a request is being answered (`tools/compare/plan_clock.py`). The runs of a comparison take their
  ports from `--port-base` .. `--port-base` + `--jobs` - 1. Steps that came at the same moment as a round of a
  runtime, by the scenario's timing, moved between two: `enip_route` (the failing route lasts to 4 s),
  `mb_reconnect` and `slmp_reconnect` (the slow answers end at 6.3 s, not 7 s, when one of them ended),
  `mb_write_between_rounds` (another station sets p at 7.5 s, not 6.5 s, when 0.11.0 sent q with its round).
- System > Addresses: a read or a write of an address was served only in a round of reading, never in the wait between
  two rounds. With a long poll_ms (10 s or more) the page gave up ("Not written: the driver did not answer.") and the
  write reached the device later all the same. A request now ends the wait between rounds and is served at once - after
  the writes that wait, before the next read, as in a round (review Q5A-7, #483; replaces #520).
- PLC drivers (SLMP, FINS, S7, EtherNet/IP, Modbus): a device that takes the TCP connection but never answers no longer
  writes "connected" and "communication error ..., reconnecting" to the system log at every try (up to ~35 000 rows a
  day, which pushed everything else out of the 100 000-row log in about 3 days). "connected" is said once the device
  was read on a connection; until then the log says "connected, but cannot get an answer (reading: timeout), trying
  again" and "cannot connect (...)" once each, then a line "still no answer - N tries in M min" at most every 10
  minutes. A connection that is lost after the device was read is still said at once ("communication error ...,
  reconnecting"), and "connected (after N failed tries)" when it answers again (#483).
- PLC drivers: a write taken in the very instant the connection was lost could stay in the queue through every failed
  try to connect again and go out first on the next connection - before the device was read on it (a reconnect is a start:
  #452 rule A). Seen only by reading the code (a window of about 100 ns). The queue is closed now from the loss until the
  device was read again: such a write is not sent, and the screen says so as for any write that waited when the
  connection went (review Q5A-6, #483).
- The runtime never closed a font file it had read (`font.file`, #483): the fonts of a file read before stayed in memory
  with their file open. On Windows such a file could not be deleted or replaced, and on a device the font file of the
  project before a deploy stayed open in the restarted runtime (a restart executes the program again and the file was
  never closed). Now the fonts of a file read before are freed, and the file closed, as soon as nothing uses them any
  more - when the screens that used them are deleted and the theme has the new font - and every font file is closed
  when the runtime ends.
- MQTT: a broker that stops reading (hung, a full TCP window) held the driver's thread in a send for ever: no warning,
  the status tag stayed 1, and the exit or Driver Apply waited for it for ever. Now a packet that cannot be sent within
  `timeout_ms` is a lost connection (made again), and a stop ends a waiting send at once.
- MQTT: a broker that hangs while the runtime publishes at least every `keepalive_s` / 2 was never found - the values
  and the status tag stayed good. Now a PINGREQ also goes out when nothing came from the broker for `keepalive_s` / 2,
  and no answer within `keepalive_s` is a lost connection, whatever is published.
- MQTT, OPC UA server: a burst of more than 1024 messages dropped the newest - a tag that was sent 0 .. 4999 in one go
  ended at 4956, not 4999. Past 1024 waiting writes only the newest value of each tag is kept now, as in the drivers'
  write queue (a new value takes the place of the one of its tag that waits; the writes still go in the order they
  came): the last command always wins. The system log says how many were merged or dropped.
- OPC UA server: one Write request with many values took one pass of the screen's loop per value - 300 values 1.25 s,
  600 values 2.4 s and the client's session was dropped - and the other clients waited behind it. A pass that answered
  a client's write now goes on with the next value of the request as it comes (at most 10 ms per pass): 600 values are
  written in about 0.01 s, as in 0.11.0. A write that waits more than 1 s is still answered BadTimeout and never done
  later; the screen's loop still never waits for a client.
- For contributors: `hml_runtime --click` lost a click when the main loop stalled between two clicks (a compare run of
  `mb_same_name` missed the write of one button now and then): the first click went on straight into the second without
  a release, so LVGL kept the first button pressed and the second click never came. Every scripted click is now read
  pressed and then read released before the next one begins, however late the main loop runs (`src/script_pointer.cpp`).
  A real touch screen or mouse is not changed.
- For contributors: a test that wrote an operation log ("a scanned code is in no log") failed now and then with rows
  from an earlier run (7 instead of 5): its folder in %TEMP% was named after the time since the program started, which
  is the same in different runs, and it was not removed. Every test now takes its scratch folder from one helper
  (`tests/temp_dir.hpp`: process id, a counter and a random part in the name; removed with everything in it at the end
  of the test), also the tests that used fixed names, `rand()` or the address of an object (#483).

## 0.11.0 - 2026-12-07

A review of the specification (issue #452) and three re-checks of its fixes: one rule for every write, from a screen,
an action, a script, a recipe, a transfer, MQTT or an OPC UA client - who may write, whether the value fits the tag and
the PLC's address, whether the PLC is connected and read - and one rule for a lost connection: what was in progress is
dropped, a reconnect is a start (nothing is written before the PLC is read), and a held button's OFF that could not be
sent gets a sign that stays. A Modbus unit that stops answering, an OPC UA server that hangs, two drivers of one name
and the start and stop of the drivers are handled. **Read "Changed" before you update**: writes are refused in more
cases (and said), the OFF of a held button is no longer sent later, and two drivers of one name are told apart.

**Known issues** (to be fixed in 0.12)

- OPC UA client: a server that answers reads but stops sending its subscription's notifications is not noticed; the
  values stay as they were, shown as good (as in 0.10.0).
- OPC UA client: a lost connection is noticed after `timeout_ms` plus up to one second, longer while a write waits; the
  pause between tries grows to 30 s while the server is away, and nothing on the screen says when the next try is.
- Some signs and log lines name a reason less exactly than they could: an OFF dropped behind a write with no answer says
  "(no connection)", and the operation log says "no connection" for a write refused because the PLC was not read yet.

**Changed**

- Two drivers of one name - two of a type without `name`, or the same `name` written twice - are told apart: the second
  is `<name>#2`, the third `<name>#3` (in the order of `drivers`, switched-off ones counted too). That name is the one of
  its tags, its "No connection" alarm (`comm.<name>`), `sys.comm.lost.<name>`, the badge and its System > Driver page -
  the settings the device keeps for it in project.local.json were already kept so. The first of a name keeps it: a driver
  alone with its name keeps its alarm and its settings. Look at a project with two drivers of one name: an alarm list, a
  lamp or a script that names `sys.comm.lost.<name>` meant the first; give each driver its own `name`.
- A driver of the project that does not run - its settings cannot be used (a `modbus_rtu` without `device` or `host`, a
  System > Driver Apply with such settings) or it did not start - is shown as a lost connection with its reason ("line:
  Not started: its settings cannot be used"): its tags greyed, the alarms on them not checked (`sys.alarm.unchecked`), its
  "No connection" alarm, `sys.comm.down`, its `status_tag` 0. Before, it was left out: its tags looked good.
- The OFF of a held button (`on_release`, jog / inching) is no longer kept for a reconnect (issue #452, rule A). When the
  connection is lost - also by a timeout that closes it - what was in progress is dropped: an OFF that could not be sent
  is shown ("Not sent: jog (no connection)") and is not sent when the connection is back. A reconnect is like a start:
  nothing is written before the PLC was read, what is read is the truth, and the HMI never sends anything by itself later.
  An OFF the PLC refuses (busy, an exception, an end code) or does not answer while connected is shown at once and stays
  ("Not sent: jog (refused by the device)") until a write of that tag is sent; it is not asked again - the operator
  decides and presses again. 0.9.1 and 0.10.0 sent the kept OFF first at the reconnect (0.10.0 also asked a refused one
  again after 1, 2, 4 ... 30 s, and handed a waiting one to the drivers started by System > Driver "Apply"); the
  "Release waiting to be sent" badge is gone. Unchanged: while connected the OFF is sent at once when the button is let
  go, disabled, hidden, deleted, its screen left, the screens reloaded or the runtime stopped, before what is written
  after it. **A project that relied on the OFF being sent after a reconnect must have the PLC drop held outputs itself:
  a communication watchdog in the PLC program - a heartbeat that the HMI changes all the time, and the PLC resets the
  jog bits when it stops changing** (README, "Commands that are ON only while a button is pressed").
- One way to simulate values: the `simulation` section. A driver of type `sim` (the same `items`) still works and always
  will, beside the section as before; `--check` advises to write its items under `simulation`, the designer no longer
  offers it among the drivers to add, and when it opens a project with one it asks once (while it runs) whether to move the
  items there - nothing is written until the project is saved. The shipped `demo` and `lcd35` projects use `simulation` now.
- The designer's Save writes a value given with another name in its official spelling (the table's names: a widget
  `obj` / `container` is written `panel`, schedule days `all` `daily`, a Modbus `area` `hr` / `ir` / `di` `holding` /
  `input` / `discrete`, a simulation `mode` `sawtooth` / `toggle` `ramp` / `square`, a driver `ethernet_ip` / `opcua`
  `enip` / `opcua_server`, and a value in another case in its own case). The runtime reads both alike; nothing else in the
  files changes. A driver without a `name` whose type is renamed gets the old type as its `name`, so its alarm "No
  connection", its `sys.comm` tags and the settings the device keeps for it stay as they are.
- Held buttons (rule A): the OFF of a held button that is not sent gets the lasting "Not sent: jog (...)" sign for every
  reason now - no connection, connected but the PLC not read yet, refused, no answer, does not fit the address, not
  writable, dropped from the queue when the connection went. A release made in the window after a (re)connect, before the
  PLC was read again, was refused with a sign that went after 10 s while the PLC kept the output ON (0.10.0 sent that OFF;
  rule A sends nothing later, so the person must see it). "Does not fit" and "no connection" of a release were short signs
  before. Nothing to change in projects.
- The lasting sign also ends when the tag is read from its PLC, on the connection that is up now and after the OFF, at the
  value of the OFF (the PLC holds it - switched off by its program or another panel; only the sign goes, nothing is sent),
  and when no held button's `on_release` writes the tag any more after F5, or no driver writes it any more after "Apply"
  on System > Driver. It stayed for good before.
- A row of a driver's map (and of the OPC UA server's `tags`) with an `access` that is not `ro`, `rw` or `wo` - `"r0"`,
  `"read"`, `"writeonly"`, a number - is read only now (issue #452). It was taken as `rw`, and the HMI wrote the value to
  the device. The log says it once, when the driver reads its map ("unknown access "r0": read only"), and `--check` and
  the designer's list of problems name the row. Any case of the letters is still taken (`"RW"` is `rw`; advice to write it
  in small letters). **A project that relied on such a row being written: write `"rw"` (or `"wo"`).**
- `system_access.hold` with a corner the runtime does not know (`"middle"`, `"top-left"`) means no corner now: holding a
  corner does not open the system settings (issue #452). It was the top left corner - a way in that the project did not
  ask for. The log says it at the start, and `--check` and the designer say it as a problem. A button with
  `{ "action": "system" }` still opens them; write the corner (`"top_left"` ...) to keep one.
- Two drivers of one name where the first is switched off (`"enabled": false`): the one that runs is `<name>#2` (switched-off
  entries count, so that switching one off moves no other name, and the settings the device keeps for each one in
  project.local.json stay with it - they were kept under `<name>#2` already). Up to 0.10.0 the running one was `<name>`:
  `sys.comm.lost.<name>` and its "No connection" alarm `comm.<name>` are now `sys.comm.lost.<name>#2` / `comm.<name>#2`. An
  alarm, a binding or a script on the old tag must name the new one (or give each driver its own `name`); `--check` says so
  for such a project, naming both tags.
- `hml_runtime --check` says more, from one table of the keys of a project (the designer's `schema.js`): what each key
  takes - its default, its range and whether it is a whole number, its unit, its values and the other names the runtime
  takes for them. A device does not install a project with problems, so what is new is advice wherever the device takes
  the value; run `--check` once and look at the advice:
  - A number of which the runtime takes the nearest is advice that names it ("mail: queue 1000: 1 .. 500 (a whole
    number) - the device uses 500"): `commit_s` of the logs (1 .. 60), the `mail` and `uploads` numbers (`timeout_ms`,
    `retry_s`, `retries`, `queue`, `keep`, `alarms.min_interval_s`), `recipes.verify_ms` (0 .. 60000) and `level`,
    `scanner.gap_ms` (5 .. 1000) and `min_length`, `ack_level` / `shelve_level` / `flood_count` / `flood_minutes` of
    the alarms, an alarm delay above an hour, the `interval_ms` of a data log group (100 at least with trigger
    "interval") and of a published MQTT row (100 .. 86 400 000) and its `qos`, a trend's `range_s` above 366 days, an
    alarm summary's `days` above 3650, `sound.alarm_every_s` above 3600. The runtime still decides its own limits:
    nothing it does has changed.
  - Another name or another case of a value that the runtime takes too is advice that names the official one: a Modbus
    row's `"area": "hr"` / `"ir"` / `"di"` and any case (`"hr"` was a problem: "not holding, input ..."), a widget
    `"type": "obj"` or `"container"` (a panel; `"obj"` was an unknown type, a problem), a simulated `"mode": "sawtooth"` /
    `"toggle"` and any case, a schedule's `"days": "all"` and any case. They stay accepted. (A row's `"access"` keeps
    its own check, the drivers' rules.)
  - A word where the table has values (`locale.date`, `scanner.end`, `sound.output`, a widget's `mode` ...) that is no
    text at all (`"date": 5`) is advice: the runtime takes the default, as for a key that is not there (for
    `scanner.end` this was a problem).
  - Problems are what they were (the words are the table's now: "bars 100: 1 .. 48"). New is only a value that is no
    text and no number where `--check` already refused a number outside the range and read only a number:
    `screen_saver.after_s`, an alarm's `delay_ms` / `clear_delay_ms` / `deadband`, `remote.port`, `sound.volume` /
    `gpio` / `alarm_every_s`, `held_feedback.after_ms`, a driver's `comm_alarm.delay_ms` (`"after_s": "60"` was refused
    before as well; `null` or a list is now refused too - the runtime takes its default there without a word).
- The designer's problems list says the same, in the same words: the numbers of the drivers (ports, units, racks and
  slots, routes, times: the designer checked none of them), the ranges and the values of the sections, the widgets and
  the rows of the drivers. The hint of a field shows its default and range from the table ("default 50 · 1 .. 500"),
  the empty field shows the default, and a number field's arrows stay inside the range. The system log page no longer
  offers `commit_s` and `max_size_mb` (the system log reads neither; `--check` still takes them).
- The skill has `reference/settings.md`: the default and the range of every key of project.json outside the screens and
  the drivers (with `key_management.enabled`: on a device true, on a PC false); `widgets.md` and `drivers.md` give them
  for the widgets and the drivers.
- What a screen writes to a tag - a widget (a field, a slider, an arc, a list, a switch, a checkbox), a button's `set` /
  `toggle` / `inc` / `dec` (also in `on_release`), a popup's `set`, the date / time widget and the actions of a schedule or
  of the scanner's `on_scan` - goes one way now (issue #452): the tag changes only after every check that could keep the
  value from the device, and never shows a value that was not sent for one of them. What is different:
  - The `value` of a `set` (a button, a popup, a schedule) that the tag does not take is not written: outside the tag's
    `min` / `max` (it was written as the nearest limit), a fraction for an `int` tag (it was rounded), a text that is no
    number for a number tag (`"1x"` was 0). The badge says "Not sent: <tag> (invalid value)"; `--check` and the designer
    named such a constant before and now say "it is not written". The choice of a dropdown or a roller outside the tag's
    limits is refused the same way (a red note). Only a slider, an arc and `inc` / `dec` stop at the limits.
  - A row that does not write the tag - `"access": "ro"`, a Modbus input, an SLMP bit of a word - and a row outside
    `write_ranges` are refused before the tag changes, for every PLC driver: "Not sent: <tag> (not writable)" /
    "(not in write_ranges)". SLMP, FINS, S7 and EtherNet/IP said nothing and the screen showed the new value (Modbus said
    "not in write_ranges" but showed it too).
  - While the driver has not read its PLC yet since the connection came, a write is refused as while it is away ("Not
    sent: <tag> (no connection)"); the tag showed it until the first read, and nothing was said.
  - A tag the runtime reports (`sys.screen`, `sys.alarm.*`, `sys.user.*`, `sys.mail.*` ...) is not written by a widget or
    a popup's `set` either - only a button's `set` refused it ("Not sent: <tag> (not writable)").
  - The operation log has one line for each such write, written or not ("(not written: invalid value)", "(not written: no
    connection)" ...): a popup's `set` is in it now, and a write to a device also when the tag held that value already
    (it was sent). A value typed into a field that the tag does not take is in it too.
- A code scanned into the scanner's `tag` and a value written in System > Tags go the way a screen's write goes now
  (issue #452): the tag changes only after every check that could keep the value from the device. What is different:
  - A row that does not write the tag (`"access": "ro"`, a Modbus input, an SLMP bit of a word) and a row outside
    `write_ranges` are refused before the tag changes ("Not sent: <tag> (not writable)" / "(not in write_ranges)"; System
    > Tags also says "Not written: the driver does not write this tag." / "... not in write_ranges."). The tag showed the
    value, and SLMP, FINS, S7 and EtherNet/IP said nothing.
  - While the driver has not read its PLC yet since the connection came, nothing is written ("(no connection)"); the tag
    showed the value until the first read.
  - A scanned code the tag does not take (no number, a fraction for an `int` tag, outside the limits) is said on the
    screen too ("Not sent: <tag> (invalid value)"), not only in the system log; the operation log has one line for each
    scan written into `tag` or refused, with `***` for the values. The code itself is in no log (it may be the number of
    a badge or a card): the system log says what was wrong with it ("the value given is not a whole number" ...).
  - System > Tags: the tags the runtime reports (`sys.screen`, `sys.alarm.*`, `sys.user.*` ...) are still not written,
    now with the badge and a line in the operation log, nor the fields of the other system pages (the tag store's guard
    lets only a person typing on that page write them); the other `sys.` tags are written as from a screen (`sys.lang`,
    `sys.sound.*` ...). Every refusal is a `monitor` line in the operation log ("(not written:
    ...)"); a write to a tag of the HMI that already held the value is not logged any more.
  - `sys.health.*`, `sys.comm.*` and `sys.log.*` count as tags the runtime reports: not written by a screen, a script or
    System > Tags ("(not writable)"). They are what the device and the drivers report; System > Tags never wrote them,
    and the one rule would have let it.
- Writing a recipe and a data transfer go the way a screen's write goes now (issue #452): every check that could keep a
  value from the device is made before a tag changes. What is different:
  - A recipe with one item that would not be written now writes no item. Before, only the values (type, `min` / `max`)
    and the connection were checked first: an item on a row its PLC does not write (`"access": "ro"`, a Modbus input, an
    SLMP bit of a word) or outside `write_ranges` was put into the tag and dropped by the driver, the other items reached
    the PLC, and the check after the write reported the difference ("the PLC holds other values") - the PLC held a mix.
    Now `sys.recipe.status` says "recipe 'A' not written: 'temp_sp': 'plc' does not write it (not in write_ranges)" and
    nothing is written. The same for a tag the runtime reports (`sys.screen`, `sys.alarm.*` ...) or a field of a system
    page in `items` ("... it is reported by the runtime"), which were written (or dropped by the tag store's guard while
    the recipe said "written").
  - A recipe is not written either while a PLC of its items is connected but not read yet since ("the PLC is not
    connected (...)", as without a connection); its values went into the tags and the driver dropped them.
  - The operation log keeps one `recipe` line per recipe written and none for a recipe that is not written, as before.
  - A transfer to a destination that its driver does not write (a read-only mapping, outside `write_ranges`) is not
    written: the state is `destination: not writable` (System > Transfers: "Destination: not writable", de / ja / zh),
    the log says why and the "Not sent" badge names the tag - once, and again when the source changes, not at every
    period of a `cyclic` one. Before, the destination tag showed the value although nothing was sent (Modbus showed the
    badge at each write, SLMP, FINS, S7 and EtherNet/IP said nothing), and the transfer counted it as written.
  - While the destination's driver is connected but has not read its device yet, a transfer waits ("destination:
    reading"), as after a reconnection; the tag took the value and the driver dropped it.
- `tests/compare` has two new scenarios, pinned against v0.9.1: `mb_recipe` (a recipe with an item outside
  `write_ranges`: the difference above, `tools/compare/expected/mb_recipe.txt`) and `mb_transfer` (a transfer within a
  PLC and one to a PLC that is away: the same as v0.9.1).
- A script's `tag.x = v` and `--set tag=value` of a normal start write the way a screen's write goes now (issue #452):
  every check that could keep a value from the device is made before the tag changes. What is different:
  - Scripts: a number is checked as a text was. Outside the tag's `min` / `max` it is an error of the script and is not
    written (`tag.speed = 250` was written as 100 without a word, `tag.speed = "250"` was an error); so is a fraction
    for an `int` tag (`tag.count = 12.7` was written as 13; `26 / 2` is 13.0, a whole number, and is written), and
    `nan` for a bool tag is an error too. Fit the value in the script (`math.min`, `math.floor`), or catch the error with `pcall`.
    The words of a bool are taken in any case, as everywhere else (`"TRUE"`, `"On"` were errors in a script).
  - Scripts: a write the device cannot take now - no connection, its row is `"access": "ro"` (or a Modbus input, an
    SLMP bit of a word) or outside `write_ranges` - is not written and is no error: the tag keeps its value, the script
    goes on, the log says it once per tag and reason (again after a write of the tag went through) and the "Not sent"
    badge names the tag. Before, the tag showed the value although nothing was sent (Modbus said so for
    `write_ranges`; SLMP, FINS, S7 and EtherNet/IP said nothing). A script that writes a PLC tag to play the machine
    while the PLC is away (the demo's `pump`) no longer moves that tag.
  - A `startup` script and `--set` that write a PLC tag before its driver read the device since the start: as before,
    nothing is sent; now the tag keeps its value too (it showed the value until the first read), the log says
    "'plc' has not read its device since the start", and no badge is shown (it is the start, not a write that failed).
  - `--set` of a normal start refuses a tag the runtime reports (`sys.screen`, `sys.datetime`, `sys.alarm.*` ...:
    they were set and overwritten by the runtime) and a row its PLC does not write, says why in the log
    (`--set: 'x' is not written: ...`) and has a `write` line in the operation log. `--check --set` is unchanged: it
    draws a state, writes to no device, and may set any tag.
  - The operation log has no line for a script's write, written or refused, as before (the action that ran the script
    has its `script` line).
- `tests/compare` has a new scenario pinned against v0.9.1, `mb_script_writes` (a script writes a PLC tag in range,
  outside `min` / `max`, a fraction for an int, a text, a read-only row; a startup script and `--set` write PLC tags
  before the first read): the two refused numbers above are the difference, `tools/compare/expected/mb_script_writes.txt`.
- A command from MQTT (a message on a subscribed topic) and a write of an OPC UA client to the server go the way a
  screen's write goes now (issue #452): every check that could keep the value from the device is made before the tag
  changes. They are outside access: nobody at the panel did it, so a refusal gets no "Not sent" badge and no line in the
  operation log (as before, neither has one) - the peer is answered instead. What is different:
  - OPC UA server: a write that is not written is answered with a Bad status that says why, and the tag keeps its value.
    It was `Good` (and the tag showed the value) when the tag's PLC was away or not read yet, when its row is
    `"access": "ro"` (a Modbus input, an SLMP bit of a word) or outside `write_ranges`, and when the tag is one the
    runtime reports (`sys.screen`, `sys.alarm.*` ...) or a field of a system page - although nothing reached the PLC:
    `BadNotWritable` for the tag and the row, `BadNoCommunication` for a PLC that is away, `BadWaitingForInitialData` for
    a PLC that is connected and not read yet. Unchanged: `BadNotWritable` for an `ro` node and for every node with
    `"security": "none"` without `allow_insecure_write`, `BadTypeMismatch` for another type, `BadOutOfRange` for a value
    outside `min` / `max`, NaN and a text over 256 bytes.
  - MQTT: such a command is refused the same way (the tag keeps its value; it showed the command until the PLC was read
    again, and the log said `mqtt: x = 7` as if it was taken). The log says it once per topic and reason
    (`mqtt: 'cmd/sp' -> sp refused: no connection to 'plc'`), again after a command of that topic went through. Such a
    command (or a client's write) could also bring up a "Not sent" badge from the PLC's driver ("no connection"; Modbus:
    "not in write_ranges"); that badge is gone. Unchanged: a value that is no number, outside `min` / `max`, over 256 bytes or not UTF-8 is
    refused and logged at every message, retained messages are ignored unless `accept_retained`, exact topics only.
- `tests/compare` has a new scenario pinned against v0.9.1, `mqtt_in_writes` (a fake broker sends commands to PLC
  tags: in range, out of range, to an `ro` row, to a PLC that is away, while the PLC is down): what the PLC gets is the
  same; the tags that showed refused commands are the difference, `tools/compare/expected/mqtt_in_writes.txt`. The fake
  broker (`tools/compare/fake_mqtt.py`) sends messages of a scenario's `broker_send`.
- A value that the PLC's address does not hold is refused before the tag changes, for every writer that goes the one
  write pipeline (issue #452): a screen's widget or button, the OFF of a held button, a popup's `set`, a schedule, the
  scanner, System > Tags, a recipe, a transfer, a script, `--set`, MQTT and a write of an OPC UA client. "Does not
  hold" is what the driver itself would refuse when it sends: a number outside the row's type (70000 or -5 for a
  `u16`, 40000 for an `s16`, 300 for an S7 BYTE; after `scale` / `offset`), a text longer than the row's `length` /
  an S7 STRING / a Logix STRING (82), a number outside BCD (FINS `bcd16` / `bcd32`), a value that is no value of the
  EtherNet/IP tag's type. Each driver asks ONE function of its own for it - the one it makes the bytes it sends with -
  so the question before and the send cannot disagree. Before, the tag took the value (the screen showed it until the
  next read, a `wo` row for good) and the driver refused it afterwards.
  - The screen: "Not sent: x (does not fit the address)" as before, and the operation log has
    `(not written: does not fit the address)` instead of the value (it said the value was written).
  - System > Tags: "Not written: the value does not fit the address in the device." (de / ja / zh).
  - A recipe with such an item writes no item (`recipe 'A' not written: 'sp': 'plc' cannot write it: 70000 does not
    fit u16 (0 .. 65535)`); a transfer's state is `out of range`, said once (badge, log) and again when the source
    changes; a script gets no error (the tag keeps its value, the log says it once per tag); MQTT says it in the log
    once per topic; the OPC UA server answers `BadOutOfRange` (it was `Good`).
- `Tag::set` no longer puts a number at the tag's `min` / `max`: every writer for a person or the project is fitted by
  the pipeline first (refused; the nearest limit for a slider, an arc, `inc` / `dec`). What is left writing tags
  directly is the runtime itself - the drivers' reads, their status tags, the heartbeat, the simulation and the `sys.*`
  tags; the simulation keeps its values inside the tag's limits as before. A driver's `status_tag` that has limits
  without 0 / 1 in them now shows 0 / 1 (it showed the nearest limit).
- Modbus: a tag that changes although no one wrote it through the pipeline (read by another driver) no longer brings
  up "Not sent: x (not in write_ranges)" for a row outside `write_ranges` - the pipeline says it for writes.
- `tests/compare` has a new scenario pinned against v0.9.1, `mb_misfit` (writes that do not fit Modbus rows: an
  int32 into a `u16`, a negative into a `u16`, 40000 into an `s16`, a value the scale turns outside the word, a held
  button whose OFF does not fit): what the PLC gets is the same - neither release sends them -, the tags that showed
  the values are the difference, `tools/compare/expected/mb_misfit.txt`.

**Added**

- A heartbeat for the PLC drivers (Modbus TCP / RTU / ASCII, SLMP, FINS, S7, EtherNet/IP, the OPC UA client):
  `"heartbeat_tag": "hmi_beat"` among the settings of the driver (and `"heartbeat_ms"`, default 1000, 100 .. 60000) writes a
  number that counts 0, 1, 2 ... up to 32767 (or the tag's `max`) and then from 0 again, to the tag's address in that
  driver's map. The main loop of the HMI counts it, so a frozen screen stops it too; it is written only while the PLC is
  connected and was read once, is not in the operation log, and a refusal is said once (the log and the badge). The PLC
  drops the jog / held outputs when it stops changing - README "Heartbeat" has the ladder. The tag must be an int tag the
  driver writes (`rw` / `wo`, inside `write_ranges`) to a word, not a bit (a coil, a bit device, a BOOL never changes):
  `--check` and the designer's problem list say so otherwise, and
  `--check` advises a heartbeat for a project with held buttons (`on_press` / `on_release`) that has none. The designer
  offers both fields on the driver's page. It replaces the Lua script the README suggested before.
- A held button (jog / inching: `on_press` and `on_release`) can name the PLC's "jog active" tag, apart from the tag it
  writes: `"held_feedback": "jog_active"`, or `{ "tag": "jog_active", "after_ms": 2000, "enabled": true }` (issue #452).
  When nobody holds the button - none of the buttons that name that tag - and the tag stays ON for `after_ms` (default
  2000), the project's alarm `held.jog_active` "jog_active is ON while nobody holds the button" (critical) is raised. It
  is checked all the time, not only after a reconnect; it clears when the tag goes OFF (holding the button again does
  not clear it); while the tag has no value it is neither raised nor cleared - from the moment its driver's connection
  goes until the device was read again after the reconnect, and while it gives none ("not checked"). The screens are read
  again at every reload (F5) and the alarms follow; a tag with a template parameter (`${...}`) is not checked (advice). `"enabled": false` switches it off for that button and keeps the tag. It needs an `alarms`
  section. `--check` and the designer's problems name an unknown tag, a widget that is no held button and a project
  without `alarms`; the designer edits it under the button's events. It tells the operator - the PLC's watchdog (a
  heartbeat) is still what stops the machine.
- `--check` and the designer's problems list advise on a driver of another type name (`ethernet_ip`, `opcua`) and on a
  driver of type `sim`; the `mode` of a `sim` driver's items has the same other names as `simulation` (`sawtooth`,
  `toggle`, any case).
- `--check` and the designer's list of problems give advice (issue #452) - the check still passes:
  - a project with a PLC driver (Modbus, SLMP, FINS, S7, EtherNet/IP, OPC UA client) and no `users`: without users
    anybody who holds the corner for 3 s opens the system settings;
  - `call` with `lang.set`, `user.login` or `user.logout`: use the action `language`, `login` or `logout` (the runtime
    still takes them; the designer no longer offers them in the list of functions);
  - a `textarea` bound to a tag of a PLC: use a data display with `"input": true` - a textarea writes the tag at every key.
- `--check` and the designer say a problem for `call` with an internal function - `user.key`, `user.select`,
  `user.cancel`, `system.refresh`, `system.leave`: a project cannot use them. The designer no longer offers them. The
  designer's status bar shows "no problems, N advice" when there is only advice, and its list shows the advice after the
  problems.
- For contributors: a test of the keys of a project (`node tools/spec_drift.js`; CTest `spec_drift` and the CI). Every key
  the runtime reads in a section, a list, a widget or a driver must be in the table of keys (the designer's `schema.js`) and
  every key of the table must be read there; a default that a hint of the designer or the README states must be the
  runtime's. The differences known today are listed with their reasons in `tools/spec_drift_allow.txt`; a new one fails
  and says what to do.

**Fixed**

- A PLC tag that is also published to MQTT took the broker as its device (the last driver that named the tag): a button
  wrote it while the PLC was away (shown ON, not refused, "Not sent" not said), was refused while the broker was away
  although the PLC was there, was greyed and recipe-checked by the broker, and a held button's release kept over System >
  Driver Apply was handed to the MQTT driver, which dropped it (the PLC kept the ON). A tag only published - a tag of the
  HMI - could not be written while the broker was away. A tag's device is now the PLC driver whose `map` reads or writes it
  (Modbus, SLMP, FINS, S7, EtherNet/IP, the OPC UA client); an MQTT `publish` / `subscribe` and the OPC UA server never make
  it one. A tag in the maps of two PLC drivers belongs to the one that writes it, else to the first; the transfers take the
  same device (they took the first driver that named the tag) and still wait for the broker of a tag that is only on MQTT.
- The second of two drivers of one name could not write its tags: "'modbus_tcp' does not write it (not writable)" - the
  write was asked of the first driver of that name (since #453; 0.10.0 and 0.9.1 sent it). One of the two going away also
  greyed the tags of both. `--check` and the designer's problem list now advise to give each driver its own `name`.
- A transfer whose source tag is read by two drivers waited only for the first of them: while the other was away the
  transfer wrote a value the display showed greyed. It waits for all of them now, and names the one that is away.
- `"system_access": { "hold": false }` (or `0`, `null`) opened the top left corner: a value that is not a text fell back
  to the default without a word. It means "no corner" now, and `--check` names it as a problem, like an unknown corner.
- The lasting "Not sent: jog (refused by the device)" sign of a held button's OFF that did not arrive went away when the
  same tag was refused again (jog pressed again while the PLC was away): the new sign took its place and expired after
  10 s while the PLC still held the ON. It also went when 16 other "Not sent" notices came. A lasting sign now stays until
  a write of the tag is sent: a later notice of the same tag is shown beside it, the limit of 16 drops the oldest notice
  that is not lasting, and the lasting ones are said first in the sign (never cut off by "...").
- The operation log merged a write that went out and a refusal of the same tag within a second into one row: "set 50"
  sent then "set 200" refused left only `sp 0 -> (not written: out of range)` - the 50 that reached the PLC was not in the
  audit; the other way round the refusal was hidden. Only rows of the same outcome are merged now (written with written,
  as a slider dragged; a refusal only with the same refusal).
- The console log (`hml.log` on a device): "(the line above came N more time(s))" is printed at the level of the line
  it counts. It took the level of the line that came next, so a repeated INFO line (a script that logs every second)
  followed by a warning read `[hml WARN ] (the line above came 1 more time(s))` - and the warning above it looked as if
  it had come twice (a startup script's "not written" seemed to run twice; it runs once).
- Modbus RTU / ASCII with several units on one line: when one unit stopped answering while the others did, its tags kept
  their last values shown as good ones, alarms on them stayed active and counted as checked, and a write to one of them
  ("inc b") changed the tag on the screen although it never reached the unit - the only sign was "Not sent: b (no answer)"
  for 10 s. Until the unit answers a read again, its tags have no value now (greyed, "No value", alarms on them not
  checked, `sys.comm.no_value`), a write to one of them is refused before the tag changes ("Not sent: b (no answer)"), and
  the badge names the unit ("line unit 2: no answer"). The same for Modbus TCP through a gateway to several units, for a
  unit the gateway says does not answer (exception 0x0A / 0x0B; it was taken for a refused address).
- Every PLC driver: a write that got no answer left the tag showing the value that was not sent. A tag the driver reads has
  no value now (greyed, "No value") until it is read again; a tag only written (`"access": "wo"`) keeps it.
- A command from MQTT or a write of an OPC UA client that came while the drivers were stopped (a reload, System > Driver
  Apply) could look at a driver already deleted, and was then taken as written without reaching the PLC (seen in the
  tests as a race). The driver it asks is held until the check is done.
- `tools/compare`: `fake_modbus.py --framing rtu` (a Modbus RTU line through TCP) and the plan steps `silent+<unit>` /
  `answer+<unit>`; scenario `rtu_silent_unit`. Its differences from 0.9.1 are the fix above: `b` no longer shows 10 (never
  sent) after "inc b" to the silent unit, and `sys.alarm.unchecked` / `sys.comm.no_value` are 1 while the unit is silent.
- Modbus: a unit that answered writes but not reads (a read block it does not have, a gateway answering 0x0B to reads) and
  was written all the time - the heartbeat, a script - was said "answers again" and "does not answer" every poll cycle: two
  lines of the system log a cycle (about 6 a second, alternating so the repeat folding could not fold them: the system log
  was overwritten in hours), the badge never named the unit ("line unit 2: no answer"), and writes to it passed although
  they are refused until it answers a read. A unit with rows its driver reads is marked and cleared by reads only now: said
  once, as in 0.10.0; a unit only written (`"access": "wo"` rows) is still cleared by an answered write.
- OPC UA client: a server that stopped answering while its TCP connection stayed open (a server that hangs, a link that
  swallows the answers) was not noticed - the values were shown as good, `status_tag` stayed 1 and `sys.comm.down` 0 for
  13 s and more. The client now asks the server's state every `timeout_ms` / 4 (0.1 to 1 s); a question, read or write
  without an answer within `timeout_ms` is a lost connection: the values go grey, `status_tag` goes to 0, the badge comes
  after the grace time, and the session is made again after `reconnect_ms` - the nodes are read before anything is written.
- OPC UA client: a write that got no answer (BadTimeout, BadSecureChannelClosed, a closed session ...) was taken as a
  refusal of the server: the tag kept showing the value that was not sent, and a write the server had received was said to
  be "refused by the device". It is now "no answer" - the tag has no value until it is read again - and the connection is
  made again. Only a Bad status of the server about the value or the node (BadNotWritable, BadTypeMismatch,
  BadOutOfRange, BadUserAccessDenied ...) is a refusal.
- OPC UA client: a server that took the TCP connection and closed it at once was connected to about 230 times a second,
  whatever `reconnect_ms` said. Each try now ends there, and the next one comes after `reconnect_ms` (doubling up to 30 s).
- OPC UA client: a gateway server's status for one node (BadNoCommunication, BadCommunicationError, BadTimeout ... - the
  device behind that node is away; Tsukuraku's own `opcua_server` answers so) was taken as a lost connection: the client
  dropped and made its session again at every write to that node - with a heartbeat at every beat -, greyed every tag and
  left a session on the server each time. It is the server's answer about that node again, as in 0.10.0: the write is
  "refused by the device", the node's value is greyed, the connection and the other nodes stay. Only a request the server
  does not answer at all is a lost connection.
- OPC UA client: each lost connection left its session on the server for 20 minutes (the session timeout the client asked
  for); Tsukuraku's `opcua_server` takes 20 sessions, so after 20 losses no client could connect until the old ones timed
  out. The client now asks for 4 x `timeout_ms`, at least 10 s: a lost session goes soon, a live one is kept by the
  client's question every `timeout_ms` / 4.
- An EtherNet/IP driver written with its other type name `"ethernet_ip"`: alarms on its tags did not wait for the
  controller's first value (they did with `"enip"`), so a tag's initial value could raise or clear an alarm at start.
  The kinds of driver that talk to a device are one list now, used everywhere.
- A reconnect is a start now for every PLC driver, as it was said to be: after every (re)connect nothing is written before
  the driver has read its whole map again on that connection. SLMP, FINS, S7 and the OPC UA client took writes as soon as
  the connection was back, because the read of the first connection counted for every later one: a value
  another station had set while the PLC was away (D100 = 50) was never shown, and an `inc` pressed right after the
  reconnect wrote the old value plus one over it (6, 7 ... instead of 51). Same in 0.10.0 and 0.9.1. Until the read the
  write is refused as at the start ("Not sent: <tag> (no connection)", the log says "not read yet"), the heartbeat waits,
  and the values are greyed and count as without a connection (the badge "No connection" after 3 s,
  `sys.comm.lost.<driver>` = 1) - they were shown as good although they were the ones from before the connection. The
  OPC UA client reads the values of all its nodes once its subscription is made, and that read is its round. Modbus TCP /
  RTU / ASCII and EtherNet/IP say "connected" only after a round that answered and were not affected (EtherNet/IP only
  when that round was not complete) - `tools/compare` scenarios `slmp_reconnect`, `mb_reconnect`.
- The `status_tag` of a PLC driver (a project's "PLC OK" lamp) goes to 1 only once the PLC was read completely on the
  connection, with every PLC driver and after every reconnect. SLMP, FINS, S7 and the OPC UA client set it at the
  connect, while the values on the screen were still the ones from before.
- `"system_access": "none"` (or `false`, `null`, `[]` - anything that is not an object) opened the top left corner without
  a word. It means "no corner" now, the log warns, and `--check` names it as a problem. The device, the deploy's question
  about access and `--check` read the section with one reader.
- Modbus: a unit with only write-only rows (`"access": "wo"`) that did not answer one write - a timeout on an RTU / ASCII
  line, a gateway answering 0x0A / 0x0B - refused every later write ("unit 2 does not answer") until a restart or Driver
  Apply, also after it answered again: nothing reads such a unit, so nothing brought it back (the OFF of a held jog whose ON
  got a late answer was refused too). Only a read marks a unit as not answering now, and any answer - to a write too - ends
  it; a write without an answer is said for itself ("Not sent: cmd (no answer)") as in 0.10.0.
- A write-only tag whose write got no answer stayed "No value" for good, its alarms not checked, also after later writes
  were answered. Only a tag that its driver reads has no value after a write without an answer; a tag it only writes keeps
  the value written (its sign is "Not sent: <tag> (no answer)"), and a tag another driver reads is not touched.
- A write refused - also the OFF of a held button, whose sign stays - because the PLC was connected but not read yet on that
  connection said "(no connection)" while the PLC's lamp was on. It says "(not read yet)" now (Japanese, German, Chinese
  too).
- `tools/compare`: scenario `rtu_wo_unit` - a unit only written goes silent at 2.5 s and answers again at 4 s; every press
  after that reaches it.
- Designer: the hint of `commit_s` said "default 5" in every log section. The runtime writes the alarms and the
  operation log every second: the hint now says 1 there, 5 for the data log, and no default for the system log (which
  does not read `commit_s`). The README's sentence about `commit_s` says the same.
- Hints of the designer that told a default or a range the runtime does not have, or none at all: every widget's
  `refresh_ms` (trend 2000 from 250, bar chart 10 000 from 1000, XY chart 250 from 50, log view 2000 from 500 or 0,
  alarm summary 5000 from 1000 or 0 - one name, five defaults), the three `interval_ms` (a script 10 at least, a data
  log group 100 at least, an MQTT row 100 .. 86 400 000), the numbers of the drivers, and the numbers the runtime
  takes the nearest of (`commit_s`, the mail and upload numbers, `verify_ms`, `gap_ms`).
- A table cell `{ "tag": ..., "text": ... }` (the text is shown while the tag is not there) was "unknown key text".
- MQTT / OPC UA server: a write to a PLC tag is refused unless its PLC driver runs, is connected and has read the device.
  A PLC driver that did not say yet whether it is connected - one being made while the drivers start again (a reload,
  System > Driver Apply) - counted as a driver without a connection to lose, like a simulation, and let a value written
  from the network through with the PLC away: the tag showed it as if the PLC had it, although nothing was sent.
- MQTT / OPC UA server: a value written from the network just before the drivers stop (the runtime stops, a reload,
  System > Driver Apply) could stay on the tag without having been sent to the PLC. It is now sent before the drivers stop.
  A value that comes while they stop is refused.
- A value that comes by an MQTT `subscribe` was no longer greyed while the broker was away, and its alarms stayed
  "checked" (since the tag's device became the PLC only); a tag one PLC reads (`"access": "ro"`) and another writes
  (`"wo"`) was greyed and its alarms "not checked" only when the one that WRITES it went away. A tag now has two: the
  driver a write goes to (the PLC, as before - an MQTT broker or the OPC UA server never) and the drivers that feed its
  value (a `map` row that reads it, an MQTT `subscribe`; not a `publish`). The stale look, "Alarms not checked", the
  recipe check and the source of a transfer follow the drivers that feed it - any one of them away is enough. A tag only
  published stays the HMI's: never greyed.
- Held button feedback (`held_feedback`): the alarm never came when the PLC had been read before the alarms were loaded -
  the HMI started again while the PLC held the jog, or F5 added `held_feedback` to a screen. Its first look waited for a
  read and nothing looked again; now the value is looked at after the next complete read, and the delay counts from then.
- Drivers' maps: a type written in another case ("OPCUA_CLIENT", "Modbus_TCP") took a node / an input register as
  written by it when two drivers map one tag.
- EtherNet/IP and the OPC UA client no longer call a value that does not fit "refused by the device" (#452 BUG-3).
  Nothing was sent; the OFF of a held button kept a lasting "Not sent: jog (refused by the device)" sign for it. When
  the type is known before (EtherNet/IP: the row's `dtype`, or the tag was read; the OPC UA client: once connected,
  the node's data type) it is refused before the tag changes as above. When it is known only at the send (an
  EtherNet/IP `wo` row without `dtype`, at its first write) it is "(does not fit the address)", for 10 s like the other
  drivers' - also for the OFF of a held button. The log line of EtherNet/IP reads
  `enip: writing 'x': Row: 70000 does not fit UINT (0 .. 65535) - not written`.
- S7 and FINS: a write whose value did not fit, found when it was sent, counted as sent (#452 BUG-10; S7's check could
  not be reached, FINS's for BCD could). It is "(does not fit the address)" now - and with the check moved before the
  queue it is not reached by a write of the pipeline at all.
- README: a write of an OPC UA client is not clamped to `min` / `max` (it is refused; the line still said clamped).
- Writes: the writes of one action list went out in the order of the project's `tags`, not in the order they were written:
  `[ set sp 42, set go true ]` sent the start first when `go` was listed before `sp`, and a "write the setpoint, then start"
  handshake started on the old setpoint (0.9.1 and 0.10.0 too). Now every write reaches its driver in the order it was made,
  across tags - an action list, a script, a recipe's items (in the order of its `items`), the transfers - and each driver's
  queue keeps that order (Modbus, SLMP, FINS, S7, EtherNet/IP, the OPC UA client, MQTT `publish`: MQTT sent in the order of
  `publish`; a full queue moved a tag's newest value to the place of its older one). Between two drivers no order can be
  promised (README, "Actions"). A tag written twice before the drivers are told goes out once, with its last value, at the
  place of that last write: `set 1` then `set 0` in one action list is no pulse (it never was); `--check` and the designer advise it
  (advice, not a problem: such a project runs and installs) when an action list sets a tag twice. The comparison with 0.9.1 has a new scenario for it (`mb_write_order`).

## 0.10.0 - 2026-12-06

The fifth quality review, run by trying rather than reading: what a running project shows, writes and keeps is right in
more of the cases that happen on a plant floor - a PLC that refuses or goes away while a button is held, an alarm whose
suppress tag has no value, numbers of more than six digits, an export of a large log (it no longer stops the HMI),
the designer's Save and recovery, and who may operate a device after a deploy. **Read "Changed" before you update**:
`--check` finds more (a device does not install a project with problems), several values are shown more exactly, and
a few refusals are new. From this version on, every change is run against the previous release on the same projects
and simulated PLCs (CI), so that what a running project does cannot change without being written here.

**Changed**

- Designer: every box (a dialog, a question, a notice) keeps the keyboard. Tab goes round the box, Enter presses the
  highlighted button - never a red one, and not Deploy, Replace or Convert -, Esc is the box's own Cancel, and no shortcut
  (F1, Ctrl+S, Ctrl+Z, Ctrl+N, Ctrl+O, Ctrl+1..8, Delete, the arrows) acts behind it. A box that comes while another is
  open goes on top; the first one comes back when it is closed. Nothing to do; if you pressed Ctrl+S while a dialog was
  open, close the dialog first.
- Designer: "Load the files" (the project was changed outside) is a red button and no longer the highlighted one; Enter
  keeps the changes made in the designer. "Discard them" in "Restore the unsaved changes?" is red as well.
- Designer: a window whose project has no file yet, and a second window on a project, keep their unsaved work in a copy
  of their own. Such a copy is not offered by a "Restore?" question any more but in the list "Unsaved work that was left
  behind", shown at start when copies exist that no open designer works with. Open the one you want as a new project.
- Designer: a failed Save and a project that cannot be opened are said in a box that stays until it is closed (they were
  messages that disappeared after a few seconds).
- Designer: a project cannot be saved into the root of a drive (`Q:\project.json`): the designer asks for a folder with a
  name there. Use a folder.
- Designer: the screen tab of the start screen is marked with an arrow (it was a dot, like the mark for "not saved"); the
  Save button shows the dot while there are unsaved changes.
- Designer: the tag that "Add tag" makes for the text of a label is a text tag (it was an int), unless the format of the
  label asks for a number (`%d`, `%.1f`).
- Designer: unsaved work is kept in files now (`%APPDATA%/hml_designer/recovery`, Linux `~/.config/hml_designer/recovery`), not
  in the browser storage of the designer. A copy an older version left is still offered once. Nothing to do.
- Designer: a screen file that is empty, missing or not valid JSON no longer stops the project from opening (not valid JSON did)
  and is no longer taken for an empty screen without a word (an empty file was). It opens as an empty screen, the designer says
  so, and Save asks before it writes over that file. Put the file back from a backup and open the project again.
- Designer: Save does not rewrite a file whose content did not change, and keeps the line ends (CR LF) and the UTF-8 mark a
  file had. A project kept in Git no longer shows every screen as changed after one Save. While a Save runs, and after one that
  was stopped, the project folder has `<file>.hmlsave` files and `.hmlsave`: leave them, the designer completes or removes them.
- Designer: the type of a tag made with "Add tag" from the problem list follows its use: a tag that an action sets to
  true / false is made a bool (it was an int).
- Held buttons (`on_press` ON / `on_release` OFF): an OFF that the PLC refuses - a Modbus exception such as 06 "busy", an
  end code of SLMP / FINS, an error of S7, EtherNet/IP or OPC UA - was given up, and the PLC kept the ON. It is kept now
  and asked again after 1, 2, 4, 8 and 16 s, then every 30 s, until the PLC takes it or the tag is written anew; the badge
  says "Release waiting to be sent: <tag> (refused by the device)" all that time. A release whose address the PLC does not
  have is therefore asked every 30 s for ever, with the badge up: correct the address (or the PLC's write protection).
- Alarms: a `suppress_tag` that holds no value of the machine (its address is refused, its driver is away for 3 s or more)
  does not suppress any more - the alarm is raised and counts as "not checked". An alarm that was silently suppressed this
  way comes now: look at the suppress tag's address when an alarm appears that never did.
- Alarms: `sys.alarm.unchecked` also counts the alarms of a driver whose connection is away (it counted only tags a
  connected PLC gives no value for), the badge shows "Alarms not checked: n" for them too, and an `alarm_banner` /
  `alarm_list` with nothing else to show says "Alarms not checked: n" instead of its "No alarms" text. A project that
  compares `sys.alarm.unchecked` with 0 sees it rise while a PLC is away.
- `datetime_input` writes only what was turned. What the widget has no roller for stays as the tag has it: the seconds
  without `"seconds": true` (they were set to 0), and the time of day of a number or text tag shown with `"mode": "date"`
  (it was set to 0:00; a tag that holds a date only, or 0, still gets 0:00). A project that relied on the seconds being
  cleared: give the widget `"seconds": true`, or clear them in a script.
- Exports run beside the screens (quality review 5, #434): `data_log.export`, `alarm_log.export`, `operation_log.export`,
  `system_log.export`, `alarm.export_summary`, the files of `upload.run` and the backup to a USB memory are written by a
  thread of their own. The action returns at once and the file is there a moment later - a script or a schedule that
  used the file right after the call has to wait for `sys.export.busy` to be 0 (new tags: `sys.export.busy`,
  `sys.export.status`, `sys.export.error`). `upload.run` puts a file in line when it is written, so `sys.upload.waiting`
  rises a moment after the call. While a file is written it is named `<name>.part`.
- A `string` tag holds 4096 bytes (UTF-8) at most, whoever writes it - a script, a driver, an initial value. A longer text
  is cut at a whole character and that is said once per tag in the log. A project that kept longer texts in a tag has to
  split them.
- Modbus: an address the unit refuses is said once per item in the log (`reading 'tag' (unit 1, holding:2000): the unit
  refuses: illegal data address (2)`), and once more when it can be read again - not as `exception fc=... code=...` at
  every poll. Who searched the log for `exception fc=` searches for `the unit refuses` now.
- `hml.log` on a device is 10 MB at most: at that size its content moves to `hml.log.1` (replacing the one before) and
  the file starts again.
- **`--check` finds more, and a device does not install a project that has problems** (a deploy, a project from a USB
  memory): run `hml_runtime <project.json> --check` (or look at the designer's list of problems) on your projects before
  the next deploy. What is new is in the entries below: a key the runtime does not read, a
  `write_ranges` that is not a list, a number of a driver outside its range, a screen that is too big with its template.
  A project that runs on a device goes on running; it is the next install that is refused until the project is corrected.
- `write_ranges` is read by one function for every driver that has it (Modbus, SLMP, FINS, S7, EtherNet/IP), for
  `--check` and for `--capabilities`. An S7 driver whose `write_ranges` is not a list (a text, a number, an object) writes
  **nothing** now and says so, as the other four always did - it was taken for "no limit", everything could be written,
  and `--check` passed. Write it as a list: `"write_ranges": ["DB1.DBB0-DB1.DBB99"]`. `--capabilities` no longer counts
  the rows of a driver whose `write_ranges` names nothing valid as values the project can write.
- `--check` knows every key of project.json from one table (the designer's `schema.js`, `projectKeys` and the fields and
  columns of each driver). A key that is not in it is said in every section - it was said in some: `"acess": "ro"` on a row
  of SLMP / FINS / S7 / EtherNet/IP (the row stayed writable), `"enabld": false` on a script, `"verfy_ms"` in `recipes`,
  a misspelled setting of a driver, a key of `recipes.books`, `key_management`, `font`, `display.touch`, `simulation`, a
  series of a chart, a line of a trend, a column of a table, a zone of a meter, the `labels` of an alarm list, an alarm
  summary, a recipe table and a trend. A project that passed may get "unknown key" lines now: each names a key the
  runtime never read. `length` and `bit` in a row of a Modbus map (never read) and `status_tag` on a `sim` driver are among them.
- The numbers among a driver's settings come from one table for the drivers, System > Driver and `--check`: `port`
  1 .. 65535, `poll_ms` 10 .. 3600000, `timeout_ms`, `reconnect_ms`, `keepalive_s`, `unit_id`, `rack`, `slot`, the route
  of SLMP and FINS. A `port` outside 1 .. 65535 in project.json or project.local.json is not used any more - the driver
  takes its default port and says so (99999 was used as 34463). Other numbers outside their range are the nearest allowed
  one, as before, and are said in the log.
- System > Driver refuses a number outside what the driver takes, with the range ("Port: 1 .. 65535 (a whole number)",
  in the language of the system screens), and an address that was emptied. Nothing is saved then, and the other entries
  stay as they were typed. It said "Applied" for port 99999 and for a poll interval of -1.
- A `"pin"` in project.json that is tried first - the same digit throughout (`0000`), digits in a row (`1234`, `9876`),
  fewer than 4 digits - is said by `--check` as `advice:` and listed by the designer (the project is still installed:
  the examples of 0.9.1 and before carried such PINs). Choose another PIN; a first PIN that is changed on the device
  before the machine is used says so with `"pin_temporary": true` on that user. A PIN kept as `pin_hash` cannot be looked at and is not. The designer says so when such a PIN is
  typed. The skill (`hml-screens`) tells the AI to choose a random PIN for every project and to name it in its report.
- The widgets of a screen's `template` count with every screen that uses it - that is what is built: for the limit of
  10 000 widgets a screen (the runtime does not build such a screen), 100 000 a project, and the "slow to open" warning of
  `--check` and of the designer. A screen of 5000 widgets on a template of 6000 was built with 11 000 and passed.
- `hml_designer --help` prints what the command line takes and ends; an option the designer does not know is said and
  ends with 2. It opened the designer window in both cases.
- System > Users: a new PIN is typed twice (PIN and Again); with one entry, or two that differ, nothing is saved and the
  page says why. A PIN of a user who may open the system settings is asked about before it is saved, and the first
  change of the users on a device says, before it is saved, that the device keeps its own list from then on. Nothing
  to do in a project; whoever adds users on the device types the PIN twice now.
- The stale look (a value whose PLC is away) is lighter: the colours go 30 % towards grey (60 %), a text alone is drawn
  at 80 % (50 %), and a text that would read worse than 4.5 : 1 against the fill behind it is put right while the
  widget is stale - white on an orange, blue or red fill becomes dark text on it. A stale widget that is disabled is
  drawn solid. A project that told stale from live by how dark it was: look at its screens once with the PLC away.
- The badge ("No connection", "Not sent" ...) folds by itself after 6 seconds on the system settings and the login
  screen (the symbol in the header stays; on a project's screens it stays open as before), and a tap beside a shorter
  line goes to what is under it.
- `datetime_input`: a number tag that is 0 holds no date (`datetime` and `date` mode). The rollers show the present
  date and time; east of Greenwich they showed 1 January 1970 and widened the years to 1970. A project that used 0 as
  "1970-01-01" on purpose: give the tag another value.
- `table`: only the rows in view are brought up to date every 250 ms; a row that scrolls into view shows its tags then.
- `--check` and the designer's list of problems count the cells of a `table` in the time a screen takes to open: a
  screen with a table at its limits (2000 x 32) is said now. It is built and works as before.
- A number as text is made in one place now, and is never rounded to six digits (it was `%g`): an `int` tag is a whole
  number with every digit (`1000000`, it was `1e+06` on a numeric display), a `float` the shortest text that reads back as
  the same number (`123456.7`, it was `123457`; `1234567.891`, it was `1.23457e+06`), written out in full from 0.000001 up
  to 1e21. That is what a screen shows without a `format` / `decimals`, what MQTT publishes, what a transfer puts into a
  string tag, what the alarm log, the operation log, the CSV exports (they were cut at ten digits) and the System pages
  hold. A float that a script or a `scale` computes and that is shown without a format has all its digits now
  (`33.333333333333336` where `33.3333` was shown; on a screen at most 15 significant digits, so 0.1 + 0.2 is `0.3`): give
  such a display `decimals` or a `format`. A program that reads the MQTT payloads or the CSV files gets more digits, and
  no exponent below 1e21.
- A 32 bit float read from a PLC (REAL of Modbus, S7, SLMP, FINS, EtherNet/IP; Float of OPC UA) is taken as the number
  it stands for: `20.1`, not `20.100000381469727`. The tag, the logs and MQTT hold `20.1`; written back it is the same
  float. A script that compared such a value with the long form sees the short one.
- An input field (`numeric_display` / `text_display` with `input`) that is confirmed with OK without anything typed writes
  nothing and leaves no entry in the operation log. It wrote the text it showed - the rounded value: `1234567` became
  `1234570`, and with `"decimals": 1` a tag of 0.15 became 0.1. A project that used "tap, OK" to send the shown value
  again: type the value, or use a button with `set`.
- A fraction for an `int` tag, a number outside the limits of the tag and what is not a number are refused by every writer
  of a typed or a sent text, in one check: an input field, System > Tags (`12.7` was written as 13), `--set` (the same), a
  scanned code for the scanner's `tag`, a recipe (typed or imported), MQTT, a client of the OPC UA server, a script that
  assigns a text to a number tag (`tag.n = "12.7"` is an error of the script now; `tag.n = 12.7` rounds as before), and
  a transfer from a string tag to an `int` tag (`"12.6"` is "bad value", it was written as 13 - a transfer from a float
  tag still rounds).
- System > Tags: nothing is written while the device of the tag is away - the page says "Not written: no connection to
  the device.", the badge says "Not sent", and the operation log records that it was not written (it said `tag = value`
  in green and recorded a write the PLC never got). The values of such a device are grey in the list. TRUE and FALSE
  are red, as Write is, and stand at the right of the bar.
- `popup` with `"set"`: a tag whose device is away is not written (it changed on the HMI only), as `set` is not.
- `dropdown` / `roller`: a bound value that is none of the options is shown as `? (7)` - 7 was shown as the last option,
  -1 as the first. The roller has that text as one more entry while it lasts; rolling to it writes nothing.
- A colour `map` (`bg_color`, `text_color`, `border_color`, `image_recolor`) without `default`: a value that is not in
  the map gives the widget its own colour back; it kept the colour of the value before. `--check` reports such a map on
  a number or a text tag: give it a `default` (the colour of "unknown").
- Modbus, SLMP, FINS: `"swap_words"` among the settings of a **driver** is not used, as it never was (the designer of
  0.9.1 offered it on the Modbus TCP driver; the runtime read `swap_words` in the rows of the map only). A project that
  has it reads and writes exactly as before. The runtime's log at the start and `--check` (as advice) name it. If every
  32-bit value of the device really has the other word order, use the new `"default_swap_words": true` - in the designer:
  the driver's page shows the old setting as "not used (it never was)" with one click to move it over.
- Drivers: an **address** among the settings that is outside its range - `port`, Modbus `unit_id` (also in a row of the
  map), S7 `rack` / `slot`, EtherNet/IP `slot`, the SLMP and FINS network / station / node numbers - is never made to fit
  any more (0.9.1 cut it to its bits: unit 300 talked to unit 44, port 99999 to port 34463). The driver is not started and
  is shown as a lost connection ("No connection" badge and alarm, its values greyed, its status tag false); the log says
  why, and `--check` reports it as a problem. Correct the number. Modbus TCP takes `unit_id` 0 .. 255 (255 is the usual
  unit of a device addressed by its IP alone), a serial line 0 .. 247.
- Drivers: a **time** outside its range (`poll_ms` below 10, a `timeout_ms`, `keepalive_s`, `reconnect_ms`, `publish_ms`
  beyond its limits) is brought to the nearest allowed value, as every release did - now said in the log at the start and
  as advice of `--check` (not a problem: such a project is still installed). Modbus takes any `timeout_ms` from 1 ms and
  every driver any `poll_ms` from 10 ms, as before.
- Held buttons: the OFF of a held button that the PLC refused is no longer asked for ever regardless of what the PLC
  holds. It ends as soon as the tag is read from the PLC at the value the release wants (by a read made after the
  refusal) - the PLC program reset the bit, another station did - and what changes the bit after that is not undone. No
  release is kept for a press that the PLC did not get (the ON was refused, dropped with the connection, did not fit the
  address, was refused on the screen): it is written once. A row that is written and never read (`"access": "wo"`) is
  asked for as long as it is refused, as before.
- Uploads: the files of one upload are one job - written one after the other and put in line together. If one of them
  cannot be written the whole run fails (`sys.export.error`, the log) and none of its files is sent; before, the others
  were sent without it. A log that the project does not record is still left out with a warning.
- Exports: a job that is not started - the same file is being written already, or 32 jobs are waiting - sets
  `sys.export.error` and says so in `sys.export.status`; it was a line in the log only.
- A whole number beyond 9007199254740992 (2^53) that cannot be held as it is written (`--set big=9007199254740993`, typed
  into a field of an int tag) is refused with the reason; the nearest number was written without a word.
- Deploy: a project that gives somebody **more** on the device than the project it runs is asked about at the device, whatever
  its capability fingerprint: a new user, a higher level, another PIN or card, a lower `system_level`, a higher
  `card_max_level`, a longer `auto_logout_s` (or 0), more `max_failures`, a shorter `lock_s`, `users` removed or switched
  off, `system_access.hold` from `none` to a corner. The question lists the changes in words (never a PIN) and, with users,
  is answered by somebody who may open the system settings. What only takes away is installed as before. A deploy that
  changes a user's PIN or adds a user therefore waits for **Install** at the device once; the same PIN written as
  `pin_hash` with another salt cannot be told from another PIN and is asked about too. "Ask before a project that can do
  more" switches this question off together with the other one.
- The capability fingerprint now covers the `simulation` section and the `sim` drivers (which tags are moved, and how far):
  a device that agreed to a project with simulated values asks once more at the next deploy of it.
- `--capabilities` has a section "Who may operate the device", `--capabilities-json` a key `access` (the users with their
  level, the level of the system settings, how the login is guarded - no PIN, no card number).
- Card login: while a user has a card, codes that are nobody's card are braked - 20 at once, then one every 2 s; what the
  reader reads meanwhile waits its turn (up to 32 codes, more are dropped). A station that scans barcodes faster than that
  for long on the reader that also reads cards will see its scans arrive late: use another reader for the cards, or PINs.
- Remote viewing (VNC): 20 wrong passwords in a row no longer keep everybody out for 5 s. Viewers from other addresses are
  always let in; for a minute a wrong password gets its answer after 10 s instead of 2 s.
- `hml_runtime --check` prints `advice:` lines that are not problems (the check passes, the exit code stays 0): a PIN or a
  card number written in the clear in project.json. The designer lists these as problems of the Users tab. The demo
  projects carry `pin_hash` now (the PINs are the same).
- Driver addresses written as a text are read as 0.9.1 read them again: `"port": "502"`, `"unit_id": "1"` as the number,
  a row `"unit_id": true` as 1 (null, a list or an object: the default) - the driver starts. `--check` advises to write
  the number. A text that is no number (`"port": "abc"`) still keeps the driver from starting. Nothing to do for a project
  that ran on 0.9.1.
- A stale button no longer shows its own colour (a bound `bg_color` either) while its value is old: it is grey until the
  device answers again.
- Designer / `--check`: the driver's own `"swap_words"` (never used) is advice to remove it - that changes nothing. "Use as
  default_swap_words" asks first: it swaps every 32-bit value of the driver after the next deploy, only for a device whose
  values have been wrong all along.

**Added**

- For contributors: the CI compares what a running project does with the previous release (job "Compare with the previous
  release"). The projects of `tests/compare/` (Modbus TCP reads of every data type, units, writes from buttons, held
  buttons across a disconnect and a refusal, a refused address, a device that ignores long requests, an alarm with a
  `suppress_tag`, a data log export, SLMP) run on the release named in `tools/compare/BASELINE` and on the new build
  against fake devices that write down every request; a difference fails the job unless
  `tools/compare/expected/<scenario>.txt` names the changelog entry that says it. See README, "Comparison with the
  previous release".
- Modbus, SLMP, FINS: `"default_swap_words": true` among the settings of the driver is the word order of every 32-bit row
  of its map; a row's own `swap_words` (`true` or `false`) wins. The designer has the setting on all five drivers and the
  column `swap_words` in the Modbus map now. (The designer of 0.9.1 offered "swap words" on the Modbus TCP driver as
  `"swap_words"`, which the runtime read in the rows only: that key stays without effect - see **Changed**.)
- `tools/doc_examples.py` (ctest `doc_examples`): every JSON example of README.md, README.ja.md and the skill is completed
  into a small project and run through `hml_runtime --check`.

**Security**

- A project from an accepted designer could add an administrator with a PIN it knew, lower `system_level` or raise
  `card_max_level`, and was installed without a question: none of this was part of what a device compares. It is compared
  now (see Changed), with the users the device keeps itself: a list edited on the device still replaces the project's, so a
  project cannot add a user there. Every change of who may operate the device by an install - from a designer or a USB
  memory, asked about or not - is written to the operation log and `security.log` (`access widened` / `access changed`).
- The keys that decide this, and the sections of project.json with what each means for the fingerprint, are tables in the
  source (`src/access.cpp`) that `--check` takes its known keys from and a test walks: a key added later has to be placed.
- Remote viewing: pressing Apply on System > Remote from a viewer used freed memory (the viewer's pointer was deleted
  inside its own click). The pointer is kept until LVGL is done with it.
- LVGL: an input device that was deleted stayed "the active one" when its last read had ended early (a screen fading in, the
  device switched off), and the runtime wrote into freed memory at the next "nothing more of this press". Deleting one
  forgets it (a patch applied when LVGL is downloaded: `cmake/lvgl_indev_delete.cmake`).
- Login: a name nobody has and a locked user answered at once, a wrong PIN after the slow hash. All three take the same
  work now.
- Card login: codes could be tried as cards without limit and without a trace. They are braked (see Changed), and the
  operation log and `security.log` say `card login slowed` with how many codes.
- Remote viewing: one attacker with a few addresses could keep every viewer out with wrong passwords (see Changed).
- Wrong PINs and locks that cannot be written to the device's data folder (read-only, full) are said in the log and in
  `security.log`: a restart would give new tries.

**Fixed**

- `sys.export.status` says how the newest export or upload went. After an export that failed, the next one of another
  kind that went well was shown as the old failure ("Operation log: failed ..."). The failure that still stands is
  named after it (`(not written before: Operation log)`), and `sys.export.error` stays 1 until that kind goes well.
- Drivers: a held button whose tag is written to a write-only command row (`"access": "wo"`, e.g. coil 100) and read from
  another row for feedback (e.g. discrete input 100) - the usual command + feedback pair. When the button was released while
  the connection was away, the OFF was not sent when it came back if the feedback read OFF (the PLC had stopped the drive on
  the lost link): the command coil stayed ON. A kept release is now judged "held by the device already" only by a read of
  the address it is written to (same area, address, bit, unit, type, scale and offset), and only for a tag that is read
  nowhere else. A tag that is never read there, or is also read at another address (a feedback row beside a `"wo"` or
  `rw` command row), gets its release sent when the connection is back, as in 0.9.1, and a release the device refuses
  is not kept but said once, as for any write-only row (#434 Y10).
- Designer: while a field that takes its text when it is left was being typed into (the Lua of an event, a tag's initial
  value, tag / list / long text fields), the close button closed the window without asking and the text was gone with its
  copy; Ctrl+O and Ctrl+N skipped the question, and Ctrl+S said "saved" but wrote the old value. Every command that reads
  the project - Save, Save As, Preview, Run, Deploy, What changed, New, Open, Open recent, the close button, the look at
  files changed outside - now takes the field first (#434 D-U1).
- Designer: a Save of several files of which one was held by another program for more than about two seconds (a virus
  scanner, an editor, a sync tool) was taken for "changed by another program" a moment later, and the highlighted answer
  "Load the files" threw the work away for good. The designer now knows that its own Save is half done: it says so in a
  box with "Try again", offers nothing to load, keeps the work and its copy, and the next Save writes the project as it
  is then (#434 D-U2).
- Designer: a key pressed at the box that is shown when a project is opened (F1 and Esc, or Tab and Enter) switched the
  copies of unsaved work off for the rest of the session. A Save question no longer takes the place of the Deploy dialog
  while the deploy goes on with nothing on the screen: the question is on top, and nothing is sent before it is answered
  (#434 D-U3, D-U7).
- Designer: Esc on "Restore?" for a copy left by 0.9.0 or older deleted the copy. "Discard the changes" (New, Open, Open
  recent) took effect before the next step: after Esc in "New project" or Cancel in the Open dialog the changes were still
  on the canvas, not marked, without a copy. They are discarded when the next project is open (#434 D-U4, D-U5).
- Designer: two windows without a saved project shared one copy of unsaved work, and the copy of a second window on a
  project was never offered again. Copies of projects that were moved, renamed or deleted could not be reached and were
  never removed (#434 D-U6, D-U10).
- Designer: saving to the root of a drive wrote the project into the folder the designer was started from. After a first
  Save that failed (a path too long, a folder that cannot be written) Save never asked for a place again (#434 D-U8).
- Designer: without the WebView2 runtime the designer ended at once without a word, and when WebView2 did not answer it
  stayed for ever with a window nobody could see. It says what is missing and what to do in a message box (Japanese or
  English) and ends with exit code 1. Started with a project that cannot be opened, it says so in a box that stays and
  shows an empty project (a click on the palette threw an error) (#434 D-U9).
- Designer: images of a project in a folder with `#` in its name were not drawn. When the page was busy for more than
  1.5 seconds the close button closed without asking; the designer asks now. The reason of a failed Save is given in
  Japanese when the designer is, and a path that is too long is called that. After Save, Undo, Redo the "not saved" mark
  stayed. A copy of unsaved work that cannot be written is said (#434, low findings).
- Designer: a screen written in place in `"screens"` of project.json - a form the README gives - was dropped by the next Save,
  without a word. It is a screen of the designer now, edited like the others and saved back in place; entries of `"screens"`
  that are neither a file nor a screen are kept too (#434 FR2).
- Designer: a crash, a kill or a power cut during Save could leave project.json or a screen file empty or cut. Every file the
  designer writes (project, screens, the project file `.hmlproj`, settings, the copy of unsaved work, records) is written
  beside the old one and takes its place in one step. The files of one Save are a set: a Save that was stopped is completed
  or dropped as a whole when the project is opened next, and the designer says which (#434 FR3).
- Designer: the copy of unsaved work was put off by every change, so somebody who worked without a pause of 1.5 s had none. It
  is written a second after a change and every 3 seconds while changes go on (#434 FR4).
- Designer: what is being typed was not in the copy of unsaved work - Lua code typed for minutes, or any field that takes its
  text when it is left. It is now, and comes back into its field when the copy is restored (#434 FR5).
- Designer: the question about unsaved work showed a date only. It names the project file and the project; a copy that was
  made on other files than the ones at that path (saved again since, another project there) is not put over them but can be
  opened as a new project; Esc on the question keeps the copy for the next time (it threw it away); a damaged copy is not
  put into the designer (#434 FR13, FR22).
- Designer: Save wrote over a file that another program had changed a moment before (the designer looked every 3 seconds
  only). It looks at the files when it saves, and asks (#434 FR13).
- Designer: a project opened in two designer windows: the second one says so (#434 FR22).
- Designer: a whole number of more than about 15 digits in a project file is read rounded and written rounded by a Save
  (9007199254740993 becomes ...992). That is as before, but the designer names these numbers when the project is opened
  (#434 FR22).
- Designer: a very large number typed into the division lines of a chart (`hdiv`, `vdiv`) made the designer stand still. The
  canvas draws at most 255, as the runtime does.
- Held buttons: "Apply" on System > Driver threw away the OFF that was waiting for a PLC that is away (or refuses it): the
  badge went, and the PLC kept the ON after it was back. The waiting release goes to the new driver of its tag now and is
  sent first.
- Held buttons: a release was written at the reconnect also when its press had been refused for want of a connection (a 0
  for a 1 the PLC never got). Nothing is kept for such a press now.
- Alarms: with `"comm_alarm": false` and the badge folded or off, the banner and the list said "No alarms" while the PLC
  was away and nothing could be checked.
- `datetime_input`: a touch on a roller that did not turn it wrote the tag (and cut off its seconds or its time of day), and
  a turn was written to the tag while its PLC was away, where every other widget is refused. Neither writes now; the second
  is said on the screen ("Not sent: <tag> (no connection)").
- A CSV export of the data log from a screen, and the nightly `upload.run`, froze the HMI: a data log at its default
  size (a million rows) for 15 s with 1.2 GB of memory, 120 000 rows of 300 tags for 145 s with 6.9 GB - nothing was
  drawn, no touch, no alarm, no script, no write to a PLC meanwhile. The rows are read one by one from a snapshot of the
  database and written as they come: the longest pass of the main loop during the export is a few milliseconds, the memory
  stays where it was. A stop of the runtime while a file is written leaves no half file (#434 PCP1).
- A log with much to remove at the start (`max_rows` lowered, a device that was off for longer than `retention_days`:
  37 s before the first screen for 11 million rows) is trimmed while the HMI runs, a few thousand rows at a time; the
  hourly trimming does not hold the database for its whole length either (#434 P7).
- A log database damaged inside was not noticed: an export said "0 rows exported" and ended with 0. A read that fails is
  an error now (the log, `sys.export.status`, exit code 5 of `--export-*`), the file is checked after every start beside
  the HMI and set aside as `<name>.db.damaged-<time>` like one that is no database at all, and a new one records (#434 FR8).
- A PLC that refused mapped addresses filled the log (145 MB a day in `hml.log`, which had no upper bound) and pushed
  everything else out of the system log in 83 minutes (#434 FR7).
- An alarm that nobody had acknowledged was gone after a restart when more than 16 `suppressed` rows followed its raise
  (its condition came and went while the machine was stopped); a shelving was forgotten the same way. The state is
  restored from the rows that decide it, however many follow (#434 FR6).
- Many alarms changing in one pass stalled the HMI: 4000 alarms on one trip bit for a second, 10 000 for six, at every
  raise and every clear. The alarms are counted once per pass (4000: 31 ms, 10 000: 87 ms) (#434 PCP2).
- A long text without a space froze the HMI when a label showed it (30 000 characters 0.6 s, 100 000 6 s, 300 000 a
  minute): LVGL walked the rest of the word for every line. It stops at the letter that does not fit (#434 FR9).
- Schedules: a `catch_up` schedule whose last run was written while the clock was ahead caught nothing up until the
  clock had passed that time. A last run that is still to come is counted from now (#434 FR20).
- README: `examples/plc_check` of a release is a folder of four projects (one for each PLC driver), not a project (#434 PCP9).
- The runtime's own tags can be named wherever a tag is. A data log group, an alarm and the `tags` of a script could not
  use `sys.alarm.active`, `sys.alarm.unacked`, `sys.screen`, `sys.recipe.*` or `sys.login.user` ("unknown tag" in the log,
  the column, the alarm or the trigger left out): those tags were made after the parts that look them up. `--check` said
  "unknown tag" for the documented `sys.comm.down`, `sys.comm.drivers`, `sys.comm.no_value`.
- A keyboard that a screen puts inside a panel: the press that closes it also worked a button of that panel (the dim
  shade lay under the whole panel). The shade lies over the panel now, with the keyboard left out.
- The alarm "No connection: <driver>" is shown in the language of the system screens as it is now - in the banner, the
  alarm list, the history, the summary and the procedure. It kept the language the runtime started in. (`sys.alarm.latest`
  and a mail still carry the text as it was made.)
- The scanner's `tag`: a scanned code is not written to a tag whose PLC is away (it is said on the screen, as for every
  other write); it was written to the tag and went out with the next connection.
- Two `hml_runtime --check` at the same time: each removed the other's scratch folder when it ended ("cannot open ...
  data.db" in the one still running).
- `build.sh` is executable in git: `./build.sh` after a clone on Linux said "Permission denied".
- README, skill, manual: the examples that did not pass `--check` as written (a Modbus map without `write_ranges`, rows of
  the EtherNet/IP example outside its `write_ranges`, a schedule with a date in the past, colour maps without `default`,
  PINs `1111` / `0000`); `lock_s` is the first lock - each further one in a row is twice as long, up to an hour; the
  manual's alarm page names the words of the demo project as such and the severities the runtime has; the Chinese
  README no longer calls 0.9.0 "the next version"; SECURITY.md says which versions get fixes.
- Login: "Locked. Try again in 60 s." did not count, stayed after the lock was over, and was shown only after a PIN
  and OK. The login screen says the lock as soon as the locked user is chosen, counts the real time down (a lock in a
  row is twice as long, up to an hour), shows the keys as not usable and ends by itself. "1 more try", not "1 more tries".
- System > Tags: a stale value was a grey of 3.3 : 1 (2.1 : 1 on the chosen row); now 7 : 1 (4.6 : 1).
- `table`: a table of many columns took 15 times as long to open as its cells are more (2000 x 32 texts: 5.9 s, now
  0.5 s), and a pass in which all its tags changed took 0.7 s (now 5 ms).
- Modbus: a round of reading that takes longer than `poll_ms` is said in the log, once, with the numbers.
- Designer: every page and every table was drawn again at every refresh. Only the page that is open is drawn, a table of
  more than 200 rows holds the rows in view, and the problems are counted a moment after a change instead of at every
  key. With 2010 tags a refresh takes 22 ms (628 ms), Save 0.16 s (6.4 s), the designer 440 MB (1734 MB); with 10 030
  tags a refresh takes 46 ms and the designer 496 MB (the review: 2.3 s, 6.4 GB).
- Tests: no test depends on the ones before it any more (the language of the system screens, a font file, a user on
  the login screen stayed set), nor on the time zone of the machine; the CI runs the small tests once more in a
  random order, west of Greenwich (`ctest -L random`, the seed is printed).
- `--check` said "the project has no alarms" for an `alarm_banner` / `alarm_list` with `"alarms": {}`, which is enough
  for the runtime's own "No connection" alarms.
- Opening the number pad wrote a "Deprecated" warning of LVGL to the log every time.
- The trend showed a value of a million or more at three digits (`1.23e+06`), the cells of a log view at six.
- `upload.run` of an upload with more than 33 logs lost the files after the 33rd (the alarm, operation and system logs
  of an upload that lists them last) without any sign.
- "Acknowledge all" with thousands of unacknowledged alarms held the HMI still (2.1 s at 10 000 alarms): the alarms
  are walked once and counted once now.
- Modbus: `"swap_words": true` in a row of a 16-bit type read 0; a 16-bit row has no word order.
- An export that was cut off by a power failure left its `.part` file for ever: the ones the runtime named itself
  (`data-<group>-...`, `alarm-log-...`, `alarm-summary-...`, `operation-log-...`, `system-log-...`) are removed at the next start.
- A damaged log file was never set aside on Windows while exports kept coming: an export does not open a file that waits
  to be set aside.
- A stop of the runtime waited for an export inside one long step of the database, and for the alarm summary.
- The tests run under AddressSanitizer (they stopped at the first use of a deleted input device).
- Touch filter (`display.touch`): readings at the ends of the number range - a broken panel - overflowed the arithmetic
  (undefined behaviour; the log said the readings wandered "-2 px", and with `smooth` the average was wrong where `long`
  has 32 bits: Windows, a 32 bit Raspberry Pi OS). Found by the new sanitizer job of the CI.
- A held button's release (`on_release`) for a row that is never read (`"access": "wo"`) that the device refuses is not
  asked again (as in 0.9.1): asked again it switched off what another station had switched on. It is said once in the log
  and as "Not sent: <tag> (refused by the device)".
- A release kept while the connection was away is sent when the device is back only after the device was read once: if it
  holds the release's value by then (its program or another station reset it), the release is over and not sent.
- `sys.export.error`: a failed export or upload stays an error until a job of the same kind ("Upload a", "Data log fast")
  ends well; another job that goes well in the same run hid it. The status keeps naming the failure. The log no longer asks
  "(is it switched on?)" for a log whose file could not be written.
- A stale button whose text is a PLC value is drawn plainly stale: one dark grey with a light edge and white text (8.4 : 1),
  its fill too (it stayed as live and its text read 2.9 .. 3.6 : 1, dark text on the theme blue looked live). A colour that
  changes while a widget is stale (`bind.bg_color` of a local tag) makes its texts be looked at again at once (1.27 : 1).
- A driver that is not started because an address is out of range says so on the badge and on its System > Driver page
  ("Not started: unit_id 300 is out of range (0 .. 255)") instead of looking like a cable fault.
- Designer: a problem of a row far down a long table (a tag, a row of a driver's map) goes to that row; a long map on a
  driver's page draws the rows it is scrolled to, and a change in a row no longer jumps to the top of the page.

## 0.9.1 - 2026-12-05

**If you run 0.9.0 with a `textarea` bound to a tag of a PLC, take this version**: 0.9.0 ended the HMI when the connection
to that PLC was away.

**Fixed**

- **The HMI ended (stack overflow) on a screen with a `textarea` bound to a tag when the connection to the tag's PLC was
  away** - new in 0.9.0. A `textarea` with a `level` and a bind ended it for a user below the level, also in `--check`
  (0.8.0 too). Showing the tag in the field was taken for an entry, which was refused, which showed the tag again.
- Safety: a `textarea` bound to a number tag of a PLC wrote the text it showed back to the PLC, by itself: 1234.5678
  became 1234.57 (or what the `format` left of it), again at every read. Showing a value writes nothing now.

## 0.9.0 - 2026-12-05

What the fourth quality review found, on security and safety first: a project, a script or a network peer reaches less of
the device, a write that did not reach the PLC is said on the screen, a held button is released when its connection or its
screen goes, and nothing is shown as a current value that is not. The "No connection" badge can be put away, the keyboard
closes with a press beside it, and a screen of 10 000 widgets opens in about a second on a Raspberry Pi 4.
**Read "Changed": several defaults are stricter.**

**Changed**

- The "No connection" badge (and "No value", "Alarms not checked", "Not sent", "Release waiting to be sent") can be put
  away: a tap on it folds all of it to a small ⚠ symbol in the same corner (with the number of problems when there are
  several), a tap on the symbol opens it again. It lay over the Apply button and the clock of the system settings and
  over the title of the login screen, with no way to move it. It is never gone while the problem lasts: folded, it
  opens again by itself when something new goes wrong (another driver lost, a write not sent, a connection lost again
  after it came back) and after 10 minutes - `"comm_warning_reopen_min"` in project.json changes the time (0 = only
  when something new goes wrong; the designer has the field under Project). The badge takes the tap now: a button of
  a project under the top right corner is not pressed through it any more - move such a button, or fold the badge.
- On the system settings pages and the login screen the badge has a place of its own in the header: the symbol,
  between the title and the clock (beside the title on the login screen), where it covers nothing. The text opens under
  the header with a tap on the symbol, or by itself when something new goes wrong while such a screen is shown. The
  titles of the system pages have 52 px less room for that (56 px on a display of 600 px or more).
- No double message: while an `alarm_banner` on the screen shows the "No connection" alarm of a driver, the badge does
  not say the same sentence beside it - only the symbol is shown (a tap shows the text). With another alarm in the
  banner, or on a screen without one, the badge is open as before.
- The badge is a line for each kind of problem, each as wide as its text and at most 60 % of the width of the display
  (a longer text takes a second line and is cut with "..." after that): a long text had as many lines as it needed
  before. Several drivers are "No connection: a, b (+2)";
  `sys.comm.drivers` still has all the names.
- The tags of **every** system settings page (`sys.<page>.<key>`) are written only by a person on the system settings
  screens - not only those of Deploy, Keys, Remote, Users and Storage. **A project that wrote them no longer can**: a
  screen of its own with fields or switches bound to `sys.network.*`, `sys.driver_<name>.*`, `sys.mail.*`,
  `sys.upload.*`, `sys.display.*`, `sys.schedule.*`, `sys.monitor.*`, `sys.device.*` ..., an action `set` / `toggle` /
  `inc` / `dec` on one, a script, a schedule. The write is refused (the tag keeps its value; a line in the system log
  and the operation log), and `--check` and the designer's problem list name the actions and input widgets that would
  write one. What to do: open the page with `{ "action": "system" }` and let the person enter it there (a button with
  `system.apply` / `system.do` still works for a person's touch and uses what the page holds). Reading these tags - a
  label that shows `sys.network.ip` - is unchanged. `sys.sound.mute` and `sys.sound.volume` stay writable by a project
  (a mute button, a volume control).
- Keyboard: while the on-screen keyboard (letters or number pad) is open, nothing else on the screen can be pressed. The
  rest of the screen is drawn slightly dark, and a press beside the keyboard closes it as its "Close" key does - what was
  typed is discarded (a red note says so), only "OK" writes - without reaching the widget under the finger: neither the
  press nor its release, so the tap that closes never works a "Run", a "Stop" or a button that is ON while held. Pressing
  another input field still moves the input to that field. The same in a popup (also beside its box), on the system
  settings pages and for the field a `recipe_table` opens for a value. Before, every button stayed live while the
  keyboard was open. A screen that relies on that - a "Send" or "Apply" button pressed while a value is being typed, a
  list scrolled with the keyboard open - now needs two presses, and the first one discards the value: confirm with "OK"
  on the keyboard (an `on_ready` on the field does what should follow), then press the button.
- `tools/designer/test/shot.ps1` is removed: it copied the desktop, which can show other windows. Check the designer through CDP
  (`tools/designer/test/cdp.py`) and device screens with `hml_runtime --check --render`.
- Alarm flood: the alarm management numbers (the "in a flood" share of `alarm_summary`) count a 10-minute stretch with
  `flood_count` alarms or more, as the runtime does (they counted only more than `flood_count`). README and the designer's
  hint say the same now.
- `--capabilities` counts only the values a driver really writes: Modbus input registers and discrete inputs and SLMP bits
  of a word are not "can write" any more. The fingerprint of such a project changes once, so a device asks once again.
- Raspberry Pi: the boot splash (`hml-splash.service`) runs as the user of the service, not as root: it starts the runtime,
  a file a deploy can replace. `hml.log` is opened by the user (systemd opened it as root, in a folder the user can write),
  and the password-free `sudo` covers the two `nmcli` commands of System > Network only, not `nmcli` with any arguments.
  Run `sudo ./tools/rpi/install_service.sh` again in the runtime's folder: it renews the service, and the boot splash and
  the sudoers file where they are installed. Until then a device keeps what it has.
- A write of the HMI side (an action, a widget, a script, a schedule, a recipe, a command over MQTT or OPC UA) is sent to the
  PLC also when the tag holds that value already. Before, `set` 1 to a bit the PLC program had cleared was not sent until the
  HMI had read the 0. A script that writes the same value on every tick now sends it on every tick: write only when needed if
  that is too much for the PLC. Transfers between devices still send changes only.
- A button's `set` / `toggle` / `inc` / `dec` for a tag whose driver has no connection is refused: the tag keeps its value
  and the screen says "Not sent". Before, the tag took the new value on the HMI and nothing was sent. A project whose logic
  relied on the tag changing without the PLC should use a tag that is not mapped to a driver.
- Nothing is written to a PLC before it was read completely for the first time (a `startup` script, `--set`, a schedule that
  catches up). It was sent or not, depending on how fast the PLC answered. Write such values from a script with an `interval`
  or `tag` trigger, after the driver's `status_tag` is true.
- `on_release` of a button that is disabled, hidden or removed while it is held runs at once (only its `set`, `toggle`,
  `inc`, `dec` and `script` actions), not when the finger is lifted - and not a second time then.
- A number field (`"input": true`, a `textarea` bound to a tag) on a whole-number (`int`) tag does not round a typed
  fraction any more: 12.7 was written as 13. Nothing is written and a red note says "Not written: whole numbers only"
  (a field with `scale` is judged in the units of the tag: 12.7 on a field that shows tenths is 127 and is written). Make
  the tag `float` where fractions are meant.
- `datetime_input` on a number tag with `min` / `max`: a date or time outside them is not written as the nearest limit
  any more. The rollers show the tag again and a red note shows the range ("Not written: out of range  06:00 - 18:00").
- The device names of Windows are no names of a project's files or folders, on any system: `con.json`, `nul.txt`,
  `aux/x.png`, `COM1`, `LPT1` (CON, PRN, AUX, NUL, COM0-9, LPT0-9, in any case of letters, whatever follows the first
  dot). Such a screen file, font, script, image or sound is not read, a project file (`.hmlproj`) that contains one is
  refused, and the designer does not save or show one. A project made on Linux with such a name: rename the file.
- Designer: a `designer.crt` / `designer.key` in `keys/` next to the program is never taken over (it was, when the
  designer had no identity yet - versions up to 0.3.1 kept it there). The designer makes its own identity in the
  settings folder; the deploy dialog and the deploy log say that the keys next to the program are not used. To go on
  with an identity of 0.3.1 or earlier, close the designer and copy the two files into `%APPDATA%\hml_designer\keys`
  yourself - else the devices ask once more whether to accept this designer.
- Remote viewing (VNC) is opened only by what was set **on this device**: `"remote"` in a `project.local.json` that the
  device did not write itself - the file came with a project folder (a zip, a git clone) or was edited by hand - is not
  used any more. What to do: a device that had remote viewing before keeps it at the first start of this version when
  its project is in `projects/` next to the runtime and its `keys/` folder is there (a deployed device that a designer
  was accepted on, or that has a `security.log`). Anywhere else - a project folder run on a PC, a hand-written file, a
  device without that folder - set the password again at System > Remote. The log, `--check` and `--capabilities` say when such
  a file is there.
- A device that starts in full screen (the choice kept at System > Display, or `--fullscreen`) and has `users`: `F11`
  (to a window) and `Esc` (quit) work only for a user who may open the system settings (`users.system_level`). Log in
  first, or use System > Display. Without `users`, and when started in a window, nothing changes.
- `user.key` and `user.select` (the keys of the built-in login screen) are refused when a schedule, the scanner's
  `on_scan` or a button of a project screen calls them, as they already were from a script. A project that built its
  own keypad on them: open the built-in login screen with `{ "action": "login" }`.
- `max_rows` of a log (`alarms`, `data_log`, `operation_log`, `system_log`) from 1 to 999 is raised to 1000, and
  `--check` reports it. `0` (no limit) is unchanged.
- A screen with more than 10 000 widgets is not built, and `--check` reports it, as it reports a project with more than
  100 000. Nothing a person draws comes near (the "extreme" stress project has 150 on each of 60 screens).
- The designer does not take over a `known_devices.json` found in `keys/` next to the program any more (only the
  identity `designer.crt` / `designer.key`, as before): a device that was listed only there is shown with its
  fingerprint and asked about again at the next deploy.
- A `pin_hash` written by the designer or the device now reads `pbkdf2-sha256$20000$<salt>$<hash>`. The older form
  (`<salt>$<sha256>`) still logs in; a tool of your own that wrote `pin_hash` should write the new form (or `"pin"`).
- Raspberry Pi: the password-free `sudo` of the runtime's user no longer names `nmcli`. System > Network > Apply asks a small
  program of root's, `/usr/local/sbin/hml-net` (`tools/rpi/hml-net`), which takes exactly the connection, the method, the
  address, the gateway and the DNS servers, checks each and runs the two `nmcli` commands itself. The rule on `nmcli` let any
  further setting follow the DNS servers (`... ipv4.dns 192.168.0.1 connection.autoconnect no`), and `nmcli connection up
  <name> ifname ...`. **Update the runtime and run `sudo ./tools/rpi/install_service.sh` again in the runtime's folder, both**:
  it installs the helper and the new rule (and removes `/etc/sudoers.d/hml-reboot` of older versions). A new runtime with the
  rule of before still applies the network; a runtime of before with the new rule does not (it says to run the script).
- Alarms: every driver with a connection (Modbus, SLMP, FINS, S7, EtherNet/IP, MQTT, the OPC UA client) now has an alarm of
  its own, "No connection: <driver name>" (`comm.<driver name>`, critical), in every project that has `alarms`: raised after
  5 s without a connection, cleared 5 s after it is back, in the alarm list, the banner, the history, the sound and the mail
  like any alarm. Loss of communication was a badge only, which `"comm_warning": false` takes away. A project that already
  raises its own alarm from `status_tag` gets a second one: remove its own, or put `"comm_alarm": false` on the driver
  (`"comm_alarm": { "severity": ..., "message": ..., "delay_ms": ... }` changes it). Mail rules by severity will send
  it. `--check` and the designer say when neither the badge nor the alarm is there.
- System > Tags: a value outside the limits of the tag is not written any more (it was written as the nearest limit, and
  said afterwards). The same for `--set tag=value`, for a code the scanner writes into a number tag (a code that is no
  number wrote 0), and for a text field bound with `bind.text` to a number tag. Type a value inside the limits.
- Recipes: a value with a fraction for a whole-number (`int`) tag is refused when the recipe is saved, imported or written
  (12.7 was written, and saved, as 13). Correct such values in `recipes` of project.json.
- MQTT: a retained message on a subscribed topic is ignored (a warning in the log, once per topic). The broker hands a retained
  message out again at every connect, so an old command was written to the PLC after every reconnect and every restart.
  What to do: publish commands without the retain flag. For a topic that holds a state to restore (a set point), write
  `"accept_retained": true` on that `subscribe` entry, or on the driver for all of them.
- OPC UA server: with `"security": "none"` clients can only read; a write is refused (`BadNotWritable`). Anybody on the network
  could change the tags, and through them the PLC. What to do: use security (the default) for clients that write; or, on a
  closed network, write `"allow_insecure_write": true` - `--check`, the designer's problem list and the list of what a project
  can do then say it. The fingerprint of a project with `"security": "none"` changes once, so a device asks once again.
- OPC UA server: a value outside the `min` / `max` of the tag is refused with `BadOutOfRange` (it was limited to the range and
  answered `Good`, so the client thought its value was taken).
- VNC: a button held by a viewer is released when nothing comes from the viewer for 3 seconds (a tablet out of WiFi range, a
  frozen viewer) or the connection ends. While a button is held the server sends a small update every second, which a viewer
  answers by asking for the next one; a viewer that never asks for updates cannot hold a button longer than 3 seconds.
- VNC: a password shorter than 6 characters written into `project.local.json` by hand is not used (as on System > Remote): only
  the device itself can connect until a longer one is set.
- Direct deploy: one accepted designer is served at a time. A second one is told "the device is busy with another designer"
  at once (it waited without a word, up to 5 minutes); a second new designer is told that the operator is being asked about another.
- Files named with an absolute path or `..` are not used any more: a font, a splash picture or a screen file outside the
  project folder, `ca_file` / `cert_file` / `key_file` / `server_cert` / `client_certs` of a driver, `ca_file` of mail and
  uploads. Copy the file into the project folder (for example `certs/`) and name it from `project.json`; `--check` lists
  each such name. A driver, the mail or an upload whose certificate is refused does not start, so that it never trusts
  another CA than the one meant. `key_management.file` outside the project falls back to `~/.ssh/authorized_keys`.
- `system_log.export` with a destination outside the project folder and USB drives is refused (as the other exports).
- Exported CSV files: texts that begin with `=` `+` `-` `@` now start with `'`. A program that reads these files back
  has to take that character off.
- The fingerprint of what a project can do (`--capabilities`, the question on the device when a project arrives) covers
  more: every script an action carries (a button, a schedule's `do`, the scanner's `on_scan`, also written `"Script"`),
  and all the settings of what writes, sends, listens or runs by itself (every driver with its unit, topics and node ids,
  schedules, transfers, mail, uploads, remote viewing, the limits of the tags a driver speaks of). **A project that has
  any of these gets a new fingerprint once: a device asks once again when it arrives, and the designer asks once again
  whether you trust it.** From then on a change of a poll time, a topic or a limit asks again too.
- Modbus honours `write_ranges` (`["holding:100-199", "coil:0-15"]`), as SLMP, FINS, S7 and EtherNet/IP do: with it, only
  those registers and coils are written, by a tag or from the Addresses page; a list without a valid range allows
  nothing; a write of a tag outside them is said on the screen ("Not sent: <tag> (not in write_ranges)"). It was accepted and ignored before - **a project that has `write_ranges` on a Modbus driver in another form
  writes nothing now until it is written this way.** `--check` and the designer's problem list say "no write_ranges" for
  a Modbus driver with coils or holding registers that are not `ro`: add the ranges (the demo projects have them now).
- Scripts: `setmetatable` refuses a metatable with `__gc` (finalizers ran where the time limit could not stop them), and
  `string.find` / `match` / `gmatch` / `gsub` take a text of up to 1 MB and a pattern of up to 1024 bytes. A script that
  used a longer text has to cut it into pieces.
- A script file whose name Windows would take for another one (`"s.lua."`, `"s.lua "`, an 8.3 name like `"SCRIPT~1.LUA"`)
  is not run: write the real name.
- Number and text fields with `"input": true` (`numeric_display`, `text_display` ...): **only OK / Enter writes the value**.
  The focus leaving the field (a touch on anything else) wrote it too - a half-typed number went to the PLC, and that touch
  acted as well. Leaving now discards what was typed, with a red note "Not written: confirm with OK". Tell operators to
  confirm with OK; a screen whose workflow relied on "type, then press a button" needs the OK in between.
- Recipes: "written and checked" is said only for values the driver has read from the PLC after the write. With the
  connection lost in the middle of a download it was said for a recipe of which two of five values had arrived; now the
  status is "NOT checked: connection lost" with the items, and when the PLC is back it names the values that did not
  arrive. `sys.recipe.<book>.written` is set when the check has succeeded (empty while it runs and when it fails), for
  recipes of PLC tags with `verify_ms`: a screen or script that reads it right after `recipe.write` must wait for it.
  New key `not_checked` in `recipes.messages`.
- S7 and EtherNet/IP: a value that does not fit its address is not written (as Modbus, FINS and SLMP did). S7 wrote what
  was left after wrap-around (40000 into an INT arrived as -25536, 300 into a BYTE as 44), EtherNet/IP limited it to the
  range without a word. A text longer than its address (S7, FINS, SLMP, Logix STRING) is not written either - it was cut.
  The log says by how much, and the badge names the tag ("Not sent: speed (does not fit the address)"). Give such tags
  `min` / `max` so that the value cannot be entered at all.
- Alarm banner and `sys.alarm.latest`: the most severe alarm first, then an unacknowledged one, then the newest. It was
  the newest unacknowledged one whatever its severity: a warning took the place of a critical alarm.
- Text that is not a whole number is no number: `Value::parse` and everything on it (the System monitor page, recipe
  values typed or imported, MQTT payloads, `--set`) took the part it understood ("1.2.3" was 1.2, "12abc" was 12).
- `--check` says when a screen would take a Raspberry Pi 4 more than about 2 s to open ("the screen has 5200 widgets,
  4500 of them data displays, text fields or meters: a Raspberry Pi 4 needs about 2.3 s to open it"): about 0.1 ms for
  a label, a bar, an LED or a button, 0.5 ms for a data display, a text field or a meter. The screen is built and
  works; split it, or accept the time. The limit of 10 000 widgets on a screen stays (a Raspberry Pi 4 opens 9900
  labels in 1.1 - 1.4 s).

**Added**

- Designer: the list of problems says, as `--check` does, when a screen would take a Raspberry Pi 4 more than about
  2 s to open ("the screen has 5200 widgets, 4500 of them data displays, text fields or meters: a Raspberry Pi 4 needs
  about 2.3 s to open it"), and when a screen has more than 10 000 widgets (the device does not build it). A click
  goes to the screen. The screen works; split it, or accept the time. The designer and the runtime count with the
  same numbers (`openCost` in `schema.js`, which `src/check_schema.inc` carries to `--check`).
- Designer: a trend or a bar chart makes its data log group from its properties. Enter the tags and press "New log group
  for these tags": a group that records them every second is made, the data log is switched on and the widget is set to the
  group. A tag the group does not record yet is added with the same button. It took 8 to 10 steps through the Logs tab.
- Designer: the `set` of a popup action (values written to tags before the popup opens) is edited as a line per tag - the
  tag, from the list of tags, and its value - instead of only in the JSON. The value is taken as the tag takes it (true / false,
  a number, a text); a renamed tag is renamed there too, and an unknown one is in the list of problems.
- Skill: the device's health tags (`sys.health.*`), `display.max_fps` / `display.draw_share` for a screen that is heavy to draw,
  and `--check --time` to render with a fixed clock.
- Tests: suites for every quality characteristic of ISO/IEC 25010, also compatibility, maintainability, portability and safety
  (`hml_tests -ts=safety`). README (en / ja) is checked to stay line-parallel (`tools/readme_parallel.js`, CI).
- The runtime window remembers where it was moved to (project.local.json `"window": { "x", "y" }`) and opens there again,
  on a display that is there. Full screen goes to the display the window is on: move the window to the other monitor and
  press F11 (kept as well).

**Security**

- A script (or an action, a binding of a project screen, a schedule, a transfer, a recipe, a client of the OPC UA
  server, an MQTT message) could fill the fields of the system settings pages that were left open in the last fix -
  Network, Display, the Driver pages, Mail, Uploads, Transfers, Schedule, Tags, Addresses: another PLC's address on a
  Driver page, another recipient on the Mail page, another server on the Upload page - and a person who pressed Apply
  applied the script's values. It could also write a page's status line (`sys.<page>.status`) and show "Saved." where
  nothing was. Every tag of every page is closed now, the status lines and `sys.mail.waiting` / `sys.mail.error` /
  `sys.upload.waiting` / `sys.upload.error` included, and a page added later is closed without anybody listing it; only
  the tags on a short allow-list (`sys.sound.mute`, `sys.sound.volume`) stay open. The actions of a project that run
  while a page works (a schedule, a scan) do not get the page's right to write either.
- Designer: the window stays on the designer's own page. A web page that got into the window - through a link, or a file
  dropped where the designer takes no drop - could use the designer's functions: write files, start programs, deploy. A
  navigation to any other document is cancelled now, no second window opens, a drop outside the canvas and the tree does
  nothing, the page loads and runs nothing but its own files (a Content-Security-Policy), and the functions answer the
  designer's page only.
- Designer: a picture (`src`, `bg_image`) with `..`, a drive or a share in its path is not loaded on the canvas - as on the
  device, where it was never shown. A project from somebody else could make the designer read any picture of the PC, or ask
  a share for one.
- Designer: "What changed" hides a password, PIN or token also where it sits inside a setting of a driver, a tag or an alarm,
  not only at the top of it.
- Designer: the folder on the target of a deploy over SSH takes no `..`; the command line of the programs the designer starts
  (the runtime, ssh, git) is quoted as Windows reads it back, also for a folder whose name ends with `\`.
- Build: every source the build downloads (LVGL, SDL, Lua, SQLite, miniz, Mbed TLS, open62541, nlohmann/json, webview, the
  WebView2 headers, doctest) is checked against its SHA-256. The GitHub Actions of the workflows are named by their commit;
  the workflows have read-only rights, and the release is signed in a job of its own that runs GitHub's own actions only.
- Packages: `licenses/` has the licences of the fonts compiled into LVGL (Montserrat, Font Awesome) and the notices of what
  open62541 brings along.
- Designer: whoever could write the folder of the program - or packed the zip it came in - could put a key pair into
  `keys/` there; a designer without an identity took it for its own, and the planter, who knows the private key, could
  then act as this designer towards every device that accepted it. Nothing next to the program is used any more.
- `con.json`, `nul.txt`, `aux/x.png` and the like passed the check of the names of a project's files: on Windows they
  are devices (a read of `aux` waits for a serial port, a write to `nul` is lost). Refused by the runtime, `--check`,
  the project file and the designer, with one list of names the runtime and the designer are both tested with.
- PINs and card numbers were kept as one SHA-256 of salt and PIN: whoever got the file tried all PINs in a moment. They
  are kept with PBKDF2-HMAC-SHA256 now (20 000 rounds: about 20 ms on a PC, about 0.1 s on a Raspberry Pi 4). A user
  with a hash in the older form logs in as before; the device writes its own list (`project.local.json`) anew at that
  login, and the designer's Users tab asks for a PIN in the older form to be typed again.
- Wrong PINs in a row and a running lock were forgotten at a restart or a reload - five new tries each time. They are
  kept in the device's keys folder now (`login_locks.json`), not in the project.
- A schedule, the scanner's `on_scan` or a button of a project screen could type PINs on the login screen
  (`user.key`, `user.select`) - try them, or lock every user out. Only a person on the login screen presses its keys.
- A project folder that shipped its own `project.local.json` opened VNC on the PC or device that ran it, with its
  author's password (see Changed). `hml_runtime --capabilities`, the designer's question before a project is started
  and `--check` name such a file and what else it sets.
- On a device in full screen, `F11` and then `Esc` ended the HMI for anybody with a keyboard (see Changed).
- `"max_rows": 1` for the operation log left no trail of who did what (see Changed).
- The lines a project may cause in `security.log` were counted for each run of the runtime: a project that made it
  start again and again got them anew and could push the history out. The budget is kept next to the log now
  (`security.state`): 10 lines an hour and 100 in 30 days, however often the runtime starts.
- A `known_devices.json` put next to the designer (by whoever may write that folder, or whoever packed the zip) made
  the designer send projects to that device without asking (see Changed).
- Windows: `deploy.json` (who may send projects and runtimes to the device) and the files the device keeps about itself
  took the access rights of their folder. Only the user the runtime runs as, and the system, may read or change them
  now, as `device.key`.
- A runtime sent over SSH from the designer ("send runtime") was put in place with one `mv`: one built for another kind of
  device, or a damaged one, left the device without a runtime that starts. It is started once on the target (`--help`) before
  anything is changed - a runtime that does not start changes nothing, not even the project -, the one in use stays as
  `hml_runtime.prev`, and the new one is on trial (`hml_runtime.trial`): on a Raspberry Pi with the service, a runtime that
  does not start 3 times is replaced by the one before again. The same as a direct deploy does, with the same files.
- MQTT: one message of 64 KB, nested thousands of levels deep, ended the runtime (stack overflow). JSON from outside the device
  (MQTT messages, the device's own settings and recipe files, the mail queue, deploy settings, projects in an archive, the answer
  of a device to the designer) is now limited in length and in nesting before it is parsed; MQTT messages to 32 levels.
- Direct deploy: a connection that said nothing, or sent a byte now and then, kept every designer out, and a few such connections
  opened again and again did so without end. Each connection is served on its own; one that has not sent its first byte within
  3 seconds is closed, and of those that have not shown an accepted certificate only a few are kept (the oldest goes).
- Direct deploy: while the device waited for its operator it did not notice that the designer had left, and kept the next one
  out for up to 5 minutes. It notices now: the question goes away and the next designer is served.
- VNC: wrong passwords are counted per address. Five wrong passwords from anywhere kept everybody out for 30 seconds, again and
  again; now only the address they came from waits (after 20 in a row from anywhere, everybody waits 5 seconds).
- VNC: TCP keep-alive on the viewer's connection, so that a viewer that is gone without closing is noticed.
- A file a project names is inside its folder - one rule for all of them. `font.file`, `display.splash` and the files in
  `screens` took an absolute path, `..` or the name of a share of another PC as it was written: opening a project had any
  file of the PC read, and on Windows a share name made the PC log in there with the user's account. The certificates and
  keys of MQTT and OPC UA, `ca_file` of mail and uploads and `key_management.file` follow the same rule now, and `--check`
  no longer looks outside the project for any of them.
- `system_log.export` took any path: a script could write lines of its choosing over any file the runtime may write. It
  goes where the other exports go - a `.csv` inside the project folder or on a USB drive -, a refusal is noted in
  `security.log`, and `--check` does not run it.
- CSV files: a cell that begins with `=` `+` `-` `@` (a tab, a carriage return) gets a `'` in front in every export - the
  data log (also the names of tags in its first row), the alarm log, the operation log, the system log - as the alarm
  summary and the recipes did already. A spreadsheet ran such a cell as a formula. Numbers stay numbers.
- A project file nested thousands of levels deep ended `--check`, the designer's check and the runtime (stack overflow).
  JSON files of a project are read up to 200 levels, widgets up to 64 levels of `children`; beyond that the file or the
  screen is refused with a message.
- `display.width` / `height` are whole numbers from 1 to 8192. 60000 x 60000 or 200000 ended the runtime; such a project
  is not started now, and `--check` says why. A `zoom` outside 0.25 .. 8 is taken as 1.
- `security.log`: a project could fill it (a script asking for a refused export in a loop wrote 2 MB in seconds) and push
  out what happened before. A line that comes again within a minute is counted instead of written, a field is cut at
  256 bytes, and what a project causes is limited to 10 lines an hour and 100 in a run; what was left out is counted.
  What the device itself notes (deploy, keys, users, remote viewing) is not limited by that.
- `security.log` is written also on a device that never had a key or a designer (its folder did not exist yet).
- The fields of the system settings pages Deploy, Keys, Remote, Users and Storage (`sys.remote.password`,
  `sys.users.pin` ...) could be written by a script (or an action, a binding, a schedule, a transfer, a recipe, a client
  of the OPC UA server, an MQTT message); a person who then pressed Apply on the page applied them - remote viewing open
  with a password the script chose. They are written only by typing on the page itself now; every other write is
  refused and noted in the system log and the operation log.
- A script could freeze the HMI: it caught the time limit with `pcall` or a coroutine and went on, or kept the processor
  inside `string.find` with a pattern that backtracks, `table.move` over 1e15 elements, a `__gc` or `__close` handler
  with an endless loop. The time limit cannot be caught any more and reaches those places.
- A script cannot press the keys of the login screen (`call('user.key', ...)`, `user.select`): it could try PINs or lock
  a user out.
- `--capabilities` missed what the runtime runs under another spelling or in another place: an action written
  `"Script"`, the code of a schedule, what a scan does, a driver type in capitals (`"OPCUA_SERVER"`, `"MQTT"`) - such a
  project was installed without the question. The list and `--check` find actions as the runtime does.
- `hml_runtime <file>.hmlproj --capabilities` unpacked the project file into its working folder (over what Run uses).
  It reads a copy that is thrown away; a test proves that asking starts no script and no driver and writes nothing.

**Fixed**

- Designer: a key a widget or a screen does not take (`colour`, a spelling mistake) and an unknown style property were not
  in the list of problems, although `hml_runtime --check` reported them. Both now use the same lists, made from the
  designer's schema.
- Designer: the names of fields, the hints and the section heads are 14 px (they were 12 - 13 px); the filled buttons have
  a contrast of 4.9:1 with their text (3.3:1), and the grey texts at least 4.6:1.
- Login screen: Back and Logout are 48 px high with 14 px text on a 480x320 display (they were 40 px and 12 px). On a wide
  display the screen is a column in the middle, as wide as the system pages, instead of stretching across the display.
- System > Driver: the settings have names ("Poll interval (ms)", "Connection status tag") instead of the keys of
  project.json, in English, Japanese, German and Chinese.
- A log list (`log_view`, System > Operation log / System log) for a log the project does not record says so in a plain
  sentence in the language of the system screens. It was an English sentence with keys of project.json.
- Alarm dialogs (shelving, procedure): the grey buttons (Cancel, Close, Back) are a dark grey with white text, 7:1
  instead of 2.7:1.
- Alarm procedure: on a large display the dialog is at most 3:4 of its width high, and a procedure of text alone is only
  as high as its longest step (at 1920x1080 it was 960x1064 with the lower 60 % empty).
- Japanese and Chinese text no longer starts a line with "。", "、", "」" or a small kana, nor ends one with "「" (line
  breaking rules, kinsoku). This holds for every label: procedures, alarm texts, system pages.
- System pages on 480x320: the rows of the on-screen keyboard are 48 px high (were 43 px). The keys of a row of twelve stay
  about 35 px wide: the gaps between them are narrower now.
- Wording on the system pages: "600 s" (was "600s") and "600 秒" in Japanese, "1 key" / "3 keys" (was "0 key(s)"), the same
  for designers and users, and the transfer states start with a capital and are translated ("Source offline", "OK").
- `tools/karakuri_check.py` without arguments: it looked for the OPC UA server's old folder `HML`, failed on the warning about
  slow frames, and a check that stopped took the remaining checks with it. Each check is now run and reported, with a summary.
- README.ja.md: the list about the corner of the system settings was cut in two by the paragraphs on light / dark and language
  (in the English README too); the unit test table lists the new test files.
- A project larger than the screen opened with `--window` had its title bar off the screen: the window is made smaller
  (proportions kept) to fit the free area of the display.
- Windows: a double click on hml_runtime.exe left a black console beside the HMI, and with no project the explanation
  vanished at once. Started alone, the runtime lets the console go and says what stops the start in a message box
  (in the language of Windows). From a terminal, a script or the designer nothing changes.
- "a frame takes 25 ms to draw" appeared at every start on a still screen: the first frames are not measured and the
  warning needs frames that keep coming slow.
- With `"alarms": { "enabled": false }` the log said "not recorded" and then "recording to alarm.db"; it says one thing now.
- The OPC UA client certificate is named Tsukuraku (it was HML); README says Objects/Tsukuraku.
- Safety: a command that is ON only while a button is pressed stayed ON in the PLC when the connection failed while the
  button was held: the OFF of `on_release` was dropped like every write made without a connection. It is now kept (the
  newest value of each tag) and sent first when the connection is back; the screen shows "Release waiting to be sent"
  meanwhile. Modbus, FINS, SLMP, S7, EtherNet/IP and the OPC UA client. Every other write made without a connection is
  still dropped.
- Safety: `on_release` did not run when the held button was disabled (`bind.enabled`, `level` after a logout), hidden, its
  screen left or its popup closed, when the screens were reloaded (F5, `reload`, a deploy) or the runtime stopped (Esc,
  `exit`, a restart). It runs now, and at a stop the drivers get up to a second to send what waits.
- A write that did not reach the PLC was said in the log only. An orange badge under "No connection" now names the tag and
  why: no connection, refused by the device (a Modbus exception, an end code), no answer.
- README and the skill: the heartbeat as the recommended design for jog commands.
- `--check` and the designer's list of problems name a constant that an action cannot write as it stands: a `set`
  (also a popup's `set`, a schedule's `do`, the scanner's `on_scan`) with a value outside the tag's `min` / `max` (the
  nearest limit is written on the device) or with a fraction for an `int` tag (it is rounded).
- A project that was unloaded or loaded again while screens still waited to be built in the background left the timer
  that builds them running (two of them after a reload); a rebuild of the screens queued by a switch of the language
  ran after the project was unloaded. Both stop with the project.
- Tests: the fixture of the unit tests now fails a test that leaves something behind - an LVGL timer, a schedule, a
  driver, a loaded project, an object on the top layer. It found the timer above, a project left loaded by one test
  (a later test's "Apply" of a driver page read it again) and a queued rebuild; the workarounds in later tests are
  gone. The driver tests wait until the driver takes writes (`Runtime::wait_writable`) before the first write: "online"
  comes before the first complete read, and a write in that gap is not sent ("slmp: writes, 4E frame" failed now and
  then on a loaded machine).
- `hml_runtime --check` of a project with half a million widgets took more than a minute; it says at once that there
  are too many (under a second).
- The designer hung or stopped with "Maximum call stack size exceeded" on a project file, a screen file or a library
  file nested thousands of levels deep. Such a file is refused with a message (JSON nested deeper than 200 levels,
  widgets deeper than 64 - the limits of the runtime).
- `hml_runtime project.json --capabilities` (a project named without a folder) did not read the screens' scripts.
- README.zh-CN.md (the overview in Simplified Chinese) says what changed for a project since 0.8.0.
- Drivers: a write that was waiting in a driver's queue at the moment the connection went, or that lost its place in a
  full queue, was thrown away without a word. It is named in the orange badge now ("Not sent: <tag> (no connection)" /
  "(too many writes waiting)") and in the log, in every PLC driver. The OFF of a held button is still kept and sent first.
- System > Drivers "Apply" while a button with `on_release` is held: the release runs first and goes out through the old
  driver, as at exit and reload (the PLC kept the ON).
- FINS, SLMP, S7, EtherNet/IP and the OPC UA client: a tag whose address the PLC refuses - an end code, an item or request
  error, a CIP status, a bad status or a missing node - also after it had been read before, is greyed and counted as
  "No value" (and its alarm as "not checked"), as with Modbus. It kept its last value, shown as good.
- The widgets that read their tags themselves - `chart`, `trend`, `bar_chart`, `xy_chart`, `table`, `datetime_input`,
  `recipe_table` - are greyed while the device of one of their tags is away or gives no value, as the widgets with `bind`.
- A slider, an arc, a dropdown or a roller whose own range is wider than the limits of its tag shows the value the tag
  took (it stayed on 80 while the tag held 50).
- Remote display (VNC): a viewer that connected and said nothing kept every other viewer out for 10 s and more, again and
  again. Each new viewer's handshake runs by itself now; at most 8 wait, the oldest gives way.
- MQTT: a packet of the largest size (64 KiB) followed at once by more data ended the connection ("too much data from the
  broker").
- A text from a PLC, a broker or a reader that is not UTF-8 (Shift-JIS, random bytes) ended the runtime when the data log
  recorded it or MQTT published it as JSON (seen as exit code 0xC0000409 with an SLMP text tag in a data log group). The
  bytes are recorded as U+FFFD now. The same for the settings the device saves, `--capabilities` on a script file that
  is not UTF-8, and the designer showing the output of a run.
- `--check`: two logs given the same file (`data_log.path` and `operation_log.path` ...) are pointed out.
- A switch, slider or input field of a tag whose PLC is away changed the tag on the HMI as if the PLC had it. The write
  is refused like a button's `set`: the tag keeps its value, the widget shows it again, the badge says "Not sent".
- A number field wrote 0 for "-" or "." and 1.2 for "1.2.3". Nothing is written now ("Not written: not a number"); a
  `textarea` on a number tag no longer writes 0 while "-5" is typed or when it is emptied.
- A tag whose address the PLC refuses (a Modbus exception) kept its initial value, shown as good, and its alarm waited
  for ever. Such a tag - and any tag that got no value although the driver has read everything - is greyed like an
  offline one and named in the badge ("No value: ..."), `sys.comm.no_value` counts them, and an alarm on it says
  "NOT CHECKED" in the log and in the badge (`sys.alarm.unchecked`).
- While a PLC is away, lamps made with `bind.bg_color` / `text_color` / `border_color`, `visible`, `enabled`, an
  `animate` `when` or a condition comparing with a PLC tag stayed bright on the old value: every kind of binding is
  greyed now, as texts and bars were.
- Alarm shelving: with the clock set back, a shelved alarm stayed shelved for as long as the clock went back. A shelving
  never ends later than its own length from now (also when read back after a restart); the list shows the day when
  the end is not today.
- NaN or an infinity written to a bool or int tag (0/0 in a script, a broken value from a device) became "true" / an
  arbitrary integer. It is not written; the tag keeps its value and the log says so.
- Large screens: the time to open a screen grew with the square of the number of its widgets. A screen of 9900 labels,
  bars and LEDs took 3.4 s on a PC and 49 s on a Raspberry Pi 4 (9900 labels that are all seen: 8 s and 147 s; 4000
  numeric displays: 1.1 s and 27 s) - now 0.35 s and 1.05 s (0.38 s and 1.4 s; 0.4 s and 2.0 s). While such a screen
  runs, a frame in which 1000 labels show a new value spent 140 ms in the layout on a PC, now 2 ms. Three places in
  LVGL went through all widgets for each widget: a display event for every label that waits for a layout, the
  scrollbars of a parent for every child that gets its size, and a walk over the whole screen whenever a text area or
  a meter asks for its layout. A screen is laid out when it is built now, not at its first frame. The README has the
  table ("Checking the load") and what keeps a screen with thousands of values light.
- Values of a device that is away: a greyed widget was translucent, so a widget placed under it showed through - a "HIGH"
  lamp shown over a "NORMAL" one read as both while the PLC was away. A greyed widget with a background or a picture is
  as solid as before now, its colours go towards grey; a text or lines alone are drawn faint as well.
- Styles: `bg_opa`, `opa` and the other opacities above 100 (255 written for "solid") wrapped around and gave a
  translucent widget. They are limited to 0 - 100 now.

## 0.8.0 - 2026-12-04

The HMI says when a PLC does not answer, a project can be taken from a device and compared before a deploy, alarm floods,
first-out, shelving and procedures, tags from a PLC export, screens from a photo, a keyboard that opens next to the field, and
what the third quality review found.

**Changed**

- A project that raises more than 10 alarms within 10 minutes now has alarm floods: the list order and the mail change while
  one lasts (see "Added"). `"flood_count": 0` in `alarms` keeps the old behaviour.
- Designer: animations are set in cards instead of JSON. Choose what moves (blink, pulse, spin, fade, move, width / height,
  turn, grow, a color, pictures one after the other) and only its settings are shown, with their units; "Moves while" is a tag
  and a comparison as in a bind. Problems are shown under the cards; the JSON is still there, closed.
- Designer: the window's close button asks when the project has changes that are not saved: save and close, close without
  saving, or cancel.
- Designer: questions are asked in the designer's own box with buttons that say what they do ("Restore" / "Discard them",
  "Delete" / "Keep it" ...) instead of the browser's "this page says" box with OK / Cancel, which did not fit the questions.
- Designer: the condition of a data transfer is a form (a tag, a comparison, "invert"), as the condition of an animation.
- Designer: an MQTT publish / subscribe row as one JSON message of several tags is set in a dialog (the `{ }` button of the
  row): the places in the message and their tags, fixed values and the place of the time. Problems list a place that does not
  start with `/`, a message without a topic and one without tags.
- A screen that is heavy to draw no longer takes the whole main loop. The runtime measures each frame and draws less often
  when drawing would take more than half of the time (`display.draw_share`, 50 by default; `display.max_fps`, 60 by default),
  so that touches, tags and scripts keep their time. A 1080p screen with many moving things that took 57 ms a frame on a
  small device kept the main loop 98% busy at 17 frames/s; it is now drawn about 9 times a second. Light screens do not
  change. When frames stay limited for 5 s, the system log says so. Both settings are in the designer, Project > Display.
- Nothing is drawn while the screen saver has the screen dark (it drew everything behind the black layer before); turning the
  screen on draws it as it is then.
- A keyboard narrower than the screen (a large display, or the number pad on 800x480) opens next to the field being edited -
  to its right, else its left, else below or above it - instead of at the bottom edge far from the field. It never opens over
  a button, a switch, another field, anything with an action or the alarms; where every place would cover one it stays at the
  edge where the screen put it, as does a keyboard as wide as the screen.
- The on-screen keyboard is never larger than a finger needs: at most 1000 x 340 for the letters and 480 x 320 for the number
  pad (at 130 dpi; more on a display with a higher `dpi`), centred where it is aligned. On a 1920x1080 display "100%" x "45%"
  made a number pad 1920 px wide. A smaller size asked for is kept; on an 800x480 display the number pad is now 480 px wide
  instead of the whole width. The designer draws the keyboard with the same limit.
- `hml_runtime` without arguments (production) finds its project in its own folder: the deployed one (`active_project`),
  `hml_runtime.json`, then the only project in `projects/`. It stopped before looking at `active_project` when the current
  folder had no `project.json`. Nothing found: it says where it looked.
- The old name "HML" is gone from what people see: the designer's open / save dialogs ("Tsukuraku project"), the screen
  shown when no screen loads, the default mail subject and VNC desktop name ("Tsukuraku"), the demo projects' titles and texts,
  and the Raspberry Pi service's description. The file format (`.hmlproj`) and the program names stay (the OPC UA
  server's folder: below).
- OPC UA server: the default folder under `Objects/` is `Tsukuraku` (was `HML`); the demo projects use it too. A client that
  looked for `Objects/HML` needs the new name, or `"folder": "HML"` in the project.
- Esc ends the runtime only in a window: in full screen (a kiosk) it does nothing, in a text field it cancels the edit. A
  quit is written to the operation log.
- A `"severity": "critical"` alarm cannot be shelved unless its item says `"shelvable": true`.
- `./build.sh --sdl-builtin` (Linux) stops when SDL finds no Wayland on the build machine and names the packages to install.
  SDL left Wayland out without a word, and the runtime said `wayland not available` on the device. `-DHML_SDL_WAYLAND=OFF`
  for an X11-only runtime.
- `./build.sh --sdl-builtin` (Linux): when SDL finds no Wayland, the build names what pkg-config did not find (of
  `wayland-client`, `wayland-egl`, `wayland-cursor`, `egl`, `xkbcommon`, and `wayland-scanner`) and the `PKG_CONFIG_*` it looked
  with - for a cross build, where one of them is missing was not to be seen.

**Added**

- Skill: a screen from a photo of the HMI in use today, a screenshot or a sketch on paper (`reference/from-photo.md`): what
  to read from the picture, what to ask instead of guessing (addresses, what a button does), another screen size, empty
  placeholders for the screens the navigation names, and comparing the render with the picture. Tried with fresh AIs on a
  clean screenshot, a tilted photo with a reflection and a hand sketch (`tests/ai_trials/from_photo/`).
- Alarm management, part 2 of #371:
  - Alarm flood: more than `flood_count` alarms (default 10; 0 = off) within `flood_minutes` (default 10). The alarm list shows
    a red line and puts the most severe and the oldest first; the banner too; mail goes once when the flood starts and once
    when it is over instead of for every alarm; recorded as `flood` / `flood_end`; tag `sys.alarm.flood`.
  - First-out: alarms with the same `first_out` group mark the first one raised (`1ST`): the cause, not what followed it.
- Alarm management, part 3 of #371: `"kpis": true` on the alarm summary shows the numbers of alarm management for the span
  chosen, each with its target (ISA-18.2 / EEMUA 191) and red when over it - alarms a day (144), the most in 10 minutes (10),
  the share of time in floods (under 1 %), chattering alarms (0) and standing alarms (5). Messages (`"ack": false`) are not
  counted. In the designer: "Alarm summary" > kpis.
- Alarms: a procedure per alarm - `"procedure": { "steps": [ { "text", "image" } ], "contact" }` - what the operator can do
  before calling maintenance. `alarm_list` and `alarm_banner` show a "Procedure" button on such alarms; it opens the steps one
  page at a time (text and picture, the contact on every page, Back / Next / Done; it fits 480x320). Opening and finishing are
  written to the operation log. Action `alarm.procedure`. `--check` finds missing pictures and texts. In the designer: the
  Procedure button of a row of the alarm table. The demo's "temperature high" alarm has one.
- Alarm management (ISA-18.2 / IEC 62682), part 1 of #371:
  - Suppression by design: `suppress_tag` / `suppress_condition` / `suppress_value` on an alarm keep it away while the machine
    is stopped, during a changeover and so on.
  - Shelving by the operator: holding a row of the alarm list keeps that alarm away for a time (`shelve_minutes`, a reason of
    `shelve_reasons`, `shelve_level`); it comes back by itself, and as a new alarm if its condition holds. Shelved alarms stay
    in the list in grey; "Bring back now" on a tap. `"shelvable": false` forbids it (an emergency stop). Lasts over a restart.
  - Recorded: `suppressed` (the condition held meanwhile), `shelved`, `unshelved`; the operation log has who shelved what.
    Tag `sys.alarm.shelved`; action `call alarm.shelve`. Both are in the designer (the alarm table and the alarm settings).
- `./build.sh --sdl-builtin --no-wayland`: an X11-only runtime (the build stopped without Wayland since it was required);
  `build.sh` passes what follows `--` to CMake.
- Logging in with a card (a card reader that types, `scanner`): a card logs its user in, also on the login screen. Cards are
  registered on the device (System > Users > Register card / Remove card) or written as `"card"` in the user list; only a
  salted hash is kept. A card alone logs in up to `users.card_max_level` (default: one below `system_level`) - the system
  settings still ask for the PIN. A card's number is never handed on as a scan.
- A PLC or device that does not answer is said on every screen without the project doing anything: a red "No connection:
  <driver>" badge in the top right corner after 3 s, and the values its tags give are greyed at once, so that an old value is
  not taken for the present one. Tags `sys.comm.down` and `sys.comm.drivers`. `"comm_warning": false` leaves the badge out.
  Before, nothing on the screen changed (only the log said so) unless the project showed a `status_tag` itself.
- Designer: what changed, before a deploy - the deploy dialog's "What changed …" (and ⋯ > "Compare versions") shows the
  project against what the target runs now, the last Git commit or another project file: the screens that
  changed before / after with the places that differ marked, the other changes (tags, alarms, drivers, scripts, users without
  their PINs ...) as a list, and "Save record …" writes it all into one HTML page with the date, the target and an "approved
  by" line.
- Runtime: `--check --time "YYYY-MM-DD HH:MM:SS"` - the clock tags show that time, so that two renders can be compared.
- Deploy: "What changed …" compares with what the target runs now. Direct asks the runtime for its project (new request
  `GET` of the deploy protocol: only from a designer the device has accepted; logs, the device's own settings and certificates
  are left out; recorded in the security log). Over SSH it is packed on the target and copied. A runtime older than 0.8 cannot
  give its project: send the runtime along once, or compare with the last Git commit or another project file.
- `sys.health.*` tags, every 5 s: uptime, CPU and memory of the runtime, free disk of the project, CPU temperature (Linux),
  how busy the main loop is. Shown on a screen or sent on by the MQTT driver / OPC UA server like any tag.
- A manual (Japanese first): a site on GitHub Pages, https://bamchoh.github.io/tsukuraku/, built from `docs/manual` with
  MkDocs. One part for those who make screens in the designer (start, screens, tags and drivers, alarms / trends / logs, AI,
  deploy), one for those at the device (screens and login, alarms, system settings, USB memory, when something is wrong). The
  pictures are made again with `python -I tools/manual/shots.py`: the runtime draws the device screens, and the designer's own
  page is taken through its debugging port - never the desktop, and the addresses and folders of the PC become examples.
- `hml_runtime --print-config`: what `hml_runtime` alone starts with, as a `hml_runtime.json`.
- SDL on Linux: `XDG_RUNTIME_DIR` and `DISPLAY=:0` are set when missing and the session or the X server is there (a service or
  an autostart often lacks them).
- IC card readers through PC/SC (Sony PaSoRi RC-S380, ACS ACR122U ...): `"scanner": { "pcsc": true }` (designer: Project tab >
  Barcode / card reader). The number of a card put on a reader logs its user in, or is a scan. Windows: winscard; Linux:
  pcsc-lite, loaded when the runtime starts (`pcscd`, `libpcsclite1` on the device).
- Designer: "From a PLC file …" also reads PLCopen XML (CODESYS and others) into an OPC UA client: global variable lists and
  program variables, struct members, enums and array elements; the node id is made from a pattern
  (`ns=4;s=|var|<device>.Application.{path}`). `tools/karakuri_check.py plc-import-opcua` reads and writes them over OPC UA.
- Designer: tags and their addresses from a PLC program's export - Tags > "From a PLC file …" reads an L5X of Studio 5000
  (EtherNet/IP), a PLC tag table of TIA Portal (S7) or the global labels / device comments of GX Works (SLMP). The tags to
  import are chosen from a list (what cannot be read is shown with the reason); the tags and the driver's map rows are made
  in one undo step, read only by default. `tools/karakuri_check.py plc-import` reads and writes the imported GX Works labels
  over SLMP.
- `hml_runtime.json` next to the runtime (or `$HML_CONFIG`): `./hml_runtime` alone starts with the project and options written
  there, and its `env` sets environment variables (`SDL_VIDEODRIVER`, `DISPLAY`, `HML_INPUT_LOG` ...) before anything starts.
  The command line and variables that are set already win; a deployed project still comes first.
- Barcode and card readers that type like a keyboard (`scanner` in project.json; designer: Project tab > Barcode / card
  reader): a code typed fast and ended by Enter is read wherever the focus is, into `sys.scan.code` (and a tag of the
  project), `sys.scan.count` counts the scans, and `on_scan` runs actions. On Linux the keys of the keyboard are read by the
  runtime (US layout, shift for capitals). `--check` checks the section.
- SDL build: when no window can be made (`wayland not available`), the log says why as far as it can be told: the video
  drivers the runtime was built with, whether the Wayland socket is there and may be used (and where one is), and which of
  the libraries SDL loads for Wayland the device does not have.
- SDL build: the log says the video driver and the touch devices SDL found; `HML_INPUT_LOG=1` logs every touch and click.
- System settings: Operation log and System log pages (under Service), when the project records them - the logs newest first,
  a page at a time, the system log with a level filter. Read only.
- `--stats` also says what the drawing costs, in a `draw:` line under each `stats:` line: frames per second, the share of the
  screen a frame draws, the biggest area drawn (where), and per frame the time of layout, drawing and handing the picture to
  the screen (flush). It tells a screen that is redrawn whole from one that is sent whole, as on a device where the main loop
  was 98% busy with 55 ms frames.
- Linux: `./build.sh --sdl-builtin` builds the runtime with SDL2 inside, for a Wayland (or X11) desktop on a device where no
  libsdl2 can be installed. README: how to run on Wayland (`SDL_VIDEODRIVER=wayland`).
- Runtime on a PC (Windows, a Linux desktop): full screen - System > Display > "Show as" (Window / Full screen) or `F11`. The
  project keeps its size and is scaled to the screen with its proportions kept; clicks and touches land where they are seen.
  The choice is kept for the project on that PC (`project.local.json`, `"window": { "fullscreen": true }`);
  `--fullscreen` / `--window` on the command line win over it.
- System settings: the choices of a list are shown in the language of the system screens.
- `tools/rpi/hmlcpu.sh`: how busy a device is, for one without `top` (plain `sh`, reads `/proc`): the whole machine (user,
  system, interrupts), `hml_runtime` and each of its threads, and the busiest kernel threads over a few seconds
  (`sh hmlcpu.sh 5`). The README says how to read it together with `--stats`.
- README and NOTICE: a trademark notice. The device and protocol names (EtherNet/IP, S7, FINS, SLMP, Modbus, OPC UA, VNC,
  Raspberry Pi ...) belong to their owners; Tsukuraku is not affiliated with or certified by them and claims no conformance.

**Security**

- A project could make the runtime overwrite any file it may write (the exports of the logs and recipes, `recipes.path`)
  and read any file (`recipe.import`): the device's keys, its runtime, its settings. A destination is now a `.csv` inside the
  project folder or on a USB drive; anything else is refused and noted in `security.log`. `recipes.path` must be a folder
  inside the project.
- `--check` (and so the designer's "What changed", which renders another project) ran the project's scripts with their
  exports, mail and uploads: they are not run there any more.
- Packing a project on Windows left `Project.Local.json`, `PKI/` and `Logs/` in when written in other letters: excluded in any case.
- Reading a PLC file stops at 100,000 tags: a small crafted L5X (arrays in arrays) made the designer run out of memory.
- "What changed" and its record showed a user's card number: hidden like the PIN.
- The driver type `"opcua"` (another name of the OPC UA server) was left out of what a project can do (`--capabilities`, the
  question before running another project): its open port is listed now.

**Fixed**

- Designer: the text the AI button gives (and the skill's description) named the product "HML (LVGL HMI)"; it says Tsukuraku.
- `--check` said nothing about a misspelled key at the top of project.json and in `display`, `theme`, `tags`, `alarms`,
  `data_log` (and its groups), `users` (and its list), `operation_log` and `system_log` (`flood_cout`, `mni` ...), nor
  about a tag `type` it does not know (taken as float): it does now.
- Designer: the right button no longer opens the browser's menu (back, reload, save as, print ...). A widget still has the
  designer's own menu, and a text field keeps cut / copy / paste.
- Designer (Windows): no small window for half a second at the start - the window comes up maximized at once, and is
  restored to the middle of the screen.
- Designer: looking at an OPC UA server driver wrote `"tags": []` into the project - saved, the server published no tag at
  all. A table that is not there stays away until a row is added; removing the last published row means all tags again.
- Designer: Esc on "Changes that were not saved were found" threw the unsaved work away; it now decides nothing (asked again).
- Designer: F5 / Ctrl+R reloaded the designer's page (the undo history gone), Ctrl+P printed it, Alt+Left went back: these keys
  do nothing now.
- Designer: a "100%" wide widget put from the palette stood 340 px out of the screen, and the keyboard lost its bottom
  alignment: such a widget starts at the left edge, one its defaults align keeps that.
- Designer: a PLCopen node id pattern without `{path}` / `{name}` gave every tag the same node: refused. The pattern is kept on
  the PC. Importing a PLC file again keeps the access chosen by hand for each row.
- Designer: Japanese texts for what was left in English (PLC file errors, "What changed", what a project can do before it is
  run - also on the device when a deploy asks, the touch / OPC UA server / bar chart hints, the F1 list ...).
- Designer: a driver with rows and a user are deleted only after a question; a removed table row says Ctrl+Z brings it back.
  A row or a tile that opens something on a click is reached with Tab and pressed with Enter.
- Designer: the "call" action offers the runtime's functions; `--check` knew `alarm.procedure` as no function.
- Designer: a procedure step left empty by Esc, a procedure without steps and a recipe table without a book are in the
  problem list; Esc no longer closes the deploy dialog while it is busy.
- Shelving with reasons took the first reason when nobody chose one: no reason is chosen at first, and the times wait for one.
- A number typed out of the range of a field (its `min` / `max`, the tag's limits) was written as the nearest limit without
  a word: it is not written, and a red note says the range. The range is shown above the field while it is edited.
- A damaged `logs/system.db` stopped the system log for good: it is set aside and a new one is started, as the other logs do.
- A script that never ends was cut every time and run again, and the screen nearly stood still: after 3 timeouts in a row it
  is stopped until the project is loaded again (the system log says so).
- The same log line again and again (a failing script) filled `hml.log`: repeats are counted and said in one line.
- The log page's paging buttons and level choice are 48 px high (were 40).
- An alarm with a procedure on a narrow banner or list: the procedure button shows only its symbol and a narrow banner
  leaves out the time, so the message can be read; a long message in the list is one line instead of two half ones.
- The deploy asks again when a project writes to other addresses, or its `write_ranges` / `allow_system_write` change (the
  fingerprint covers them; a project that writes to a device is asked about once more after this update).
- `--check` and the designer's problem list name a PLC driver that writes without `write_ranges`, and `allow_system_write`.
- SDL build (PC, Linux desktop, Wayland): with `display.zoom` other than 1 every touch landed at the wrong place (LVGL divided
  a finger's position by the zoom once more), and a touch whose event did not name the window did nothing. Both are made right
  before LVGL sees them.
- System > Storage (Linux): an internal eMMC (or NVMe / SATA disk) mounted under `/mnt` or `/media` was listed as a USB
  memory, and an unmounted partition of it - or of the system's own SD card, which says HOTPLUG - was mounted by the runtime
  as one. Now only USB devices and cards in a slot are, never the disk the system runs from (`lsblk`'s TRAN and the parent
  disk); without `lsblk` the folders are listed as before.
- A project that was unloaded kept being asked to rebuild its screens when the language was switched (in the runtime's
  own tests, a later screen was rebuilt under them).

## 0.7.0 - 2026-12-02

Everything that is pressed is at least 48 px high, also in the 480x320 samples, and what remained of the two quality reviews.

**Changed**

- Alarms on a tag that no driver reads (a script's, a schedule's) wait 1.5 s after the start for the project's first value
  before they are raised on the initial value: they were raised and cleared at once on every start, an unacknowledged pair.
- The 480x320 samples: everything that is pressed is at least 48 px high now, as the README promises (were 26 to 36 px).
  `lcd35`: a tab bar of 48 px at the bottom, with who is logged in at its right end (a touch logs in; it was a small text
  in the title bar); the title bar is thinner. The Widgets screen has a second page (`widgets2`: Jog, lamps and things that
  move), reached with "More >". Recipe rows are 48 px high, so the table scrolls to show all five items. `factory35`:
  the run switch is 48 px high, and the name tags over the machines are not pressed any more - the machine under a tag
  opens its details, as before. A project copied from these samples keeps its own layout.
- The buttons inside the trend (range, scroll, Now), the alarm history (page back and forth) and the recipe table (Write, Read,
  Save as, Del) are 48 px high (were 40), as everything else that is pressed. The plot of a trend is 8 px lower for it.

**Fixed**

- System > About and its tile in the menu say when a log cannot be written, in short: the file's name and the reason in words
  (the disk is full, read-only ...), "and 2 more" - it was a long path and SQLite's English. On a Raspberry Pi whose service
  is older than its runtime (updated by deploy), System > Deploy and the system log say that a runtime that does not start is
  not put back, and to run `install_service.sh` again.
- `--check --render __system_transfers` said "no transfers" for a project that has some: it says they are listed while the
  project runs. The line over the keyboard (when it hides the field) names the field being typed into.
- Designer: the hints of the logs speak of buttons and actions instead of command lines.
- The runtime no longer prints LVGL's "Deprecated: use the dedicated lv_obj_set_<flag>() setters" warnings at every start.

## 0.6.0 - 2026-12-02

A second quality review along ISO/IEC 25010 (issue #294), of 0.5.0 and what changed in it. Read "Changed" before you update
a device.

**Changed**

- Raspberry Pi: run `sudo ./tools/rpi/install_service.sh` again after the update (without a project it keeps the one the
  service runs). Only then does the service put the runtime before back when a new one does not start.
- Alarms and the operation log are written to the file every second again (0.5.0: every 5 s); the data log keeps 5 s.
- TCP drivers on Windows wait at least 2.5 s for a connection, so that a wrong port is told apart from no answer.
- System settings from a project: the Storage page acts only on a touch on its own screen, like Deploy, Keys, Remote and Users.
  The other pages that change settings (network, mail, uploads, drivers ...) act for a person's touch - also a button of a project
  screen - but no longer for a script on a timer, a schedule or the start of the project. The tag pages (monitor, device) stay open.

**Security**

- A project's script could install a project from a USB memory (Storage: install, then yes) with nobody at the device - which also
  marked it approved for deploys - or write a backup with the device's passwords to it. (quality review, round 2)

**Fixed**

- Designer: `max_height` is drawn on the canvas as on the device (the box was drawn at full height), and its row says it works for
  a widget whose height is "content". (quality review, round 2)
- Alarms and the operation log are written every second again unless `commit_s` says otherwise (0.5.0 waited 5 s for them too:
  a kill lost the last alarms and acknowledgements); the data log keeps 5 s. Rows that could not be written until a stop are said
  to be lost (the last message said they were kept). The `max_rows` limit of the data log no longer sorts every group at every
  start and every hour (1.2 s and 13 MB on a Raspberry Pi): only a group over its limit. (quality review, round 2)
- Designer, Deploy without SSH: the note that the device runs another version (or kept its own settings) was a line in the log
  under a green "Deployed."; it is the result now, in yellow. It said "older than 0.4.1", a version that was never released.
  In Japanese, the device's answers (a damaged file, busy installing ...), the destination line, the methods and the steps at
  the device ("System > Deploy > Add a designer") are translated. (quality review, round 2)
- System settings: the rows and buttons of Tags, Schedule, Transfers and Storage, and the users of the login, were 30 to 44 px
  high, below the 48 px the README promises; they are 48 px now (the lists scroll). The PIN keys of the login at 480x320 stay at
  about 42 px, and the README says so. (quality review, round 2)
- System > Schedule and Transfers on a 480x320 display: a long name wrapped and the row cut both lines in half ("..." was
  asked for, but works only for a label of a fixed height). One line each now, the next time in full; a tap on a transfer shows
  it whole above the list. (quality review, round 2)
- The device's `security.log` now also keeps designers that are not accepted and tried to connect (the first try of each), and a
  project installed from a USB memory, going back to the project before, and a backup with the device's passwords. (quality
  review, round 2)
- A power cut while a project was installed, after the device's own files (users and settings, logs, pki) had been moved aside
  and before the swap, left the device without them - and the next install removed them. They are moved back at the next start.
  (quality review, round 2)
- Windows: a TCP driver to a wrong port said "no answer - check the address, the cable, and that the PLC is on" (Windows reports
  "refused" only after about 2 s). It waits for a connection at least 2.5 s on Windows and says "refused - check the port".
  (quality review, round 2)
- System settings in Japanese, German and Chinese: the messages of the Network page (a static IP without an address, no network
  device, nmcli failed ...) and the reasons a runtime from a designer was not installed were English. (quality review, round 2)
- Designer, Uploads: "Send every night" added a schedule again on every press, and one that named each upload - renamed, it
  silently sent nothing. It adds one `upload.run` for all uploads (with `catch_up`), once, and says so. A schedule naming an
  upload that does not exist is a problem. "Add tag" in the list of problems picks the type from all uses of the tag (text for
  a text field, bool for a switch), once per tag. English left in Japanese: the font hint of a new project, the actions reload,
  exit and language; the weekday field says "empty = every day". (quality review, round 2)
- Designer: the alarm table struck out `clear_delay_ms` and `deadband` as ignored where they work; a line under it explains the
  three. The list of problems finds what `--check` finds in alarms (a delay or deadband below 0) and schedules (set / toggle /
  inc / dec without a tag, goto without a screen - it said "undefined"). In Japanese, names in messages (a screen "Alarm list")
  were translated; only the reasons after "Deploy failed:" and the like are now. The problems of schedules, uploads and the bar
  chart are in Japanese. (quality review, round 2)
- Raspberry Pi, `tools/rpi/install_service.sh`: run again without a project (as 0.5.0 asked after the update), it could switch the
  device to the lcd35 demo; it keeps the project of the installed service now. A folder with a space or a sign in its name made a
  unit that did not start, and the script said it worked; it refuses such a folder now. The start limit of `hml.service` was in a
  section where systemd ignores it. `apply_lcd.sh` was not executable in the package. (quality review, round 2)
- A data log that could not be opened showed "Logs: recorded" on System > About: the problem was cleared as soon as it was noted.
- `system_log.path` could point outside the project (an absolute path, `..`): like the other logs, only a `.db` file inside the
  project is used now, else `logs/system.db`. The README said the system log is written every `commit_s` seconds: it is every
  second. (quality review, round 2)
- Alarms: a value that is not a number from a PLC (NaN, a broken sensor) cleared an active "high" alarm and never raised a "low"
  one. The alarm keeps its state now until a number comes, and the console names the tag. (quality review, round 2)
- Alarms with "record" switched off in the designer (`"alarms": { "enabled": false }`) were not watched at all: no banner, no
  mail, and `--check` said nothing. They are watched and shown now; only the history is not recorded. (quality review, round 2)
- The tag `sys.log.error` (0.5.0) stayed 0 on a normal start: the timer that sets it was made before LVGL ran. It is 1 now
  while a log cannot be written or opened. (quality review, round 2)
- Deploy without SSH with the runtime sent along: the designer said "send the runtime along" (the device is older, or its
  version differs) although it had just sent it - the version came from the runtime that ran before. It says which version the
  device ran before the new runtime now.

## 0.5.0 - 2026-12-01

A quality review along ISO/IEC 25010 (issue #261): what was hard to use, unclear, unreliable or unsafe on the device and in the
designer. Read "Changed" before you update a device.

**Changed**

- Raspberry Pi: run `tools/rpi/install_service.sh` again after the update. The new service puts the runtime before back when a
  runtime sent by a designer does not start 3 times in its first minute (`hml_runtime.trial`, `hml_runtime.prev`).
- Deploy without SSH: the designer and the device tell each other their versions. A designer of 0.5 still reaches devices of 0.4
  (it greets them the old way) and says to send the runtime along; keep the designer and the devices at the same version.
- TCP drivers (Modbus TCP, FINS, SLMP, S7, EtherNet/IP) give up connecting after their `timeout_ms` (at least 1 s), not after
  the 20 s or more of the system. A PLC on a slow network may need a larger `timeout_ms`.
- SLMP keeps the newest writes when its queue is full, as the other drivers (it dropped them).
- Logs are written to the file every 5 s (`commit_s`, 1 to 60), not every second: a data log of 5 tags wrote about 1.4 GB a day
  to a Raspberry Pi's SD card (now about a third). A power cut loses what was not written yet - up to `commit_s` seconds. (quality review)

**Added**

- Style `max_height`: a widget whose height is `"content"` grows up to it and scrolls beyond it. In the designer and in `--check`.
- Alarms: `delay_ms` (raised only when the condition has held that long), `clear_delay_ms` and `deadband` (a comparison clears only
  that far back over the limit): a signal wavering around its limit raised 14 alarms to acknowledge in 30 s. `--check` names an
  alarm's unknown keys. In the designer's alarm table too. (quality review)

**Security**

- What changes who may change the device - designers accepted or removed, runtimes, local settings removed, SSH keys (which were
  not recorded at all), remote viewing, users and PINs, refusals of the project - was kept only in the project's operation log,
  which a project can leave out. The device keeps it in `security.log` in its keys folder too. (quality review)
- The designer's key, taken over to `%APPDATA%\hml_designer\keys` in 0.4.0, was copied: the old `designer.key` stayed next to the
  program where every user of the PC could read it, and a `known_devices.json` there was merged on every start. They are moved
  now, once. On Windows a private key (designer, device) can be read by its owner and SYSTEM only. A USB backup says that it
  holds the device's passwords and PINs. (quality review)
- Deploy without SSH: one connection that sent a byte now and then held the only serving thread for hours (deploying was blocked
  for everybody): the handshake and the greeting must be done within 10 + 5 s. The operator's question named the sender by what it
  called itself in that connection ("Official Update Server"): an accepted designer is named as it was accepted, with the start of
  its fingerprint, and what it calls itself now only beside it. A log database `path` could point anywhere the runtime may write
  (absolute, `..`): only a `.db` file inside the project now. (quality review)
- A project's script, button or schedule could press the device's own security buttons through `system.do` - Install a runtime
  a designer had sent, Accept any designer, Allow the runtime - within a fraction of a second, without anybody at the device
  (quality review). Deploy, Keys, Remote and Users now act only on a touch on their own system screen; a project screen named
  `__...` (which could stand in for them) is skipped. The "can do more" fingerprint now includes the code of the scripts: a
  project whose script does something else is asked about again (projects with scripts are asked about once more after the update).

**Fixed**

- Designer in Japanese: the title ("(unsaved)"), the status bar ("screen", the widget type) and the hint of an empty Scripts tab
  were English. (quality review)
- Modbus TCP, FINS, SLMP, S7, EtherNet/IP: connecting to an address where nothing answers waited about 20 s on Windows (minutes
  on Linux), and the runtime could not stop meanwhile (21 s to stop instead of 3). A connection is given up after the driver's
  `timeout_ms` (at least 1 s). (quality review)
- System settings: a long question (a project that arrived, on a 480x320 display) pushed its buttons off the screen; its text
  scrolls now and the buttons stay. (quality review)
- Recipe table: the question before writing, reading or deleting showed Cancel and OK in the same colour; Cancel is grey now,
  and both are 48 px high (were 40). The lcd35 sample shows "Login" in its title bar while nobody is logged in (the place to
  tap was empty). (quality review)
- Designer: an unknown tag in the list of problems has a button that adds it (a bool when it shows or hides something). A trend or
  bar chart without a data log group says to choose one and where groups are made (it said `no data log group ""`). In Japanese,
  a tag named like a word of the designer (`running`) was translated in messages; names stay as they are now. The README calls
  the Modbus data types as the designer does (`uint16` `int16` ..., the short names still work). (quality review)
- SLMP: with its write queue full (a long time without a connection, or thousands of tags written at once) it dropped the newest
  write. Like the other drivers, the oldest gives its place now, and the console says once that writes are waiting. Driver logs
  name the page System > Addresses (it was System > Device). (quality review)
- A log that cannot even be opened (the runtime installed into a folder it cannot write) is said on System > About and in
  `sys.log.error` too, not only in the console. (quality review)
- A runtime sent by a designer that did not start on the device stayed there, and the service restarted it until it gave up.
  It is on trial now for its first minute: on a Raspberry Pi the service puts the runtime before back after 3 starts that did not
  last (run `tools/rpi/install_service.sh` again to get it). On Linux the device no longer has a moment without a runtime while it
  is replaced. (quality review)
- Designer: what a schedule does ("do") was typed as JSON. It is edited like the actions of a button now, one card per action,
  and Schedules and Transfers show each item as a small form (they were squeezed into one line of the narrow column). A new
  schedule or action writes `true` only into a bool tag (it wrote `true` into a float tag). Uploads: a button adds a schedule that
  sends them every night, in place of a hint with the JSON of the action. (quality review)
- A log that could not be written (a full disk, an SD card gone read-only) said so once in the console and nowhere else. System >
  About shows which file and why, and the tag `sys.log.error` is 1 while it lasts. (quality review)
- Designer in Japanese: the reasons of a failed deploy, open or save stayed English ("Deploy failed: nobody accepted this
  designer at the device in time"). They are translated now, with what to do at the device. (quality review)
- Deploy without SSH: a designer and a device of different versions did not know it (a newer project ran on an older runtime with
  parts left out). The device says its version now and the designer shows it, and says to send the runtime along when they
  differ or the device is older than 0.4.1 (devices of 0.4.0 are still reached). The designer said "0.1" as its own version:
  it is the release's now. (quality review)
- System > Remote: the switch showed ON while the state said "Off (the project does not use it)", and Remove the password
  answered as if one had been removed when none was set. The switch shows off then, Apply says where it is switched on (the
  designer), and Remove says that no password is set. (quality review)
- System > Network: Apply changed the address at once with only "not empty" checked - a typing mistake made the device
  unreachable. The address (a.b.c.d/8..30, not the network or broadcast address), the gateway (in that network) and DNS are
  checked, and a change is applied only when Apply is pressed a second time (the page says what will happen). (quality review)
- System settings: Back on a page with Apply threw away what was typed and not applied, without a word. With changes not applied
  it says so once and stays; pressed again, it leaves. (quality review)
- Login at 480x320: the PIN keys, the users and Back / Logout were 30 to 34 px high (about 5 mm on a 3.5 inch screen). The user
  and the PIN share a line there now, and the keys are about 42 px, the users 42 px, the buttons 40 px. (quality review)
- Designer: with 2000 tags every edit froze the designer for about 2 s (the tag suggestions were built again each time): now about
  0.3 s; they are built again only when the tags change. (quality review)
- Recipes: a damaged recipe file on the device was silently replaced by the project's recipes on the screen, and the next save
  wrote over it. It is kept as `<book>.json.damaged-<time>` and `sys.recipe.status` says so. (quality review)
- System settings: Runtime and Remove (Deploy), Delete (Keys, Users) and Save (Schedule) were grey until a row of the list was
  tapped, with nothing saying so - at 480x320 the list is below the fold. They can be pressed now and say what to do first; the line
  over each list says it too. (quality review)
- Designer: Preview and Run were grey with no lasting reason when `hml_runtime` is not next to the designer (their tooltips say it
  now); the status tag of a driver and the Modbus address had no explanation; map rows without a tag or address, and alarms or
  data log groups without a name, showed "no problems" while the runtime skipped them. (quality review)
- The system screens in Japanese, German and Chinese still showed English where a text has names or numbers in it: the questions
  of Deploy (a runtime or project that arrived, a new designer, Remove, allowing the runtime), Keys and Storage, and messages
  such as "mail is switched off", "Delete the user ...?", "The password needs at least 6 characters.", "0 to 86400 seconds",
  "all run". They are translated piece by piece now. (quality review)
- A log write that failed (the file busy, full, an SD card read-only for a while) threw the rows away, and the message said
  "not an error": the rows wait in memory now and are written when it works again (said in the log). `max_size_mb` took the
  oldest rows of all groups - a busy group took a quiet one's history - and cut the data log's minute summary: now the group
  with the most rows gives way, and the summary is not cut by the size of the samples. (quality review)
- A PLC that was never reached (a wrong address, a PLC that is off) left only "disconnected" in the log, as information: it is a
  warning now, with what to check (no answer / refused / no route). The login message was cut at 480x320 (a misspelt `long_mode`);
  the Sound tile had the wrong icon; the widget names cut off in the designer's palette show whole when pointed at. (quality review)
- Installing a folder project (Deploy, USB) wrote the new files into the live folder: a power cut halfway left a project that did
  not load, and a runtime that ended at start without its system screens. The new project is now put together beside it and the
  folders swap places by renames; a cut between the renames is finished (or undone) at the next start. (quality review)
- Recipes: Write with the PLC away put the values into the tags - the recipe table showed them as "Current" - and the driver
  dropped them. Write is refused now while a tag's driver has no connection (nothing is written), and the recipe table shows
  why over the recipe's name (a project screen may not show `sys.recipe.status`); also for Read, Save as and Delete. (quality review)
- Raspberry Pi: `tools/rpi/hml.service`, `hml-splash.service` and `hml.sudoers` named the developer's own account, folder and
  project, so a service installed as the README said did not start on anybody else's Pi. They are templates now, filled in by
  `sudo ./tools/rpi/install_service.sh [project.json] [--splash] [--sudoers]` for the user who runs it and the runtime's folder;
  the README shows that one way (it also showed a second, different unit). (quality review)
- Docs and texts that sent a beginner the wrong way (quality review): the quickstart told to switch on Receive projects *and* Add a
  designer - the second tap switched adding off again and the deploy was refused; the Japanese Deploy dialog and README.ja named the
  device's buttons in English (Receive projects, Accept ...) where the Japanese device shows プロジェクトを受け取る, 承認 ...; the Deploy
  button said "over SSH"; the quickstart had no word about the Pi's desktop and a link to the skill that did not work in the package;
  plc-testing named a Logs page that does not exist; README named an action `set_language` (it is `{ "action": "language" }`) and
  said the system screens are always dark (a light theme makes them light).
- System settings: a button of a page with Apply (Send a test mail, Send now ...) threw away what was typed and not applied,
  without a word, and ran with the old settings. What was typed stays, and the page says it is not applied yet. (quality review)
- Windows: a project in a folder with Japanese (any non-ASCII) letters ended the runtime at start (also Run / Preview from the designer
  and `--check`): the runtime now uses UTF-8 for its command line and file names. (quality review)
- A damaged `project.local.json` was read as empty and written back a few seconds later with one section: the device's users and
  PINs, driver addresses and passwords were gone. It is now kept as `project.local.json.damaged-<time>` first (and said in the log);
  the users and the driver page write it all-or-nothing, as the others did.
- A damaged `logs/alarm.db` switched the alarms off (the screen said "no alarms" while one was active). A damaged log database is
  set aside and a new one started; alarms are watched also when their history cannot be recorded.
- With the PLC away at the start, an alarm that was active was recorded "cleared" after 10 s and one true on the tag's initial value
  was "raised". Alarms on tags a PLC driver reads now wait for its first value.

## 0.4.0 - 2026-12-01

Deploying without SSH takes fewer steps: a runtime is confirmed on the device when it arrives, the designer stays the same designer
when it is unpacked again, and the first designer is accepted with one switch. The Deploy dialog shows only what a first deploy needs.

**Changed**

- Deploy without SSH, simpler: a runtime from a designer that was not allowed beforehand is no longer refused - the device shows it
  (who sent it, its size) and the operator presses Install or Reject; nothing of it runs before that. Runtime / Allow on System > Deploy
  stays for devices nobody stands at (no question). The designer's identity is kept per user of the PC (`%APPDATA%\hml_designer\keys`),
  so a designer unpacked again or a newer version need not be accepted again (the keys next to the program are taken over once).
  Switching on Receive projects on a device that has accepted no designer switches on Add a designer too.
- Designer, Deploy: the dialog shows the target's address and, for Direct, the two steps on the target's screen; what else can be done
  (send the runtime, remove the local settings ...) is under **Options**, how the target is reached (method, port, SSH user and key)
  under **Connection**. A section opens by itself when it is in use.

**Fixed**

- Designer, Deploy (Direct): ticking local settings took "This designer" / "The target" (the two fingerprints) out of the dialog.

## 0.3.1 - 2026-11-30

Deploying without SSH (Direct) is the default and can now also remove the settings made on the device. The Deploy dialog explains
how to send a runtime. Projects and devices of 0.3.0 work unchanged.

**Added**

- Deploy, Direct: **local settings** can be ticked as over SSH - the device removes its own `project.local.json` of the project with
  the install, and asks its operator first (unless "Ask before ..." is off). An older runtime ignores it; the designer says so.
- Designer, Deploy: **Direct** (no SSH) is the default method; the method is remembered for each project only.
- Designer, Deploy > send runtime: says which file to send (the `hml_runtime` of the release package for the target, of the same version),
  warns when it is a build of the source tree ("dev"), and for Direct gives the steps on the target (System > Deploy: scroll to the
  designers, tap this one, Runtime, Allow - the button is grey until a designer is chosen), also when the target refused. The target's
  refusal says the same; README (en / ja).

## 0.3.0 - 2026-11-30

Two bug hunts through the parts that were used little: drivers, the system settings, the designer's canvas and `--check`.
Drivers no longer send what was written while the connection was away - read **Changed**. The designer can now set the VNC
server, the mail of alarms, the system settings screens and more that needed project.json before.

**Changed**

- **Drivers** (bug hunt 2): a write made while the connection is away is no longer kept and sent when it comes back (Modbus, SLMP, FINS,
  S7, EtherNet/IP; a button press arrived 13 s late, old setpoints in order) - the log says so once, the value comes back from the device.
  A value that does not fit the register (u16 70000, s16 40000) is not written (it wrapped around). Modbus TCP is online only once the
  device answers, and reconnects with backoff (a device that took the connection and said nothing kept the status tag true). `poll_ms` is
  10 ms at least. A driver password is never put in a tag on the device page (any script or MQTT publish could read it). `--check`
  reports unknown driver types, ports, poll / timeout of 0, unit_id, a password in project.json, a non-bool status_tag, unknown Modbus
  row keys ("address"), unknown access / area values, writes to input registers, and a tag written by two drivers.
- Drivers (bug hunt 2, the rest): MQTT takes a single value only when the whole text is a decimal number ("42abc", "0x10", "3,14" and 12.7 for
  an int tag are refused) and backs off when a session breaks at once (a retained message too large was asked for every second). The OPC UA
  client shows the server's value again after a refused write. Modbus sends a write between the reads (it waited for the whole round). A
  driver without a host does not try to connect (the stop waited 10 s). The OPC UA server refuses NaN / inf and texts over 256 bytes, and
  takes 20 clients at most (on Windows the 62nd hung and kept new ones out).
- Tag names are letters, digits and `_`: no dot (a dot is for the runtime's `sys.` tags, and a script cannot write `tag.a.b`). The designer
  refuses one, `--check` reports one, the runtime still loads one with a warning.
- Data log: `max_rows` is for each group (a busy group pushed the history of a quiet one out). The data log and the alarm log note when
  the runtime starts and stops: a bar chart draws no bar for the time it was off (not 0) and does not put what came meanwhile on the next
  bar; the alarm statistics do not count the time it was off as active.

**Security**

- On Windows a deployed project could write over the device's own `project.local.json` (its users, PINs and
  remote settings) and its `logs/` / `pki/` with another case of letters or a dot / space at the end (`Project.Local.json`, `project.local.json.`);
  such names are refused or kept out, also 8.3 short names, and a project file may unpack to 1 GB / 20000 files at most. A user who may
  open the system settings could raise themselves above their level and change or remove users above it: refused. Each PIN lock in a row
  is twice as long (up to an hour). A VNC viewer that stopped reading held the runtime's stop and the restart after a deploy: cut after 5 s.

**Added**

- Runtime (bug hunt 2, on the Pi): the Network page's labels in Japanese, German and Chinese; Modbus warns about an unknown `status_tag`
  (the device page refuses one: a typed " gv" left the PLC lamp dark); system pages open at their top; the schedule rows of a small screen
  stay on one line; a rejected designer and a failed install are in the operation log; the tests build for ARM.
- Designer (bug hunt 2, the canvas): a new screen could take another screen's file (after a rename, or "MAIN" next to "main" on
  Windows) and one of them was lost on save; a small selected widget was resized instead of moved (its handles covered it); changing,
  removing, adding or moving an action was not undone; align / distribute / snap were off for widgets placed by align (centre ...);
  a widget clicked in from the palette landed outside a popup's box; a button's children were not drawn and a button bound only by a
  colour read "Label"; a locked widget could be resized and nudged; try values left out the template's tags; duplicates of widgets
  without x / y lay on the original; selecting a chart wrote "series": []; fonts were saved as text; in / out of a panel from the
  tree made the widget jump; a paste into a flex panel kept x / y.
- Designer: settings that could be set only in project.json: **System settings screens** (their language, the corner held to open them and
  how long), **Mail** (which alarms are mailed: events, severities, interval, subject, body; timeout, sending again, the queue),
  **Uploads** (certificate check, CA file, timeout, sending again, files kept; each upload is now a small form), a schedule's
  **catch_up**, and a chart's **no_points**.
- Designer: **Project > Remote display (VNC)** turns the VNC server on, with the port and view only (it could be set only in project.json).
- Designer: a user's level the list no longer has shows as such; driver / script summaries and the font hint in Japanese; the font problem
  opens the Project tab; a tag's type change converts its init. `--capabilities`: an action said once, the days of a schedule, no transfers
  or scripts that never run, no MQTT wildcard topics.
- `--check` (bug hunt) also finds: two conditions in one binding, formats with two conversions / %n / %c / a huge width, a popup larger than
  the display, `close` of a screen that is not a popup, a `set` value that does not fit the tag, an unknown `call` fn or data log group,
  out-of-range options of trends, bar charts, alarm lists / summaries and log views, alarms with an unknown or value-less condition,
  recipe values that are not items, twice, not numbers or outside the tag's range, a script interval under 10 ms, a screen_show of no screen,
  a script file outside the project, screen_saver mistakes, simulation items that cannot work, a past once-only schedule, an empty `do`,
  MQTT on 1883 with TLS on, missing glyphs in tables, and an `@ID` given through `template_args` that is not in `texts`.
- Runtime (bug hunt): `os.date` with a conversion C does not have (`%Q`) ended the whole runtime, and `--check` with it - now an error of
  the script; `os.date("!...")` / `"*t"`, `os.time{...}` and `os.difftime` as in Lua. A disabled panel was drawn dimmed with its widgets, yet
  they could be pressed - now they cannot. `scale` / `offset` apply to text bindings. A restart no longer clears and raises again an alarm
  that was active and acknowledged (it waits for the tag's first value, 10 s at most). A bar chart / long trend no longer freezes after a
  restart within a minute. `chart_type: "scatter"` draws dots. The simulation counter counts on from a reset. `--capabilities` names
  simulated values. A script cannot write what the runtime reports (`sys.screen`, `sys.alarm.*` ...) nor put a word, `nan` or `inf` into a
  number tag. A script file outside the project is not run. A schedule due in the second the runtime starts is no longer lost.
- Designer (bug hunt): the Recipes tab showed items written as { tag, label, unit } as "[object Object]" and would have overwritten them;
  a tag rename missed simulation items, bar charts, sim driver conditions and those recipe items; opening the Simulation pane added an empty
  "simulation" (the runtime then said SIMULATION); a screen rename missed popup / close and schedule actions, took a name in use and did not
  clean it; tags with a quoted comma did not import back; a word typed as an int init was saved as null; a leading apostrophe was lost in
  CSV; a table import dropped what a row has beyond its columns (an alarm's delay, an MQTT row's fields); renaming a data log group left
  its trends, bar charts, log views, calls and uploads behind; a thin panel and "%%" in a table looked wrong on the canvas; the toolbar went
  past a 1024 px window; resizing kept the theme font; the Project tab added an empty "touch"; deleting a text in use asked nothing.
- Runtime: an empty "simulation" (no items) is not "simulated values" (sys.sim.active stays 0).
- Runtime: a table, chart, trend, XY chart, bar chart, log view, alarm list or summary, or recipe table in a popup was never updated (it waited for "its screen" to be shown, and a popup is not one); they follow while the popup is open.
- Demo: AURORA MICROGRID grew an AUTO story (a day in 3 minutes, storm, night, the REPORT screen), touch details, three languages, rain and sound.
- Demo: `projects/microgrid` (AURORA MICROGRID) - turbines, power flowing as sparks, battery, grid frequency, NIGHT and STORM; written by `tools/gen_microgrid.py`.
- Designer: a small picture of each screen in the screen list; the row buttons show on the row pointed at, names are no longer cut by them.
- Designer: a screen map - the screens and the goto / popup buttons between them, screens nothing reaches, buttons to a missing screen.
- Designer: "Try values" - give the screen's tags values and the canvas follows (visible, colours, texts, numbers, bars, lamps, enabled); not saved.
  Colour bindings (`bg_color` / `text_color` / `border_color` with a `map`) are drawn with the initial values too.
- Designer: several selected widgets are edited at once - size, flags, access, style, and their settings when of one type (one undo).
- Designer: a grid (toolbar, 5 - 20 px, kept per PC) drawn on the canvas; moving, resizing and adding snap to it (Alt: not).
- Designer: X and Y, width and height share a line each in the properties (the style section is less far down).
- Designer: "Import / export …" on every table with rows - a driver's map, alarms, ... - to copy it into a spreadsheet or paste it from
  one (tabs or commas, columns named in any order); the tags it names that are missing can be made from `dtype`.
- Designer: a widget dropped onto a panel goes into it, dragged out of it goes back to the screen, where it is seen (the panel is
  lit while dragging; Alt: only move). Before, it only lay on top of the panel and stayed behind when the panel moved.
- Designer: a number field with something that is not a number (the browser calls it empty) cleared the value - a widget's X
  jumped to 0; it is left as it was, with a note. A negative width or height is not taken either.
- Designer: after "+ Add a tag" the new tag's name is selected, ready to be typed over; after "+ Add" a driver, its first field
  (the address of the device). The "+" of the screen tabs makes a new screen (it only opened one there was); the screens without a tab
  are in the list beside it.
- Designer: a double-click on a label, button or check box edits its text on the canvas (Enter keeps, Esc leaves, one undo step).
- Designer: the borders of the side panels can be dragged (kept on this PC, double-click = default); a fitted screen fits again when
  the room changes; in a narrow window the toolbar stays one row and the centre tabs fit.
- Designer: in a narrow window (a laptop) the side panels are narrower and the palette is one column, so the canvas keeps its room (at
  1024 px the demo was shown at 30 %, now 55 %); a click on a problem scrolls its widget into view.
- Designer: the on-screen keyboard is faint on the canvas and lets the mouse through, unless it is selected (on the device it shows only
  while text is typed; it hid half of a screen here); the alarm list and banner previews show the text of an `"@ID"`, not the ID.
- Designer: resize handles on all corners and sides, on a layer above the screen and the same size at any zoom (a panel's rounded,
  clipped edge cut the one handle there was mostly away); a widget from the palette goes into the middle of the view instead of the top
  left corner; Ctrl + / - / 0 zoom the canvas while a screen is edited; the edge of the screen is a solid line.
- Designer: the screen sits in the middle of the view, with room around it for what reaches outside; Ctrl + mouse wheel over the canvas
  zooms the canvas around the pointer (not the whole window); "Fit" includes what is outside.
- Designer: a widget that reaches outside the screen stays visible on the canvas, dimmed, and can be grabbed (it disappeared behind the
  edge before); the problem list names it, because the device cuts it off and lets the screen scroll.
- Designer: "Convert to a light theme…" / "to a dark theme…" (Project tab > Theme) - every colour written on the screens turned over in
  lightness with its hue kept, accents kept, dark text added to buttons whose background became light (#187).
- The names of the user levels can be `"@ID"` of `texts` and follow the language shown (`sys.user.level_name`, the login and Users screens).
- `recipes.messages`: the texts of `sys.recipe.status` in the project's language, or as `"@ID"` of `texts`. `--check` names an unknown key and
  an `"@ID"` that is not in `texts`, here and in the level names.

**Fixed**

- `--check` called a `goto` to a page of the system settings (`"__system"`, `"__system_driver_plc"`) an unknown screen; the test
  projects of 0.2.1 showed it. A driver's page is checked against the drivers of the project.

## 0.2.1 - 2026-11-29

The programs are the same as in 0.2.0. What comes with them changed: test projects for trying the drivers with a real PLC, and
smaller packages.

**Added**

- `docs/plc-testing.md` and `projects/plc_check/` (s7, enip, slmp, fins): how to try a driver with a real PLC safely - a test project per
  driver that only reads, except in a test area the tester creates - and an issue form to report it. Made with `tools/gen_plc_check.py`.
  The address of the PLC is set on the screen (button "Set the PLC address"); until then the project connects to nothing.

**Changed**

- The packages leave out the demo videos of the READMEs (7.8 MB): 0.2.0 was twice the size of 0.1.1 because of them.

## 0.2.0 - 2026-11-29

For China and North America: Simplified Chinese on the device, and a driver for EtherNet/IP (Rockwell Logix, Omron NJ / NX).
The alarm list gets an equipment column and the project's colours.

**Changed**

- `trend`: a legend that does not fit next to the buttons now goes on a row of its own, so the chart above it is about 30 px lower
  where that happens. `"legend": false` keeps the old height (and shows no legend).
- `alarm_list`: the columns line up from row to row (each is as wide as its widest cell), so the message column may start a little
  further right than before.

**Added**

- **Simplified Chinese** for the system settings screens, the login screen and the keyboard's keys (`"system_language": "zh"`, or a
  project whose language is `zh`). The translation has not been read by a native speaker yet.
- A font for Simplified Chinese comes with the designer (Noto Sans SC, the hanzi of GB 2312, 1.7 MB).
- `README.zh-CN.md`: an overview in Simplified Chinese (also in the packages), with the video in Chinese.
- `trend`: a name for each line in the legend (`"tags": [{ "tag": "p", "label": "Pressure" }]`), and `"legend": false`.
- Alarms (#130): `equipment` of an alarm and an `equipment` column in `alarm_list`; `colors` of `alarm_list` / `alarm_banner` (per severity,
  the text, the cleared and the history rows); `labels` `"severity.<name>"` translates the severity words. The columns of the list line up.
- Driver **`enip`** (EtherNet/IP, CIP explicit messages): tags of a Rockwell ControlLogix / CompactLogix or an Omron NJ / NX by
  name, as in Studio 5000 (`Tank_Level`, `Program:Main.Count`, `Line.Speed`, `Values[3]`, a bit `Flags.5`). The type is the PLC's:
  BOOL, SINT .. LINT, USINT .. ULINT, REAL, LREAL, the STRING of Logix (and, read only, the strings of Omron); many tags in one
  Multiple Service Packet, the route to the CPU (`"path": "1,0"`, or none), `write_ranges` by tag name, the Addresses page.
  **Tested against a fake PLC and against cpppo's simulator; not yet against a real controller.**
- `projects/bottling`: a screen an AI made from one request, with the picture and notes of every round (`renders/`), and the video of it
  at the top of the README.

**Fixed**

- `trend`: a legend that did not fit next to the buttons was cut off (at the documented smallest width of 400, even a short tag name). It goes on a
  row of its own now.
- `chart`: `min`, `max` and the values were drawn as whole numbers - 3.2 on a 0 to 6 axis was drawn at 3. Decimals are drawn as they are now.
- The tests on Linux: a write to a socket the other end had closed ended the test program (SIGPIPE). The runtime was not affected
  (it ignores SIGPIPE); its TCP link now also sends without it.

## 0.1.1 - 2026-11-28

For users in Europe: a driver for Siemens S7, German on the device, accented letters, and dates and numbers written the local way.
One fix that matters for safety (first item).

**Security**

- **FINS and SLMP: a `"write_ranges"` without a valid range let every write through.** `write_ranges` limits what the HMI may write
  to the PLC. With a list that named no valid range - a typing mistake in every entry, or an empty list - the log said "nothing can
  be written", and everything was written. Now such a list allows nothing, as it says. If you use `write_ranges`, run
  `hml_runtime <project.json> --check` and look at the log once: a project that relied on the mistake stops writing.

**Changed**

- See above: a project whose `write_ranges` has no valid entry no longer writes to the PLC.
- The "Apply" button in the head of the system screens is as wide as its word; "Refresh" on the USB page is a sign.

**Added**

- Driver **`s7`**: Siemens S7-300 / 400 / 1200 / 1500 over S7comm (ISO-on-TCP, port 102). Addresses as in TIA Portal
  (`DB1.DBW4`, `M0.0`, `IW2`, `QB0`; the German `E` / `A` too), bool / 8 / 16 / 32-bit integers / float / STRING, `write_ranges`,
  the Addresses page. S7-1200 / 1500 need "PUT/GET communication" permitted in the CPU.
  **Checked against a simulated PLC and against the Snap7 server, not yet against a real Siemens PLC.**
- **German** for the system settings screens, the login screen and the keys of the on-screen keyboard (`"system_language": "de"`, or
  a project whose language is `de`), with a font that has ä ö ü ß. The translation has not been read by a native speaker yet.
- The on-screen keyboard has a key "äé" for the letters with accents of Western Europe (ä ö ü ß é è ñ ç å ø …, capitals, €), when
  the font of the project has them.
- `"locale": { "date": "dmy" | "mdy", "decimal": "," }` in `project.json`: how dates and decimal numbers are written on the
  screen and typed (28.11.2026, 12,5). What is stored and exported keeps one form. In the designer: Project tab > "Dates and numbers".
- Every package of a release has an attestation of where it was built (`gh attestation verify <file> --repo bamchoh/tsukuraku`).
- The Windows programs carry their product name and version (Properties > Details).
- `CHANGELOG.md` and `docs/` (the quick start) are in the packages.

**Known limits**

- As 0.1.0: the programs are not signed; no driver for EtherNet/IP.
- With `locale`: the rollers of `datetime_input` stay in the order year, month, day; there is no 12-hour clock.
- The keyboard cannot type the letters of Central and Eastern Europe, Cyrillic or Greek.

## 0.1.0 - 2026-11-28

The first public version. Tsukuraku is work in progress (0.x): it works, and it still changes.

**What it is**

- **Designer** (Windows): screens, tags, drivers, scripts, logs, users, recipes and texts of a project; preview and run with the
  real runtime; a problem list; deploy to a device.
- **Runtime**: Windows, Linux x64 and Raspberry Pi (aarch64, framebuffer). The same project runs on all of them.
- **An AI makes the screens**: a project is text, the runtime checks it (`--check`) and draws it to a picture (`--render`), and the
  skill (`skills/hml-screens`, English) tells an assistant how. The designer's **AI** button hands it over.
- **Drivers**: Modbus TCP / RTU / ASCII, SLMP (Mitsubishi MELSEC), FINS (OMRON), OPC UA client and server, MQTT; a simulation.
- **Widgets**: labels, buttons, switches, sliders, meters, charts (trend, bar, XY), tables, alarm list and summary, recipe table,
  log view, date and time input, images, popups, templates, animations.
- **On the device**: alarms, data log, operation log, system log (SQLite, CSV export), recipes, schedules, sound, mail, log upload,
  data transfer between PLCs, Lua scripts, users with levels and PINs, several languages, a screen saver, remote view (VNC).
- **System settings on the device** (hold the top left corner): network, display, users, drivers, tags, addresses of a PLC,
  deploy, update from a USB memory. In English or Japanese, dark or light after the project.
- **Deploy**: over SSH, or directly over TLS with fingerprints on both sides and a question on the device's screen
  (also for a new runtime). `--capabilities` says what a project may do before it is run.
- **Fonts** for Japanese and for the languages of Europe come with the designer.

**Security**

Three problems were found in a review and fixed before this first release; no released version has them. They are published as
advisories for those who built from source before 2026-11-26 (commit 62296eb):

- The designer read and wrote files outside the project through paths in `screens` of a project made by somebody else.
- A project could open remote access (VNC) to the device on the network with a password known to its author.
- A Lua script could use up the memory of the device.

**Known limits**

- The programs are not signed: Windows warns when the designer is started for the first time.
- The system screens and the designer are in English and Japanese only.
- No drivers yet for Siemens S7 and EtherNet/IP.
