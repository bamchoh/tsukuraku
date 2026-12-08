**Fixed**

- For contributors: a test that wrote an operation log ("a scanned code is in no log") failed now and then with rows
  from an earlier run (7 instead of 5): its folder in %TEMP% was named after the time since the program started, which
  is the same in different runs, and it was not removed. Every test now takes its scratch folder from one helper
  (`tests/temp_dir.hpp`: process id, a counter and a random part in the name; removed with everything in it at the end
  of the test), also the tests that used fixed names, `rand()` or the address of an object (#483).
