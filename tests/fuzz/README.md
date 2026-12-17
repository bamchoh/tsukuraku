# Fuzz targets (#798)

Each target puts bytes from libFuzzer through the parsers of what a device answers, as its driver does; AddressSanitizer
and UndefinedBehaviorSanitizer see a read past the end, an overflow, a use after free. The first byte of an input chooses
(a count the request asked for, the frame type ...: see the target's source), the rest is the answer.

| target | what |
| --- | --- |
| `fuzz_modbus` | Modbus RTU: the length a response announces, the CRC; Modbus ASCII: a line |
| `fuzz_modbus_tcp` | Modbus TCP, taken by the driver itself (its thread, rounds, writes, transaction ids, a late answer, a gateway's unit) over a stream of the input's bytes (`set_tcp_stream_maker`); the first byte: the requests that get no answer |
| `fuzz_fins` | FINS/TCP header, node address handshake, FINS response (TCP and UDP), BCD words |
| `fuzz_slmp` | SLMP 3E / 4E response header, the response, bits |
| `fuzz_s7` | TPKT, COTP connection confirm and data, S7 answer, setup, read items, write codes |
| `fuzz_enip` | encapsulation header, RegisterSession, SendRRData, CIP reply, Multiple Service Packet, Read Tag data, strings, a route |
| `fuzz_lua` | a project's Lua code, compiled and run in the runtime's sandbox (50 ms limit) with three tags - the whole input is the code |
| `fuzz_project` | a project.json: checked (`--check`), loaded, the drivers' settings read (nothing connects), every screen built and shown, unloaded - the whole input is the file, its screens written into it |

- `corpus/<target>/`: the seeds - good answers of each device, the Lua code of `projects/`, the projects of `projects/` and
  `tests/compare/` with their screens written into project.json (`python tests/fuzz/make_seeds.py` writes them).
- `regress/<target>/`: inputs that once broke a target. Keep each with its fix.
- `lvgl_ubsan.ignore`: the few checks of UndefinedBehaviorSanitizer not made in LVGL's own code (harmless there, met by the
  seeds; the file says where and why).

Every build runs each target once over both folders (`hml_tests`, test "fuzz targets: ..."), MSVC too: the regressions
are checked in every pull request. The long runs are the nightly workflow `.github/workflows/fuzz.yml`.

## Run it (Linux or WSL, clang)

```sh
f="-fsanitize=address,undefined,fuzzer-no-link -fno-sanitize-recover=undefined -fno-omit-frame-pointer -g"
cmake -S . -B build-fuzz -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_C_FLAGS="$f" -DCMAKE_CXX_FLAGS="$f" -DHML_BACKEND=fbdev -DHML_OPCUA=OFF -DHML_TESTS=OFF -DHML_FUZZ=ON
cmake --build build-fuzz --target fuzz_s7
mkdir -p /tmp/s7 && build-fuzz/bin/fuzz_s7 -max_total_time=60 /tmp/s7 tests/fuzz/corpus/s7
```

`fuzz_lua` and `fuzz_project` set up LVGL and the UI once: run it with `LSAN_OPTIONS=suppressions=tests/fuzz/lsan.supp` (what the UI keeps
for the whole run is not a leak - the file says why).

An input that broke it is written as `crash-<sha1>` (or `leak-`, `timeout-`): run `build-fuzz/bin/fuzz_s7 crash-...` to see
it again, fix it, and put the file into `regress/s7/`.
