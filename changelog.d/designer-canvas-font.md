**Fixed**

- Designer: the canvas drew texts in another font than the device (Montserrat was named but not there, so Windows put
  Segoe UI in its place): texts were 14-27 % narrower, and what was lined up by the mouse overlapped or was cut on the
  device. The canvas draws with Montserrat now (it comes with the designer), or with the project's font file when the
  project has one, as the device does.
