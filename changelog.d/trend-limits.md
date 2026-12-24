**Added**

- Trend: `limits` draws dashed lines across the chart, for an upper and a lower limit: `"limits": [{ "value": 8, "label": "High" }]`.
  They keep their place when the size or the scale of the trend changes, and the automatic scale has room for them.

**Fixed**

- Keyboard: in a low popup, with a `keyboard` placed a few px from its bottom, the band with the value being typed and its
  range opened below the keys and was cut off. The keys move down now and the band is whole.
- Designer: renaming a text id did not reach the names (`label`) of the lines of a trend.
