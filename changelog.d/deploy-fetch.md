**Added**

- Deploy: "What changed …" compares with what the target runs now. Direct asks the runtime for its project (new request
  `GET` of the deploy protocol: only from a designer the device has accepted; logs, the device's own settings and certificates
  are left out; recorded in the security log). Over SSH it is packed on the target and copied. A runtime older than 0.8 cannot
  give its project: send the runtime along once, or compare with the last Git commit or another project file.
