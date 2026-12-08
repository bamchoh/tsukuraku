**Fixed**

- The runtime never closed a font file it had read (`font.file`, #483): the fonts of a file read before stayed in memory
  with their file open. On Windows such a file could not be deleted or replaced, and on a device the font file of the
  project before a deploy stayed open in the restarted runtime (a restart executes the program again and the file was
  never closed). Now the fonts of a file read before are freed, and the file closed, as soon as nothing uses them any
  more - when the screens that used them are deleted and the theme has the new font - and every font file is closed
  when the runtime ends.
