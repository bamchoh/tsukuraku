**Added**

- Designer: the problem "no write_ranges" of a Modbus driver has a button "Make write_ranges from the map" in the list of
  problems. It fills write_ranges with the coils and holding registers the map writes (rows that are not read-only;
  addresses next to each other become one range), in one undo step.
