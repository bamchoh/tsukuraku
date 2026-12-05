**Changed**

- Designer: unsaved work is kept in files now (`%APPDATA%/hml_designer/recovery`, Linux `~/.config/hml_designer/recovery`), not
  in the browser storage of the designer. A copy an older version left is still offered once. Nothing to do.
- Designer: a screen file that is empty, missing or not valid JSON no longer stops the project from opening (not valid JSON did)
  and is no longer taken for an empty screen without a word (an empty file was). It opens as an empty screen, the designer says
  so, and Save asks before it writes over that file. Put the file back from a backup and open the project again.
- Designer: Save does not rewrite a file whose content did not change, and keeps the line ends (CR LF) and the UTF-8 mark a
  file had. A project kept in Git no longer shows every screen as changed after one Save. While a Save runs, and after one that
  was stopped, the project folder has `<file>.hmlsave` files and `.hmlsave`: leave them, the designer completes or removes them.
- Designer: the type of a tag made with "Add tag" from the problem list follows its use: a tag that an action sets to
  true / false is made a bool (it was an int).

**Fixed**

- Designer: a screen written in place in `"screens"` of project.json - a form the README gives - was dropped by the next Save,
  without a word. It is a screen of the designer now, edited like the others and saved back in place; entries of `"screens"`
  that are neither a file nor a screen are kept too (#434 FR2).
- Designer: a crash, a kill or a power cut during Save could leave project.json or a screen file empty or cut. Every file the
  designer writes (project, screens, the project file `.hmlproj`, settings, the copy of unsaved work, records) is written
  beside the old one and takes its place in one step. The files of one Save are a set: a Save that was stopped is completed
  or dropped as a whole when the project is opened next, and the designer says which (#434 FR3).
- Designer: the copy of unsaved work was put off by every change, so somebody who worked without a pause of 1.5 s had none. It
  is written a second after a change and every 3 seconds while changes go on (#434 FR4).
- Designer: what is being typed was not in the copy of unsaved work - Lua code typed for minutes, or any field that takes its
  text when it is left. It is now, and comes back into its field when the copy is restored (#434 FR5).
- Designer: the question about unsaved work showed a date only. It names the project file and the project; a copy that was
  made on other files than the ones at that path (saved again since, another project there) is not put over them but can be
  opened as a new project; Esc on the question keeps the copy for the next time (it threw it away); a damaged copy is not
  put into the designer (#434 FR13, FR22).
- Designer: Save wrote over a file that another program had changed a moment before (the designer looked every 3 seconds
  only). It looks at the files when it saves, and asks (#434 FR13).
- Designer: a project opened in two designer windows: the second one says so (#434 FR22).
- Designer: a whole number of more than about 15 digits in a project file is read rounded and written rounded by a Save
  (9007199254740993 becomes ...992). That is as before, but the designer names these numbers when the project is opened
  (#434 FR22).
- Designer: a very large number typed into the division lines of a chart (`hdiv`, `vdiv`) made the designer stand still. The
  canvas draws at most 255, as the runtime does.
