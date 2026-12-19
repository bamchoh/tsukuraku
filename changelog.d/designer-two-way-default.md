**Fixed**

- Designer: a bind's "two way" box showed off on a slider, which writes its tag by default, and unticking it could not
  stop the writing. It shows what the runtime does now, stores false when unticked, and is shown only where the widget
  can write (not on a bar, a lamp or a display).
