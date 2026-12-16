**Added**

- For contributors: fuzz targets for what the devices answer (`tests/fuzz`: Modbus RTU / ASCII, FINS, SLMP, S7,
  EtherNet/IP), libFuzzer with AddressSanitizer and UndefinedBehaviorSanitizer: built with `-DHML_FUZZ=ON` (clang), run
  every night by the workflow "Fuzz". Every build runs each target over its seeds and the inputs that once broke it
  (`hml_tests`) (#798).
