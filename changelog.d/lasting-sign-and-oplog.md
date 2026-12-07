**Fixed**

- The lasting "Not sent: jog (refused by the device)" sign of a held button's OFF that did not arrive went away when the
  same tag was refused again (jog pressed again while the PLC was away): the new sign took its place and expired after
  10 s while the PLC still held the ON. It also went when 16 other "Not sent" notices came. A lasting sign now stays until
  a write of the tag is sent: a later notice of the same tag is shown beside it, the limit of 16 drops the oldest notice
  that is not lasting, and the lasting ones are said first in the sign (never cut off by "...").
- The operation log merged a write that went out and a refusal of the same tag within a second into one row: "set 50"
  sent then "set 200" refused left only `sp 0 -> (not written: out of range)` - the 50 that reached the PLC was not in the
  audit; the other way round the refusal was hidden. Only rows of the same outcome are merged now (written with written,
  as a slider dragged; a refusal only with the same refusal).
