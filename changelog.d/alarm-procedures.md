**Added**

- Alarms: a procedure per alarm - `"procedure": { "steps": [ { "text", "image" } ], "contact" }` - what the operator can do
  before calling maintenance. `alarm_list` and `alarm_banner` show a "Procedure" button on such alarms; it opens the steps one
  page at a time (text and picture, the contact on every page, Back / Next / Done; it fits 480x320). Opening and finishing are
  written to the operation log. Action `alarm.procedure`. `--check` finds missing pictures and texts. In the designer: the
  Procedure button of a row of the alarm table. The demo's "temperature high" alarm has one.
