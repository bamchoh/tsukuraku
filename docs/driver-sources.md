# What the drivers are built on

Every communication driver of Tsukuraku is its own code (or, for OPC UA, the open62541 library). This page records the
public documents that describe what each driver does, and what it was checked against. No material under a non-disclosure
agreement and no material available only to members of an organisation (such as the ODVA specifications of EtherNet/IP and
CIP) was used.

Tsukuraku is not affiliated with, endorsed by or certified by any of the organisations named here, and no driver has passed a
conformance test. The drivers are *compatible with* the devices and protocols, they do not claim conformance. See
"Trademarks" in the README.

| Driver | Protocol | Public documents that describe it | Checked against |
| --- | --- | --- | --- |
| `modbus_tcp`, `modbus_rtu`, `modbus_ascii` | Modbus | Modbus Application Protocol Specification V1.1b3, Modbus Messaging on TCP/IP Implementation Guide V1.0b, Modbus over Serial Line V1.02 (Modbus Organization, free download) | the unit tests' Modbus server; the Karakuri PLC simulator |
| `slmp` | MELSEC communication protocol (MC protocol), 3E / 4E binary frames | Mitsubishi Electric: MELSEC Communication Protocol Reference Manual (SH-080008), SLMP Reference Manual (SH-080956) - free download | the unit tests' SLMP server; Karakuri |
| `fins` | FINS/TCP | OMRON: Communications Commands Reference Manual (W342), Ethernet Units Operation Manual Construction of Applications (W421) - free download | the unit tests' FINS server; Karakuri |
| `s7` | S7 communication with PUT/GET over ISO-on-TCP | RFC 1006 (ISO transport over TCP), ISO 8073 (COTP); the S7 messages as described by the public open-source implementations (Snap7, Apache PLC4X) and the Wireshark dissector. Only the classic PUT/GET services; nothing of S7CommPlus, its integrity check or any protection | the unit tests' S7 server; the Snap7 server (README) |
| `enip` | EtherNet/IP, CIP explicit messages (unconnected) to read and write tags by name | Rockwell Automation: Logix 5000 Controllers Data Access (1756-PM020); OMRON: NJ/NX-series CPU Unit Built-in EtherNet/IP Port User's Manual (W506); the public open-source implementations (pycomm3, libplctag, cpppo) and the Wireshark dissector. Nothing of CIP Safety or CIP Security | the unit tests' server; cpppo (README) |
| `mqtt` | MQTT 3.1.1 | OASIS MQTT Version 3.1.1 (ISO/IEC 20922) | the unit tests' broker; Mosquitto (README) |
| `opcua_client`, `opcua_server` | OPC UA | the open62541 library (MPL-2.0), which implements the OPC UA specifications (IEC 62541) | open62541 in the unit tests |
| remote display (`remote`) | RFB 3.3 / 3.7 / 3.8 | RFC 6143 (The Remote Framebuffer Protocol) | the unit tests' viewer; common viewers |

When a driver is changed or a new one is added, write here what it is built on.
