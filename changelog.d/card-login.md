**Added**

- Logging in with a card (a card reader that types, `scanner`): a card logs its user in, also on the login screen. Cards are
  registered on the device (System > Users > Register card / Remove card) or written as `"card"` in the user list; only a
  salted hash is kept. A card alone logs in up to `users.card_max_level` (default: one below `system_level`) - the system
  settings still ask for the PIN. A card's number is never handed on as a scan.
