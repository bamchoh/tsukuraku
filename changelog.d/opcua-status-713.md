**Changed**

- The OPC UA server says the status of each value (#713): `Bad_WaitingForInitialData` before its device was read,
  `Bad_DeviceFailure` when the device refuses its address, `Uncertain_LastUsableValue` while the device is not connected.
  It was always Good, also for a value greyed on the screen. Tags of the HMI stay Good. A client that drops values that are not
  Good shows them no more while the PLC is away: check its settings.
