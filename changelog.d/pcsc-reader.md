**Added**

- IC card readers through PC/SC (Sony PaSoRi RC-S380, ACS ACR122U ...): `"scanner": { "pcsc": true }` (designer: Project tab >
  Barcode / card reader). The number of a card put on a reader logs its user in, or is a scan. Windows: winscard; Linux:
  pcsc-lite, loaded when the runtime starts (`pcscd`, `libpcsclite1` on the device).
