**Fixed**

- An EtherNet/IP driver written with its other type name `"ethernet_ip"`: alarms on its tags did not wait for the
  controller's first value (they did with `"enip"`), so a tag's initial value could raise or clear an alarm at start.
  The kinds of driver that talk to a device are one list now, used everywhere.
