# Trying Tsukuraku with a real PLC

Tsukuraku's drivers are tested against fake PLCs in the tests and against simulators made by other people. **What they have not
seen is a real controller**, and that is where you can help. Twenty minutes with a PLC on your desk tells us more than any simulator.

| Driver | Controllers | Checked so far |
| --- | --- | --- |
| `s7` | Siemens S7-1200, S7-1500, S7-300 / 400 | fake PLC, Snap7 server |
| `enip` | Rockwell ControlLogix, CompactLogix, Micro800; Omron NJ / NX | fake PLC, cpppo |
| `slmp` | Mitsubishi MELSEC iQ-R, iQ-F, Q, L (SLMP / MC protocol, binary, TCP) | fake PLC, Karakuri |
| `fins` | Omron CS / CJ / CP / NJ / NX (FINS/TCP) | fake PLC, Karakuri |

Reports from any of these help, also "it connected and read the values, nothing else to say".

## Safety first

- **Use a PLC that is not running a machine**: one on a test bench, a training kit, or a CPU with its outputs disconnected.
- The test projects only read, except in **one test area that you create** (a DB, a few tags, a range of registers - see below).
  Their `write_ranges` allow nothing else. Writing happens only when you type a value on the screen.
- The System > Addresses page (see step 4) can write any address that `write_ranges` allows - that is the same test area.
- Nothing is sent anywhere but to the PLC you name. Tsukuraku has no telemetry.

## What you need

- A Windows PC on the same network as the PLC.
- The newest release: <https://github.com/bamchoh/tsukuraku/releases> (`tsukuraku-<version>-windows-x64.zip`). Unpack it.
- The test projects: `examples/plc_check/` in the release, or `projects/plc_check/` of this repository.

## Steps

1. **Prepare the PLC** - the test area for your driver:

   | Driver | In the PLC |
   | --- | --- |
   | `s7` | S7-1200 / 1500: in the CPU's protection settings, permit **PUT/GET communication**. Make **DB100** with "Optimized block access" **off**, holding at least: INT at 0, DINT at 2, REAL at 6, BOOL at 10.0, STRING[20] at 12. S7-300 / 400: set `"slot": 2` (or your CPU's slot). |
   | `enip` | Controller tags with **External Access Read/Write**: `HMI_Test_Bool` (BOOL), `HMI_Test_Sint` (SINT), `HMI_Test_Int` (INT), `HMI_Test_Dint` (DINT), `HMI_Test_Real` (REAL), `HMI_Test_Arr` (DINT[10]), `HMI_Test_String` (STRING). Omron NJ / NX: the same names as global variables published to the network. CompactLogix 5380 / 5480, Micro800, NJ / NX: set `"path": "none"`. |
   | `slmp` | Open an SLMP port (binary, TCP) in the CPU or the Ethernet module and allow writing during RUN. Test area: **D9000-D9019, M9000-M9015** (change them in `write_ranges` and the map if they are used). |
   | `fins` | FINS/TCP on port 9600. Test area: **D9000-D9019, W500-W501**. |

2. **Run it** (in the unpacked release folder):

   ```
   hml_runtime.exe examples\plc_check\<driver>\project.json
   ```

   A window opens. It connects to nothing yet: the address of the PLC is empty.

3. **Set the address**: press **Set the PLC address** at the top. Type the PLC's IP address in `host` (and `port`, `rack` / `slot`,
   `path` if your PLC needs them), then **Apply**. The driver connects at once; the setting is kept for the next start
   (in `project.local.json` beside the project). Go back with the arrow at the top left.

   The lamp at the top right says whether the PLC answers. The rows show the values; the test rows can be written
   by tapping them. Change a value in the PLC and watch it change on the screen; type one on the screen and watch it in the PLC.

4. **Other addresses**: hold the top left corner of the window for 3 seconds, then System > **Addresses**. Type any address
   (`DB1.DBW4`, `Line.Speed`, `D100`, `CIO10` ...) to read it. Try a few that matter to you: a structure member, an array element,
   a long string, an address that does not exist.

5. **Copy what the console printed** (the window you started it from): connection messages and errors are there (with `"system_log"` in project.json they are also kept in
   `logs/system.db`).

## Reporting

Open an issue with the form **"Test with a real PLC"**: <https://github.com/bamchoh/tsukuraku/issues/new/choose>.
English, German, Chinese or Japanese are all fine. Please include:

- the controller (model, firmware) and how it is connected (the CPU's own port, an Ethernet module, a route),
- the Tsukuraku version (`hml_runtime.exe --version`),
- what worked and what did not: connecting, reading each type, writing each type, the Addresses page,
- the console output, especially any line with `ERROR` or `WARN`.

If something is wrong, a screenshot of the PLC's value next to Tsukuraku's helps a lot. Please do not post IP addresses,
passwords or project files you are not allowed to share.

Thank you.
