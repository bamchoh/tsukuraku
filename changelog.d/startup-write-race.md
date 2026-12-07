**Fixed**

- MQTT / OPC UA server: a write to a PLC tag is refused unless its PLC driver runs, is connected and has read the device.
  A PLC driver that did not say yet whether it is connected - one being made while the drivers start again (a reload,
  System > Driver Apply) - counted as a driver without a connection to lose, like a simulation, and let a value written
  from the network through with the PLC away: the tag showed it as if the PLC had it, although nothing was sent.
- MQTT / OPC UA server: a value written from the network just before the drivers stop (the runtime stops, a reload,
  System > Driver Apply) could stay on the tag without having been sent to the PLC. It is now sent before the drivers stop.
  A value that comes while they stop is refused.
