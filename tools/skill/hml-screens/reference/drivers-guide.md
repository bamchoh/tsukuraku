# Connecting to equipment (driver settings)

The steps for writing the connection to a PLC or a broker in `drivers` of `project.json`. The list of keys is `drivers.md` (generated from the designer's definitions).
Do this **only when asked**. A wrong address means writing to the wrong place in the real machine. For a demo that only moves values, use
`simulation` (`project-features.md`), not a driver.

## Rules

- **Do not guess**: take the destination (IP address, port, model, station number / unit number, broker, endpoint) and the addresses from the request or from the
  address table the user handed over (CSV, spreadsheet, the PLC's label list). If there is none, do not make them up; ask. Do not write "probably D100".
- **Start read-only**: newly made rows are `"access": "ro"`. Rows that write (setpoints, run commands) are `rw` only for those the user approved for writing
  (`wo` for those that are not read back, such as a command that is ON only while pressed). For Modbus (`"holding:100-199"`, `"coil:0-15"`), SLMP, FINS, S7 and EtherNet/IP, put only the ranges that may be written into `write_ranges`
  (`["D100-D199", "M0-M15"]`; S7: bytes, `["DB1.DBB0-DB1.DBB19", "MB10-MB11"]`; EtherNet/IP: the tag names of the rows that write, `["Setpoint", "HMI_Start"]`).
  Do not write the system areas (SM / SD, A of FINS, the inputs I of S7) (do not add `allow_system_write`).
  `access` is `ro`, `rw` or `wo`, in small letters: another value (`r0`, `read`) is a `--check` problem, and the row is read only.
- **Users**: a project with a PLC driver and no `users` lets anybody who holds the corner of the screen for 3 s open the system settings
  (the driver's settings, Deploy ...): `--check` advises it. Do not add `users` unasked - say it in the report.
- **Do not write passwords or keys**: up to the user name may be written. The password is entered on the device's System screen (`--check` tells you).
  Leave encryption at the default (MQTT is `tls: true`, `verify: true`; OPC UA is `security: "sign_encrypt"`). Turn encryption off only when asked, and write it in the report.
- **In existing `drivers`, change only what was asked** (do not reorder, delete or rename other rows).
- **Do not try the connection**: the AI does not connect to the real machine (running the runtime without `--check` makes the drivers connect to the real machine).
  The user confirms the connection. Write in the report what you want checked.

## Steps

1. **Read the address table**. 1 row = 1 value (name, address, data type, unit, read / write). If there is a column you do not understand, ask.
2. **Make the tags** (`tags` in `project.json`). Names are lower-case letters and `_` (made from the names in the table. If there is an existing tag, use it). Types:

   | Data type in the table | `type` of the tag | `dtype` of the row |
   | --- | --- | --- |
   | Bit (X, Y, M, coil, contact) | `bool` | none (a bit device / `coil` / `discrete`) |
   | 16-bit integer (signed / unsigned) | `int` | `int16` / `uint16` (for Modbus, `s16` / `u16` also work) |
   | 32-bit integer | `int` | `int32` / `uint32` (uses 2 words) |
   | Real (32-bit floating point) | `float` | `float` (uses 2 words) |
   | Integer with a decimal point (in units of 0.1 °C and the like) | `float` | `int16` + `"scale": 0.1` |
   | String | `string` | `string` + `"length"` (number of characters) |

   **S7 is different**: the address says the size (`DBX` / `M0.0` a bit, `DBB` a byte, `DBW` a word, `DBD` a double word) and `dtype` only how it is read:
   Bool → no `dtype`; Byte / USInt → `DBB` (`uint8`, the default) and SInt → `DBB` + `int8`; Int → `DBW` (`int16`, the default) and Word / UInt → `DBW` + `uint16`;
   DInt → `DBD` (`int32`, the default), DWord / UDInt → `DBD` + `uint32`, Real → `DBD` + `float`; String[n] → `DBB` + `string` + `"length": n`.
   A `dtype` that does not fit the size of the address is a mistake (`--check` tells you). LReal, LInt, Time, Date_And_Time, WString and arrays cannot be read: ask.

   **EtherNet/IP (`enip`) is different too**: the PLC tells the type of every value, so `dtype` is not needed. Make the tag of the type the table says: BOOL → `bool`;
   SINT / INT / DINT / LINT and USINT / UINT / UDINT / ULINT → `int`; REAL / LREAL → `float`; STRING → `string`. Give `dtype` only to a `"wo"` row (`"dtype": "bool"`,
   `"dint"` ...): without it the driver reads the tag once before writing it. A whole structure (UDT) is not read: one row per member (`Motor.Speed`).

   Give the tags of values that are written `min` / `max` (writes from the screen are clamped to the range).
   **When using an existing tag**: match the type to the address (if it is an int tag on a real address, change it to float and report it. `--check` tells you).
   If the range in the table and the tag's `min` / `max` differ, take the narrower one and ask which is right.
3. **Add one driver** (`type` and keys from `drivers.md`). `map` has 1 row per tag. **One tag, one device**: a tag is in one row of one driver's
   table only - not read from two PLCs, not read from one PLC and written to another, not both an MQTT `subscribe` and a PLC row, not in two rows
   (`--check` problems; switched-off drivers count too). An MQTT `publish` of a PLC tag is fine. To pass a value from one device to another, make a
   tag for each and copy it with `transfers` (project-features.md) or a script. Make a bool tag (such as `plc_online`:
   true while connected and read on that connection) and put it in `status_tag`.
   **A driver's `"name"` is its ID**: write one on every driver you add (`"line1"`, `"press"`; the designer gives a new one its type, a second of the type
   `<type>2`). Two drivers of one name - two of a type without `"name"` - are a `--check` problem, and on a device the second is not started. Its tags, its "No connection" alarm
   (`sys.comm.lost.<name>`) and its settings on the device go by that name. A driver without `"name"` is called by its type. An old project (0.11.0) with two of one name: save it in the designer - it writes the names 0.11.0 ran them under (`modbus_tcp`, `modbus_tcp#2`), so the settings on the device and `sys.comm.lost.modbus_tcp#2` stay with the same driver; do not rename them by hand.
4. **Tell when communication is lost**: in `alarms`, `{ "name": "plc_comm", "tag": "plc_online", "condition": "false", "severity": "critical", "message": "PLC communication lost" }`.
   **If there is already a communication-fault tag and alarm, use them** (do not add a new alarm. If the tag is the other way round, use a script: `tag.plc_comm_error = not tag.plc_online`).
   Show the communication status in the header (the template). Having been asked for the connection is a reason that allows adding this indication to the template (write it in the report).
5. **Take out the made-up values used until now** (`--check` finds them):
   - `simulation` items that move tags read from the PLC: **delete** them (even if stopped with `when`, `follow` keeps writing `idle` while stopped).
     Items for values that do not come from the PLC may stay (meanwhile `sys.sim.active` stays 1: the SIMULATION indication is correct). If every value comes from the PLC,
     delete the whole `simulation`.
   - If a script puts values into tags that are only read from the PLC, delete those lines (calculation of totals, made-up status). Calculate status (line status and the like)
     from the PLC's bits if there are any.
   - Places on a screen that show "planned addresses" and the like (an I/O monitor): fix them to match the address table (write the rows you deleted in the report).
6. **`--check`**: it finds how addresses are written (the driver itself reads them: `runtime: slmp: tag 'x': "Q5": unknown device ...`), 2 rows with the same tag or the same address, a tag in the tables of two drivers,
   a mismatch between the tag's type and the address (string and number, real and int, bit and number), the range of Modbus numbers, and simulation or
   scripts that move values read from the PLC. Fix until `no problems`.
7. **Report**: the list of tags and rows added (tag, address, `dtype`, `ro` / `rw`), the rows where writing was allowed and `write_ranges`, what you want to ask,
   what the user is to check (the connection, comparing the values of a few rows with the PLC's display, trying the writing rows one at a time).

## Commands only while pressed (run, reset)

Write true on the button's `on_press` and false on `on_release` (`"access": "wo"`, or `rw` if the PLC reads it back). `on_release` comes even when the finger slides outside and is then lifted
(it does not forget to stop). For an operation with a confirmation popup, put these two on the popup's "Execute" button.
Have the PLC side act on the rising edge (say so in the report).

For a command that must be ON for as long as the button is held (jog, inching), the runtime writes the OFF of `on_release` also
when the button is disabled, hidden, its screen left or its popup closed while it is held, when the screens are reloaded and
when the runtime stops - while the PLC is connected. When the connection is down at the release (or lost by a timeout), the
OFF is NOT kept: the screen shows "Not sent: <tag> (no connection)", and it is not sent when the connection is back - a
reconnect is like a start (nothing is written, and the values are greyed, until the driver has read its whole map again on the
new connection), what is read from the PLC is the truth, and the HMI never sends anything by itself later. When the
PLC refuses the OFF (busy, an error code) or does not answer, the screen shows "Not sent: <tag> (refused by the device)"; it is
not asked again - the operator decides and presses again. Whatever kept an OFF from the PLC (also "connected, not read yet"),
its "Not sent" sign stays until the tag is sent, or read from the PLC at the OFF value (a read never sends anything), or no
button / map row writes the tag any more after F5 / Driver Apply. So the HMI alone cannot make sure a
jog stops: the real protection is a communication watchdog in the PLC - **add a heartbeat whenever you make a jog button** and
say in the report what the PLC has to do with it (`--check` advises it). It is a setting of the PLC driver, not a script:

```json
{ "type": "modbus_tcp", "host": "192.168.0.10", "heartbeat_tag": "hmi_beat", "heartbeat_ms": 1000, "write_ranges": ["holding:90-90", "coil:0-15"],
  "map": [ { "tag": "hmi_beat", "area": "holding", "addr": 90, "access": "wo" }, { "tag": "jog_fwd", "area": "coil", "addr": 3 } ] }
```

`hmi_beat` is an `int` tag (not bool, not string) mapped in THAT driver's `map` to a word that is written (`rw` or `wo`, inside
`write_ranges` - a word, not a bit). The HMI's main loop counts it 0, 1, 2 ... 32767 (or the tag's `max`), then 0, every
`heartbeat_ms` (default 1000, 100 .. 60000), only while the PLC is connected and was read once; a frozen screen stops it. Every
PLC driver has it (Modbus TCP / RTU / ASCII, SLMP, FINS, S7, EtherNet/IP, OPC UA client); MQTT and the OPC UA server do not.
Tell the PLC side: when the word has not changed for N x `heartbeat_ms` (N = 3 or more), reset every jog / momentary bit of
the HMI and stop the axis (README "Heartbeat" has the ladder).

When the PLC has a bit that says its jog is active (a running output, a "jog active" flag - ask, or name it in the report),
put it on the jog button as `"held_feedback": "jog_active"` (a tag of its own, read from the PLC: not the tag the button
writes). When nobody holds the button and that tag stays ON for 2 s, the alarm `held.jog_active` ("jog_active is ON while
nobody holds the button", critical) is raised; it clears when the tag goes OFF. Several buttons for one jog name the same tag
(one alarm; "nobody holds" = none of them). `{ "tag": "jog_active", "after_ms": 3000 }` sets the delay, `"enabled": false`
switches it off and keeps the tag. It needs an `alarms` section (`"alarms": { "items": [] }` is enough) - and it does not
replace the heartbeat: it tells the operator, the PLC's watchdog stops the machine.

Other rules of writing that a screen design depends on:

- **A PLC tag shows only what was read from the PLC.** A write of a tag the PLC reads (a `ro` / `rw` row, a node of the OPC UA
  client) goes to the PLC and the tag changes at the next read - for a button, a widget, a script, a recipe, a transfer,
  System > Tags, `--set`, MQTT and the OPC UA server alike. A widget the person moved shows the tag again after the read (or at
  once when the write is refused / not answered): a value the PLC refused or kept does not stay on the screen. Alarms, the data
  log and scripts see read values only. A `"wo"` row (the PLC does not read it back) and a tag of the HMI show what was written.
- **`inc` / `dec` / `toggle` of a PLC tag read the PLC first** (#531): each press is one request in the driver's queue, in the
  order pressed among the `set`s - the driver reads the address, computes (at the tag's `min` / `max`) and writes. Three quick
  presses count three; `set 100` then `inc` gives 101. A refused read or write: that press is not written (the badge says
  so). A timeout: the connection is made again and the presses that waited are dropped, never sent later. A unit that did not
  answer its latest read (a serial line, a gateway): the press is refused at once ("no answer"), nothing is sent, until the
  unit answers a read again. They need a tag the
  PLC reads AND writes: on a `"wo"` row or an MQTT `subscribe` tag they are refused and `--check` reports it - use `set` there.
  A tag of the HMI counts from what it holds. Only the order of this panel's presses is promised: when several panels or the
  PLC program change the same counter, count in the PLC (the HMI sets a bit, the PLC adds 1).
- A button's `set` / `toggle` / `inc` / `dec` for a tag whose driver is not connected is refused (the tag keeps its value, the
  screen says "Not sent: <tag> (no connection)"). Do not build logic that expects the tag to change without the PLC.
- A held "+" (`inc` on `on_long_press_repeat`) sends the next `inc` / `dec` / `toggle` of a PLC tag only when the one before
  is done (read and written): on a slow device it stops at about the value shown at the release. Separate presses all count.
- A `set` is sent also when the tag holds that value already: a "START" button that sets 1 works every time, also when the PLC
  program clears the bit by itself.
- Nothing is written before the device was read for the first time: a `startup` script (or `--set`) cannot preset a PLC value - the tag keeps
  its value and the log says so. A script's write to a PLC tag while the PLC is away is not made either (the tag stays, "Not sent" on the screen).

## Strings

`"dtype": "string"` of SLMP / FINS / S7 is 1 byte per character (ASCII. 2 characters in 1 word: for SLMP the low byte comes first, for FINS the high byte comes first); `length` is the number of characters. Japanese (Shift-JIS and the like) cannot be read.
Even if the table says "16 characters", ask if they are full-width.
S7: the address is where the STRING starts (`DB1.DBB20`; in TIA Portal the offset `20.0`), and `length` is the declared length (`String[16]` → 16; `String` alone → 254).
The string takes `length` + 2 bytes (the two length bytes come first). WString and Array of Char are not read.
EtherNet/IP: a STRING of Logix (up to 82 characters) is read and written without `length`; the strings of Omron NJ / NX are read only. Other string types (STRING_20 and the like) are not read: ask.

## An export of the PLC program (L5X, TIA Portal, GX Works)

When the user has the PLC program, the designer reads its export: Tags > "From a PLC file …" (an L5X of Studio 5000 -> `enip`; a
TIA Portal PLC tag table, XML or the table as text -> `s7`; GX Works global labels or device comments, CSV -> `slmp`; PLCopen XML of CODESYS -> `opcua_client`, node ids from a pattern
`ns=4;s=|var|<device>.Application.{path}`). It makes the
tags and the map rows of the tags the user ticks, read only by default. Point the user there for a long list instead of writing
hundreds of rows by hand; then add only what the screens need (write rows, `write_ranges`, scale). If you are given such a file
yourself, read the same things from it: L5X `<Tag Name DataType Dimensions ExternalAccess>` (program tags are
`Program:<name>.<tag>`), TIA `<SW.Tags.PlcTag>` with `LogicalAddress` (`%MW10` -> `MW10`), GX Works `Assign (Device/Label)`, PLCopen `<globalVars name><variable name><type>`.

## How to write addresses

- **Modbus** (`modbus_tcp` / `modbus_rtu` / `modbus_ascii`): `area` and `addr` (a number counted from 0). If the table has 5-digit / 6-digit numbers,
  40001 → 0 of `holding`, 30001 → 0 of `input`, 10001 → 0 of `discrete`, 00001 → 0 of `coil`. `coil` / `discrete` are bool tags.
  32 bits uses two in a row (`addr` and `addr + 1`). If the word order is reversed: `"swap_words": true` in the row; when the whole device is so,
  `"default_swap_words": true` among the settings of the driver (every row without its own `swap_words` then). SLMP and FINS take it the same way.
  Never write `"swap_words"` among the settings of the driver: it is not used (and never was) - `--check` names it as advice. In a
  project that has it, take it out (that changes nothing); do not turn it into `default_swap_words` unless the user says the 32-bit values have been wrong.
  `unit_id`: 0 .. 255 for `modbus_tcp` (255: a device addressed by its IP alone), 0 .. 247 on a serial line. An address outside its range (a port, a unit,
  a rack / slot, a station / node number) is not made to fit: the driver is not started, and `--check` says so.
  Several units (`unit_id` in rows) on a serial line or behind one Modbus TCP gateway: a unit that does not answer is greyed and named
  alone, the others are read on; the line / connection is made anew only when no unit answers. The silent unit is asked less often
  (left out of the rounds for `reconnect_ms` after its timeout, doubling up to 5 s, every round again once it answers a read); a write
  to it goes out at once. "Values old" is decided unit by unit (the time spent waiting for a silent unit does not count - up to one
  `timeout_ms` per read of each unit: one silent unit does not make the others old, many silent units do, as their values are then
  really that old; the badge says "line unit 2: values old ..."). Modbus TCP drops an answer that comes
  after `timeout_ms` by its transaction id; RTU / ASCII have none - for a unit that answers late, make `timeout_ms` longer.
  Each row is read with a request of its own (a round is as many requests as rows): when a round takes longer than `poll_ms` the log says so - then
  set `"read_max"` (e.g. 32: rows whose addresses touch share one request of up to that many registers; a unit that
  does not take long requests goes back to one row a request by itself), map fewer rows or make `poll_ms` longer.
  Leave `read_max` out (1) unless the user asks for faster reading or a round is too long.
- **SLMP (Mitsubishi MELSEC)**: as written in GX Works: `D100` `M0` `X1F` `Y20` `W1A` `ZR100` (X Y B W SB SW DX DY ZR are hexadecimal). `D10.3` is a bit of a word (read-only).
- **FINS (Omron)**: `D100` `CIO10` `W0.00` `H5` `A0` `E0_100` `T1` `C1` (`.00` to `.15` are bits). BCD values are `bcd16` / `bcd32`.
- **S7 (Siemens)**: as written in STEP 7 / TIA Portal, with the absolute address (not the symbolic name `"Data".speed`: if the table has only names, ask for the
  DB number and the offsets). `DB1.DBX0.0` (bit) `DB1.DBB2` (byte) `DB1.DBW4` (word) `DB1.DBD6` (double word); `M0.0` `MB1` `MW2` `MD4`; inputs `I0.0` `IB0` `IW0` `ID0`
  (German `E`), outputs `Q0.0` `QB0` ... (German `A`); a leading `%` is allowed. An offset `4.0` of an Int in DB1 is `DB1.DBW4`. Values are big-endian (no `swap_words`).
  `rack` / `slot`: 0 / 1 for S7-1200 / 1500, 0 / 2 for S7-300 (ask for an S7-400). **Put in the report what has to be set in the PLC**: for S7-1200 / 1500 "Permit access
  with PUT/GET communication" (CPU properties > Protection & Security), and "Optimized block access" off for every DB that is read (their offsets exist only then).
  The driver has been tested against a simulated PLC only, not against a real Siemens PLC: say so in the report.
- **EtherNet/IP (Rockwell ControlLogix / CompactLogix, Omron NJ / NX)**: the tag name as in Studio 5000 / Sysmac Studio, copied from the table as it is: `Tank_Level`,
  `Program:Main.Count` (a tag of a program), `Line.Speed` (a member), `Values[3]` (an array element), `Flags.5` (bit 5 of an integer). Do not guess the names or the
  program: if the table has only addresses of another maker, ask for the tag names. `path` is the route to the CPU: `"1,0"` (the default: the backplane, slot 0) for a
  ControlLogix with its CPU in slot 0, another slot `"1,<slot>"`; for an Omron NJ / NX, a Micro800 or a CompactLogix 5380 / 5480 it may have to be `"none"` - ask which
  controller it is, and if it is not known, leave the default and write in the report that `"none"` is the other choice. **Put in the report what has to be set in the
  controller**: Logix: External Access "Read/Write" (or "Read Only" for rows that only read) for every tag; Omron: the variables are global and published to the
  network ("Publish Only" / "Input" / "Output"). The driver has been tested against a fake PLC and against cpppo's simulator, not yet against a real controller: say so in the report.
- **OPC UA server** (`opcua_server`: shows tags to SCADA and the like): signing and encryption by default. Put the certificates of the clients to accept in `client_certs`
  (put the files received from the user into the project. If there are none, ask. With none at all, no client can get in). `"security": "none"` only
  when asked (write it in the report): clients can then read, not write. Writing without security needs `"allow_insecure_write": true` as well - anybody on the
  network can then change the tags and through them the PLC: only when the user asks for exactly that, and say so in the report. A client's value outside the
  `min` / `max` of the tag is refused (`BadOutOfRange`); a write the tag's PLC cannot take now - away (`BadNoCommunication`), not read yet (`BadWaitingForInitialData`), an `ro` row or outside `write_ranges` (`BadNotWritable`), a value its PLC's address does not hold (`BadOutOfRange`) - too, as a write of a screen. The screen's thread does the write (in the order writes came) and the client waits at most 1 s for it: `BadTimeout` when the screen is held up or the drivers are being restarted (not written later). If login is needed, write only `username` and have the password set on the device. Narrow the tags shown down with `tags`, and
  tags that must not be written are `"access": "ro"`.
- **OPC UA client**: `node` on each row of `map` (a node ID like `ns=2;s=Line1.Temp`). Put the server's certificate in `server_cert`.
- **MQTT**: `publish` (tag → broker) and `subscribe` (broker → tag. Only the tags written here are written from outside). The topic is `topic_prefix` + `topic`.
  - A subscribed tag is the broker's: it must not be in a PLC's `map` too (one tag, one device - a `--check` problem). For a command from MQTT to a PLC, subscribe a
    tag of its own and copy it to the PLC's tag with `transfers`: the transfer writes it as a screen does (not while the PLC is away or not read yet, not to an `ro`
    row or outside `write_ranges`). Publishing a PLC tag is fine.
  - A **retained** message on a subscribed topic is ignored (the broker would hand it out at every connect, and an old command would be written again). For a
    topic that holds a state to restore (a set point), not a command: `"accept_retained": true` on that `subscribe` entry (or on the driver). Tell the user to
    publish commands without the retain flag.
  - 1 value per topic: `{ "tag": "temp", "topic": "oven/temp" }` (the value as it is, as a string. With `"payload": "json"`, `{"v": 21.5, "ts": ...}`).
  - **JSON decided by the other side** (there is a message specification or a sample): on 1 row, `"topic"` and `"fields": { "<JSON Pointer>": "<tag>" }`.
    publish can also have `const` (fixed values: `{ "/device": "line1" }`) and `ts` (the place to put the time: `"/ts"`). subscribe writes only the fields that are in the message.
    Example: if the specification is `{"device": "line1", "oven": {"temp": 211.5}, "ts": 1763800000000}`, then
    `{ "topic": "line1/status", "fields": { "/oven/temp": "oven_temperature" }, "const": { "/device": "line1" }, "ts": "/ts" }`.
    Inside an array: `/list/0/value`. Match the names and types (number or string) of the specification to the tags, and ask if they do not match.

## Example: from an address table

```
name,address,type,unit,read/write
Oven temperature,D100,real,°C,read
Oven temperature setpoint,D110,real,°C,write
Running,M0,bit,,read
Run command,M10,bit,,write
```

```json
"tags": [
  { "name": "oven_temperature", "type": "float", "init": 0 },
  { "name": "oven_temperature_sp", "type": "float", "init": 0, "min": 0, "max": 300 },
  { "name": "line_running", "type": "bool", "init": false },
  { "name": "line_run_cmd", "type": "bool", "init": false },
  { "name": "plc_online", "type": "bool", "init": false }
],
"drivers": [
  { "type": "slmp", "name": "line1", "host": "192.168.0.10", "port": 5007, "status_tag": "plc_online",
    "write_ranges": ["D110-D111", "M10"],
    "map": [
      { "tag": "oven_temperature", "addr": "D100", "dtype": "float", "access": "ro" },
      { "tag": "oven_temperature_sp", "addr": "D110", "dtype": "float", "access": "rw" },
      { "tag": "line_running", "addr": "M0", "access": "ro" },
      { "tag": "line_run_cmd", "addr": "M10", "access": "rw" } ] }
]
```

(The IP address and port are those in the request. If there are none, ask.)
