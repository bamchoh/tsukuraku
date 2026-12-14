**Changed**

- Each connection to a log (data log, alarms, operation log, system log) keeps a page cache of at most 512 KiB, not SQLite's
  2000 KiB. A Raspberry Pi with a data log every second grew about 0.9 MB a day as the cache filled bit by bit (#727).
