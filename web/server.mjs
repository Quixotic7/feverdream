// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Serves this folder: node web/server.mjs, then open http://localhost:7730/. On this computer only, unless --lan is
// given: then it is also served to the local network over HTTPS on the next port up (7731), because a browser only
// allows the audio thread on a secure page, and a plain http:// address on the network is not one. The certificate
// is made here with openssl, signed by nobody, and kept in web/.cert; a browser warns about it once.
// No dependencies. PORT changes the port. The help editor is at http://localhost:7730/help-editor.html (helpSave, below).
import { createServer } from "node:http";
import { createServer as createSecure } from "node:https";
import { execFileSync } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { readFile } from "node:fs/promises";
import { hostname, networkInterfaces } from "node:os";
import { dirname, extname, join, normalize } from "node:path";
import { fileURLToPath } from "node:url";

const root = dirname(fileURLToPath(import.meta.url)), port = Number(process.env.PORT) || 7730;
const TYPE = { ".html": "text/html; charset=utf-8", ".js": "text/javascript; charset=utf-8", ".mjs": "text/javascript; charset=utf-8",
  ".css": "text/css; charset=utf-8", ".wasm": "application/wasm", ".json": "application/json", ".png": "image/png", ".wav": "audio/wav" };

// The help editor's one write (web/help-editor.html): the help as JSON, put into web/js/help.js under that file's own
// head. Only on the plain server, which listens on this computer alone, and only from this computer: never on the
// network's HTTPS one, and the Move's own server has no such thing
async function helpSave(req, res) {
  const parts = [];
  for await (const c of req) { parts.push(c); if (parts.reduce((a, b) => a + b.length, 0) > 2e6) { res.writeHead(413).end(); return; } }
  try {
    const d = JSON.parse(Buffer.concat(parts).toString("utf8"));
    const strs = (o) => o && typeof o === "object" && !Array.isArray(o) && Object.entries(o).every(([k, v]) => typeof k === "string" && typeof v === "string");
    if (!strs(d.devices) || !strs(d.controls)) throw new Error("devices and controls must each be keys and strings");
    const file = join(root, "js/help.js"), old = readFileSync(file, "utf8"), at = old.indexOf("\nexport default ");
    const head = at >= 0 ? old.slice(0, at + 1) : "";
    const sorted = (o) => Object.fromEntries(Object.entries(o).sort(([a], [b]) => a.localeCompare(b)));
    writeFileSync(file, head + "export default " + JSON.stringify({ devices: sorted(d.devices), controls: sorted(d.controls) }, null, 1) + ";\n");
    res.writeHead(200, { "Content-Type": "application/json" }).end(JSON.stringify({ ok: true, devices: Object.keys(d.devices).length, controls: Object.keys(d.controls).length }));
  } catch (e) {
    res.writeHead(400, { "Content-Type": "application/json" }).end(JSON.stringify({ ok: false, why: String(e.message || e) }));
  }
}
const local = (req) => ["127.0.0.1", "::1", "::ffff:127.0.0.1"].includes(req.socket.remoteAddress);

async function serve(req, res, plain = false) {
  if (req.method === "POST") {
    if (plain && local(req) && new URL(req.url, "http://x").pathname === "/help-save") return helpSave(req, res);
    res.writeHead(403).end(); return;
  }
  const path = normalize(decodeURIComponent(new URL(req.url, "http://x").pathname));
  const file = join(root, path.endsWith("/") ? path + "index.html" : path);
  if (!file.startsWith(root + "/") || path.split("/").some((p) => p.startsWith("."))) { res.writeHead(403).end(); return; }
  try {
    const body = await readFile(file);
    res.writeHead(200, { "Content-Type": TYPE[extname(file)] || "application/octet-stream", "Cache-Control": "no-store" }).end(body);
  } catch {
    res.writeHead(404, { "Content-Type": "text/plain" }).end("not found");
  }
}

createServer((req, res) => serve(req, res, true)).listen(port, "127.0.0.1", () => console.log("Feverdream: http://localhost:" + port + "/"));

if (process.argv.includes("--lan")) {
  const ips = Object.values(networkInterfaces()).flat().filter((a) => a && a.family === "IPv4" && !a.internal).map((a) => a.address);
  const host = hostname().replace(/\.local$/, "") + ".local";
  const names = ["DNS:localhost", "DNS:" + host, "IP:127.0.0.1", ...ips.map((a) => "IP:" + a)].join(",");
  const dir = join(root, ".cert"), key = join(dir, "key.pem"), cert = join(dir, "cert.pem"), made = join(dir, "names.txt");
  if (!existsSync(cert) || !existsSync(made) || readFileSync(made, "utf8") !== names) {       // a new address: a new certificate
    mkdirSync(dir, { recursive: true });
    execFileSync("openssl", ["req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes", "-days", "365",
      "-keyout", key, "-out", cert, "-subj", "/CN=Feverdream on " + host,
      "-addext", "subjectAltName=" + names, "-addext", "extendedKeyUsage=serverAuth"], { stdio: "ignore" });
    writeFileSync(made, names);
  }
  createSecure({ key: readFileSync(key), cert: readFileSync(cert) }, serve).listen(port + 1, "0.0.0.0", () => {
    console.log("On the local network (accept the certificate warning once):");
    for (const a of [...ips, host]) console.log("  https://" + a + ":" + (port + 1) + "/");
  });
}
