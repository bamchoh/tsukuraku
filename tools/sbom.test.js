// node --test tools/sbom.test.js - the SBOM made from the build files (tools/sbom.js, #617)
"use strict";
const test = require("node:test");
const assert = require("node:assert/strict");
const { execFileSync } = require("node:child_process");
const path = require("node:path");

const run = (...a) => execFileSync(process.execPath, [path.join(__dirname, "sbom.js"), ...a], { encoding: "utf8" });

test("every component the build downloads, with its version, licence and SHA-256; the same twice", () => {
  const text = run("--version", "1.2.3");
  assert.equal(run("--version", "1.2.3"), text);                          // (no time stamp, no random serial)
  const bom = JSON.parse(text);
  assert.equal(bom.bomFormat, "CycloneDX");
  assert.equal(bom.specVersion, "1.5");
  assert.equal(bom.metadata.component.version, "1.2.3");
  const names = bom.components.map(c => c.name);
  for (const n of ["LVGL", "Lua", "SQLite", "Mbed TLS", "open62541", "nlohmann/json", "miniz", "SDL", "webview"]) assert.ok(names.includes(n), n);
  for (const c of bom.components) {
    assert.match(c.version, /^\d+(\.\d+)+$/, c.name);
    assert.match(c.hashes[0].content, /^[0-9a-f]{64}$/, c.name);
    assert.ok(c.licenses.length === 1, c.name);
  }
  assert.equal(bom.components.find(c => c.name === "SQLite").version, "3.50.4");      // (3500400 in its address)
  assert.equal(bom.dependencies[0].dependsOn.length, bom.components.length);
});

test("--check: NOTICE names them all", () => {
  assert.match(run("--check"), /all in NOTICE/);
});
