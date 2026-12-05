**Fixed**

- **The HMI ended (stack overflow) on a screen with a `textarea` bound to a tag when the connection to the tag's PLC was
  away** - new in 0.9.0. A `textarea` with a `level` and a bind ended it for a user below the level, also in `--check`
  (0.8.0 too). Showing the tag in the field was taken for an entry, which was refused, which showed the tag again.
- Safety: a `textarea` bound to a number tag of a PLC wrote the text it showed back to the PLC, by itself: 1234.5678
  became 1234.57 (or what the `format` left of it), again at every read. Showing a value writes nothing now.
