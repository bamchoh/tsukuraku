**Fixed**

- `sys.export.status` says how the newest export or upload went. After an export that failed, the next one of another
  kind that went well was shown as the old failure ("Operation log: failed ..."). The failure that still stands is
  named after it (`(not written before: Operation log)`), and `sys.export.error` stays 1 until that kind goes well.
