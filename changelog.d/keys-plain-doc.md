**Security**

- SECURITY.md lists a known limitation: the private keys of the device and the designer and the passwords in
  `project.local.json` are stored unencrypted, protected by file access rights only (an SD card taken out of a Pi
  reads them). The README says the same where the keys are described. Encrypting them: #629.
