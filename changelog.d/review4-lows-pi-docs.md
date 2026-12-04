**Changed**

- Raspberry Pi: the password-free `sudo` of the runtime's user no longer names `nmcli`. System > Network > Apply asks a small
  program of root's, `/usr/local/sbin/hml-net` (`tools/rpi/hml-net`), which takes exactly the connection, the method, the
  address, the gateway and the DNS servers, checks each and runs the two `nmcli` commands itself. The rule on `nmcli` let any
  further setting follow the DNS servers (`... ipv4.dns 192.168.0.1 connection.autoconnect no`), and `nmcli connection up
  <name> ifname ...`. **Update the runtime and run `sudo ./tools/rpi/install_service.sh` again in the runtime's folder, both**:
  it installs the helper and the new rule (and removes `/etc/sudoers.d/hml-reboot` of older versions). A new runtime with the
  rule of before still applies the network; a runtime of before with the new rule does not (it says to run the script).

**Security**

- A runtime sent over SSH from the designer ("send runtime") was put in place with one `mv`: one built for another kind of
  device, or a damaged one, left the device without a runtime that starts. It is started once on the target (`--help`) before
  anything is changed - a runtime that does not start changes nothing, not even the project -, the one in use stays as
  `hml_runtime.prev`, and the new one is on trial (`hml_runtime.trial`): on a Raspberry Pi with the service, a runtime that
  does not start 3 times is replaced by the one before again. The same as a direct deploy does, with the same files.

**Fixed**

- README.zh-CN.md (the overview in Simplified Chinese) says what changed for a project since 0.8.0.
