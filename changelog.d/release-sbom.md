**Added**

- Every release has an SBOM, `tsukuraku-<version>-sbom.cdx.json` (CycloneDX 1.5): the components linked into the programs,
  with their versions, licences, addresses and SHA-256, attested and in `SHA256SUMS.txt` like the packages. It is made by
  `node tools/sbom.js` from the build files; CI checks it against `NOTICE`.
