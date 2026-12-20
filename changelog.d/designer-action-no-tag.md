**Fixed**

- Designer: a "set", "toggle", "inc" or "dec" action with no tag in a widget's event (as "+ action" adds it) or in the
  scanner's "on_scan" showed no problem, while `hml_runtime --check` reported "on_click (set): no tag". The list of
  problems says it now, in the same words.
