**Added**

- Designer: "From a PLC file …" also reads PLCopen XML (CODESYS and others) into an OPC UA client: global variable lists and
  program variables, struct members, enums and array elements; the node id is made from a pattern
  (`ns=4;s=|var|<device>.Application.{path}`). `tools/karakuri_check.py plc-import-opcua` reads and writes them over OPC UA.
