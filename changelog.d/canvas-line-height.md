**Fixed**

- Designer: with a font file in the project the canvas gave a line of text less height than the device (1.2 x its size; the
  Japanese font that comes with the designer has 1.45 x). Large numbers stood lower on the canvas than on the device - 104 px
  about 11 px - and could look cut by their panel. The canvas takes the height from the font file now. Projects and what
  the device shows do not change.
