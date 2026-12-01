#!/bin/sh
# Start the runtime at power-on on a Raspberry Pi (systemd), for the user who runs this with sudo.
#
#   sudo ./tools/rpi/install_service.sh [project.json] [--splash] [--sudoers]
#
# From the folder of the runtime (the unpacked package, or ~/hml). Without a project.json: the project of the service
# installed before (run again after an update), else examples/lcd35/project.json, else projects/lcd35/project.json,
# else the first examples/*/project.json.
#   --splash   also the boot splash (hml-splash.service: draws display.splash very early in the boot)
#   --sudoers  also lets the runtime reboot the Pi and apply System > Network without a password
#              (/etc/sudoers.d/hml: systemctl reboot, nmcli)
# The units in tools/rpi are templates (@USER@, @HML@, @PROJECT@): they are filled in here, so they
# work for any user and folder. Run it again to change the project; the service is restarted.
set -e

if [ "$(id -u)" != "0" ]; then echo "run it with sudo: sudo $0 $*" >&2; exit 1; fi
USER_NAME="${SUDO_USER:-}"
if [ -z "$USER_NAME" ] || [ "$USER_NAME" = "root" ]; then
    echo "run it with sudo from the account the runtime should run as (not as root itself)" >&2; exit 1
fi
HERE="$(cd "$(dirname "$0")" && pwd)"
HML="$(cd "$HERE/../.." && pwd)"
if [ ! -x "$HML/hml_runtime" ]; then echo "no hml_runtime in $HML (run this from the runtime's folder)" >&2; exit 1; fi

PROJECT=""; SPLASH=0; SUDOERS=0
for a in "$@"; do
    case "$a" in
        --splash) SPLASH=1 ;;
        --sudoers) SUDOERS=1 ;;
        -*) echo "unknown option $a" >&2; exit 1 ;;
        *) PROJECT="$a" ;;
    esac
done
# (run again after an update: keep the project the service runs - it switched a device to the lcd35 demo)
if [ -z "$PROJECT" ] && [ -f /etc/systemd/system/hml.service ]; then
    PROJECT="$(sed -n 's/^ExecStart=[^ ]* //p' /etc/systemd/system/hml.service | head -n 1)"
    [ -n "$PROJECT" ] && echo "the project of the installed service: $PROJECT"
fi
if [ -z "$PROJECT" ]; then
    for p in "$HML/examples/lcd35/project.json" "$HML/projects/lcd35/project.json" $(ls "$HML"/examples/*/project.json 2>/dev/null); do
        if [ -f "$p" ]; then PROJECT="$p"; break; fi
    done
fi
case "$PROJECT" in /*) ;; *) PROJECT="$(pwd)/$PROJECT" ;; esac
if [ ! -f "$PROJECT" ]; then echo "no project: $PROJECT" >&2; exit 1; fi
# (the paths go into the unit and into a shell command there: a space or a quote made a unit that does not start)
case "$HML$PROJECT" in
    *[[:space:]\"\'\$\`\\\|%]*)
        echo "the folder of the runtime or of the project has a space or a sign (\" ' \$ \` \ | %) in its name - move it, e.g. to ~/hml:" >&2
        echo "  $HML" >&2; echo "  $PROJECT" >&2; exit 1 ;;
esac

fill() { sed -e "s|@USER@|$USER_NAME|g" -e "s|@HML@|$HML|g" -e "s|@PROJECT@|$PROJECT|g" "$1"; }

fill "$HERE/hml.service" > /etc/systemd/system/hml.service
chmod 644 /etc/systemd/system/hml.service
if [ "$SPLASH" = "1" ]; then
    fill "$HERE/hml-splash.service" > /etc/systemd/system/hml-splash.service
    chmod 644 /etc/systemd/system/hml-splash.service
fi
if [ "$SUDOERS" = "1" ]; then
    fill "$HERE/hml.sudoers" > /tmp/hml.sudoers.$$
    if visudo -cf /tmp/hml.sudoers.$$ >/dev/null; then install -m 440 /tmp/hml.sudoers.$$ /etc/sudoers.d/hml; else echo "the sudoers file did not pass visudo: not installed" >&2; fi
    rm -f /tmp/hml.sudoers.$$
fi
# the runtime writes its logs and keys here as that user (a start with sudo may have left them root's)
chown -R "$USER_NAME": "$HML/keys" "$(dirname "$PROJECT")/logs" 2>/dev/null || true
systemctl daemon-reload
[ "$SPLASH" = "1" ] && systemctl enable hml-splash
systemctl enable hml
systemctl restart hml
echo "hml.service: $USER_NAME, $HML, $PROJECT (log: $HML/hml.log)"
