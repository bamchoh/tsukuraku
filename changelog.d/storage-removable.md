**Fixed**

- System > Storage (Linux): an internal eMMC (or NVMe / SATA disk) mounted under `/mnt` or `/media` was listed as a USB
  memory, and an unmounted partition of it - or of the system's own SD card, which says HOTPLUG - was mounted by the runtime
  as one. Now only USB devices and cards in a slot are, never the disk the system runs from (`lsblk`'s TRAN and the parent
  disk); without `lsblk` the folders are listed as before.
