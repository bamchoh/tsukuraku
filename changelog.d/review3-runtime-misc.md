**Changed**

- Alarm flood: the alarm management numbers (the "in a flood" share of `alarm_summary`) count a 10-minute stretch with
  `flood_count` alarms or more, as the runtime does (they counted only more than `flood_count`). README and the designer's
  hint say the same now.
- `--capabilities` counts only the values a driver really writes: Modbus input registers and discrete inputs and SLMP bits
  of a word are not "can write" any more. The fingerprint of such a project changes once, so a device asks once again.

**Added**

- The runtime window remembers where it was moved to (project.local.json `"window": { "x", "y" }`) and opens there again,
  on a display that is there. Full screen goes to the display the window is on: move the window to the other monitor and
  press F11 (kept as well).

**Fixed**

- A project larger than the screen opened with `--window` had its title bar off the screen: the window is made smaller
  (proportions kept) to fit the free area of the display.
- Windows: a double click on hml_runtime.exe left a black console beside the HMI, and with no project the explanation
  vanished at once. Started alone, the runtime lets the console go and says what stops the start in a message box
  (in the language of Windows). From a terminal, a script or the designer nothing changes.
- "a frame takes 25 ms to draw" appeared at every start on a still screen: the first frames are not measured and the
  warning needs frames that keep coming slow.
- With `"alarms": { "enabled": false }` the log said "not recorded" and then "recording to alarm.db"; it says one thing now.
- The OPC UA client certificate is named Tsukuraku (it was HML); README says Objects/Tsukuraku.
