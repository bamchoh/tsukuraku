**Security**

- Designer: the window stays on the designer's own page. A web page that got into the window - through a link, or a file
  dropped where the designer takes no drop - could use the designer's functions: write files, start programs, deploy. A
  navigation to any other document is cancelled now, no second window opens, a drop outside the canvas and the tree does
  nothing, the page loads and runs nothing but its own files (a Content-Security-Policy), and the functions answer the
  designer's page only.
- Designer: a picture (`src`, `bg_image`) with `..`, a drive or a share in its path is not loaded on the canvas - as on the
  device, where it was never shown. A project from somebody else could make the designer read any picture of the PC, or ask
  a share for one.
- Designer: "What changed" hides a password, PIN or token also where it sits inside a setting of a driver, a tag or an alarm,
  not only at the top of it.
- Designer: the folder on the target of a deploy over SSH takes no `..`; the command line of the programs the designer starts
  (the runtime, ssh, git) is quoted as Windows reads it back, also for a folder whose name ends with `\`.
- Build: every source the build downloads (LVGL, SDL, Lua, SQLite, miniz, Mbed TLS, open62541, nlohmann/json, webview, the
  WebView2 headers, doctest) is checked against its SHA-256. The GitHub Actions of the workflows are named by their commit;
  the workflows have read-only rights, and the release is signed in a job of its own that runs GitHub's own actions only.
- Packages: `licenses/` has the licences of the fonts compiled into LVGL (Montserrat, Font Awesome) and the notices of what
  open62541 brings along.

**Changed**

- Raspberry Pi: the boot splash (`hml-splash.service`) runs as the user of the service, not as root: it starts the runtime,
  a file a deploy can replace. `hml.log` is opened by the user (systemd opened it as root, in a folder the user can write),
  and the password-free `sudo` covers the two `nmcli` commands of System > Network only, not `nmcli` with any arguments.
  Run `sudo ./tools/rpi/install_service.sh` again in the runtime's folder: it renews the service, and the boot splash and
  the sudoers file where they are installed. Until then a device keeps what it has.
