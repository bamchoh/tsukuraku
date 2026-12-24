**Fixed**

- Alarm list: `on_click` did nothing when a row, or the place under the rows, was tapped. It runs now (a `goto` to the alarm
  screen from a short list on the main screen). A tap that acknowledges an alarm, or brings back a shelved one, does only that.

**Added**

- `--check --usability`: an alarm list without the `severity` column is named when the alarms of the project have more than
  one severity - critical and warning differ by the colour of the row alone.
