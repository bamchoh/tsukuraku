**Fixed**

- OPC UA server: one Write request with many values took one pass of the screen's loop per value - 300 values 1.25 s,
  600 values 2.4 s and the client's session was dropped - and the other clients waited behind it. A pass that answered
  a client's write now goes on with the next value of the request as it comes (at most 10 ms per pass): 600 values are
  written in about 0.01 s, as in 0.11.0. A write that waits more than 1 s is still answered BadTimeout and never done
  later; the screen's loop still never waits for a client.
