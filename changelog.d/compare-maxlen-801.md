**Added**

- For contributors: the fake SLMP, FINS and S7 devices of the comparison with the previous release (`tools/compare`)
  refuse a read longer than a PLC takes (SLMP more than 960 words: end code C051; FINS more than 999 words: 1104; S7 an
  answer longer than the PDU length: header error 8500), and scenarios `slmp_maxlen`, `fins_maxlen`, `s7_maxlen` read
  exactly the most one request may carry and one word more (#801). All are the same as 0.16.0.
