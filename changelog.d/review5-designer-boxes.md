**Changed**

- Designer: every box (a dialog, a question, a notice) keeps the keyboard. Tab goes round the box, Enter presses the
  highlighted button - never a red one, and not Deploy, Replace or Convert -, Esc is the box's own Cancel, and no shortcut
  (F1, Ctrl+S, Ctrl+Z, Ctrl+N, Ctrl+O, Ctrl+1..8, Delete, the arrows) acts behind it. A box that comes while another is
  open goes on top; the first one comes back when it is closed. Nothing to do; if you pressed Ctrl+S while a dialog was
  open, close the dialog first.
- Designer: "Load the files" (the project was changed outside) is a red button and no longer the highlighted one; Enter
  keeps the changes made in the designer. "Discard them" in "Restore the unsaved changes?" is red as well.
- Designer: a window whose project has no file yet, and a second window on a project, keep their unsaved work in a copy
  of their own. Such a copy is not offered by a "Restore?" question any more but in the list "Unsaved work that was left
  behind", shown at start when copies exist that no open designer works with. Open the one you want as a new project.
- Designer: a failed Save and a project that cannot be opened are said in a box that stays until it is closed (they were
  messages that disappeared after a few seconds).
- Designer: a project cannot be saved into the root of a drive (`Q:\project.json`): the designer asks for a folder with a
  name there. Use a folder.
- Designer: the screen tab of the start screen is marked with an arrow (it was a dot, like the mark for "not saved"); the
  Save button shows the dot while there are unsaved changes.
- Designer: the tag that "Add tag" makes for the text of a label is a text tag (it was an int), unless the format of the
  label asks for a number (`%d`, `%.1f`).

**Fixed**

- Designer: while a field that takes its text when it is left was being typed into (the Lua of an event, a tag's initial
  value, tag / list / long text fields), the close button closed the window without asking and the text was gone with its
  copy; Ctrl+O and Ctrl+N skipped the question, and Ctrl+S said "saved" but wrote the old value. Every command that reads
  the project - Save, Save As, Preview, Run, Deploy, What changed, New, Open, Open recent, the close button, the look at
  files changed outside - now takes the field first (#434 D-U1).
- Designer: a Save of several files of which one was held by another program for more than about two seconds (a virus
  scanner, an editor, a sync tool) was taken for "changed by another program" a moment later, and the highlighted answer
  "Load the files" threw the work away for good. The designer now knows that its own Save is half done: it says so in a
  box with "Try again", offers nothing to load, keeps the work and its copy, and the next Save writes the project as it
  is then (#434 D-U2).
- Designer: a key pressed at the box that is shown when a project is opened (F1 and Esc, or Tab and Enter) switched the
  copies of unsaved work off for the rest of the session. A Save question no longer takes the place of the Deploy dialog
  while the deploy goes on with nothing on the screen: the question is on top, and nothing is sent before it is answered
  (#434 D-U3, D-U7).
- Designer: Esc on "Restore?" for a copy left by 0.9.0 or older deleted the copy. "Discard the changes" (New, Open, Open
  recent) took effect before the next step: after Esc in "New project" or Cancel in the Open dialog the changes were still
  on the canvas, not marked, without a copy. They are discarded when the next project is open (#434 D-U4, D-U5).
- Designer: two windows without a saved project shared one copy of unsaved work, and the copy of a second window on a
  project was never offered again. Copies of projects that were moved, renamed or deleted could not be reached and were
  never removed (#434 D-U6, D-U10).
- Designer: saving to the root of a drive wrote the project into the folder the designer was started from. After a first
  Save that failed (a path too long, a folder that cannot be written) Save never asked for a place again (#434 D-U8).
- Designer: without the WebView2 runtime the designer ended at once without a word, and when WebView2 did not answer it
  stayed for ever with a window nobody could see. It says what is missing and what to do in a message box (Japanese or
  English) and ends with exit code 1. Started with a project that cannot be opened, it says so in a box that stays and
  shows an empty project (a click on the palette threw an error) (#434 D-U9).
- Designer: images of a project in a folder with `#` in its name were not drawn. When the page was busy for more than
  1.5 seconds the close button closed without asking; the designer asks now. The reason of a failed Save is given in
  Japanese when the designer is, and a path that is too long is called that. After Save, Undo, Redo the "not saved" mark
  stayed. A copy of unsaved work that cannot be written is said (#434, low findings).
