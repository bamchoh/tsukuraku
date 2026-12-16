**Added**

- For contributors: a fuzz target for a project's Lua code (`fuzz_lua`: compiled and run in the runtime's sandbox, with
  its time limit), in the nightly workflow "Fuzz" and, over its seeds (the Lua code of `projects/`), in every build (#798).
