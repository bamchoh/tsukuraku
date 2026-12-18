**Fixed**

- Designer: letters typed, pasted or put in by an input method into a number field (x, y, a tag's minimum ...) emptied
  the field without a word, and the empty field was taken as "cleared": a widget jumped to x 0. Such text is not let in
  now ("Not a number: left as it was"); full-width digits of a Japanese input method are taken as the number.
