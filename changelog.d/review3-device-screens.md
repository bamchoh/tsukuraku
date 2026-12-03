**Fixed**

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
