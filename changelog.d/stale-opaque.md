**Fixed**

- Values of a device that is away: a greyed widget was translucent, so a widget placed under it showed through - a "HIGH"
  lamp shown over a "NORMAL" one read as both while the PLC was away. A greyed widget with a background or a picture is
  as solid as before now, its colours go towards grey; a text or lines alone are drawn faint as well.
- Styles: `bg_opa`, `opa` and the other opacities above 100 (255 written for "solid") wrapped around and gave a
  translucent widget. They are limited to 0 - 100 now.
