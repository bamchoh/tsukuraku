#!/usr/bin/env node
// The software bill of materials (SBOM) of Tsukuraku, in CycloneDX 1.5 JSON (#617).
//
// What a binary of Tsukuraku contains is what the build downloads (CMake FetchContent, each with its version and the
// SHA-256 of its archive) and links in: this script reads those declarations, so the SBOM follows the build. A
// company that builds Tsukuraku into a device lists these components in its own SBOM (the EU Cyber Resilience Act).
//
//   node tools/sbom.js [--version 1.2.3] [--out file]   the SBOM (stdout without --out)
//   node tools/sbom.js --check                          every component is in NOTICE with the same version (CI)
//
// No dependencies; the same input gives the same output (no time stamp, no random serial number).
"use strict";
const fs = require("fs");
const path = require("path");

const ROOT = path.join(__dirname, "..");
const FILES = ["CMakeLists.txt", "tools/designer/CMakeLists.txt"];   // (tests/CMakeLists.txt: doctest, not passed on)

// What the declarations do not say: the name people know, the licence (SPDX), where it is used.
// A FetchContent_Declare that is not here is an error: a new component needs its line (and its NOTICE entry).
const KNOWN = {
  lvgl: { name: "LVGL", license: "MIT", in: "runtime, designer" },
  nlohmann_json: { name: "nlohmann/json", license: "MIT", in: "runtime, designer" },
  lua: { name: "Lua", license: "MIT", in: "runtime, designer" },
  sqlite: { name: "SQLite", license: "blessing", in: "runtime, designer" },
  miniz: { name: "miniz", license: "MIT", in: "runtime, designer" },
  mbedtls: { name: "Mbed TLS", license: "Apache-2.0 OR GPL-2.0-or-later", in: "runtime, designer" },
  open62541: { name: "open62541", license: "MPL-2.0", in: "runtime, designer" },
  sdl2: { name: "SDL", license: "Zlib", in: "runtime on a PC" },
  webview: { name: "webview", license: "MIT", in: "designer" },
  microsoft_web_webview2: { name: "Microsoft Edge WebView2", license: "LicenseRef-Microsoft-WebView2-SDK", in: "designer (Windows)" },
};

// FetchContent_Declare(<key> URL <url> URL_HASH SHA256=<hash> ...), with ${VAR} of set(VAR "value") put in
function declarations() {
  const out = [];
  for (const rel of FILES) {
    const text = fs.readFileSync(path.join(ROOT, rel), "utf8");
    const vars = {};
    for (const m of text.matchAll(/set\(\s*(\w+)\s+"([^"]*)"/g)) vars[m[1]] = m[2];
    for (const m of text.matchAll(/FetchContent_Declare\(\s*(\w+)([\s\S]*?)\n\s*\)/g)) {
      const body = m[2].replace(/\$\{(\w+)\}/g, (x, v) => (v in vars ? vars[v] : x));
      const url = (body.match(/\bURL\s+(\S+)/) || [])[1];
      const sha = (body.match(/URL_HASH\s+SHA256=([0-9a-fA-F]{64})/) || [])[1];
      out.push({ key: m[1], url, sha256: sha && sha.toLowerCase(), file: rel });
    }
  }
  return out;
}

// the version in the address of the archive ("v9.6.0", "lua-5.4.8", "mbedtls-3.6.4", SQLite's "3500400" = 3.50.4)
function version(d) {
  if (d.key === "sqlite") {
    const n = (d.url.match(/-(\d)(\d\d)(\d\d)\d\d\.zip$/) || []);
    if (n.length) return `${Number(n[1])}.${Number(n[2])}.${Number(n[3])}`;
  }
  if (d.key === "microsoft_web_webview2") return d.url.split("/").pop();
  const m = d.url.match(/(\d+\.\d+(?:\.\d+)*)(?=[^/]*$|\/[^/]*$)/);
  return m ? m[1] : "";
}

function components() {
  const list = [];
  for (const d of declarations()) {
    const k = KNOWN[d.key];
    if (!k) throw new Error(`${d.file}: FetchContent_Declare(${d.key}) is not in tools/sbom.js KNOWN: add its name and licence`);
    if (!d.url || !d.sha256) throw new Error(`${d.file}: FetchContent_Declare(${d.key}) has no URL or no URL_HASH SHA256`);
    const v = version(d);
    if (!v) throw new Error(`${d.file}: no version in the URL of ${d.key}: ${d.url}`);
    const license = /^LicenseRef-/.test(k.license) || !/ OR /.test(k.license)
      ? [/^LicenseRef-/.test(k.license) ? { license: { name: "Microsoft WebView2 SDK license" } } : { license: { id: k.license } }]
      : [{ expression: k.license }];
    list.push({
      type: "library",
      "bom-ref": d.key,
      name: k.name,
      version: v,
      scope: "required",                                 // (each is in one of the programs: "used in" says which)
      description: "used in: " + k.in,
      hashes: [{ alg: "SHA-256", content: d.sha256 }],
      licenses: license,
      purl: `pkg:generic/${encodeURIComponent(d.key)}@${encodeURIComponent(v)}?download_url=${encodeURIComponent(d.url)}&checksum=sha256:${d.sha256}`,
      externalReferences: [{ type: "distribution", url: d.url, hashes: [{ alg: "SHA-256", content: d.sha256 }] }],
    });
  }
  return list;
}

function bom(ver) {
  const comps = components();
  return {
    bomFormat: "CycloneDX",
    specVersion: "1.5",
    version: 1,
    metadata: {
      component: { type: "application", "bom-ref": "tsukuraku", name: "Tsukuraku", version: ver,
                   licenses: [{ license: { id: "Apache-2.0" } }], purl: `pkg:github/bamchoh/tsukuraku@${ver}` },
      tools: { components: [{ type: "application", name: "tools/sbom.js" }] },
    },
    components: comps,
    dependencies: [{ ref: "tsukuraku", dependsOn: comps.map(c => c["bom-ref"]) }],
  };
}

// NOTICE names each component with its version ("LVGL 9.6.0"): both lists must agree
function check() {
  const notice = fs.readFileSync(path.join(ROOT, "NOTICE"), "utf8");
  const bad = [];
  for (const c of components()) if (!notice.includes(`${c.name} ${c.version}`)) bad.push(`${c.name} ${c.version}`);
  if (bad.length) {
    console.error("NOTICE does not name these components with these versions (the build downloads them):\n  " + bad.join("\n  "));
    process.exit(1);
  }
  console.log(`SBOM: ${components().length} components, all in NOTICE with their versions`);
}

const args = process.argv.slice(2);
const opt = k => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : undefined; };
try {
  if (args.includes("--check")) check();
  else {
    const text = JSON.stringify(bom(opt("--version") || "0.0.0-dev"), null, 2) + "\n";
    if (opt("--out")) fs.writeFileSync(opt("--out"), text);
    else process.stdout.write(text);
  }
} catch (e) {
  console.error("sbom: " + e.message);
  process.exit(1);
}
