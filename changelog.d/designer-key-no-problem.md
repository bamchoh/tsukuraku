**Fixed**

- A widget the designer marks (locked, hidden, a group) was a problem: `unknown key "designer"`, in the designer's
  problems list and in `hml_runtime --check`. The runtime passes the key over, and it is no longer a problem.
