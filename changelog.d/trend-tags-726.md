**Fixed**

- Designer: a trend line written as `{ "tag", "color", "label" }` showed as "[object Object]" in the `tags` field and was lost
  at the next save. `tags` is now a list (a tag, a colour and a name per line, up to 8); a line that is only a tag stays a
  plain name (#726).
- README: the chart's `update_mode` and `no_points`, the alarm list's `flood_event` / `flood_end_event` labels and a tag's
  `comment` are described (#726).
