**Added**

- For contributors: the comparison with the previous release (`tools/compare`) has scenarios of a FINS, S7 and
  EtherNet/IP PLC that stops answering for a while (`fins_noanswer`, `s7_noanswer`, `enip_noanswer`) and of one whose
  answers carry another request's number - SID, PDU reference, sender context (`fins_other_answer`, `s7_other_answer`,
  `enip_other_answer`), with an inc pressed before, during and after (#801). All are the same as 0.16.0.
