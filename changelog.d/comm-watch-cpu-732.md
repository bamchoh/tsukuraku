**Changed**

- Less CPU with many tags (#732): the look at which tags a device gives no value for, twice a second, skips the tags that
  were read and not refused first - with 100 000 tags 1.3 ms a look instead of 10.4 ms on a PC.
