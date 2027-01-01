// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
// Copyright (C) 2026 M-Vave-OP1 contributors
//
// Node checks of the installer's JS (no browser, no hardware). Run from the repo root:
//   node web/test_web.mjs
// - fm1pkg.js: productOf and logicalImage on build/firmware.fwsc against Python (skipped without a build)
// - fm1ota.js: a full install, an unplug during the write and in step 1, no device, against a simulated FM-1
// - installer.html + make_site.py: the page assembled, its script parses

import { execFileSync } from "node:child_process";
import { existsSync, mkdtempSync, readFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { logicalImage, productOf } from "./fm1pkg.js";
import { Updater, installProgress, pack7, unpack7 } from "./fm1ota.js";

let failed = 0;
const ok = (cond, what) => { console.log(`${what.padEnd(64)} ${cond ? "ok" : "FAIL"}`); if (!cond) failed++; };
const eq = (a, b) => a.length === b.length && a.every((v, i) => v === b[i]);
const py = (code, ...args) => execFileSync("python3", ["-c", code, ...args], { maxBuffer: 1 << 26 });
const HERE = new URL(".", import.meta.url).pathname;
const FW_ROOT = process.env.FW_ROOT || join(HERE, "..");

/* ------------------------------------------------------- packages: JS == Python --- */
async function packages() {
  const pkg = join(FW_ROOT, "build/firmware.fwsc");
  if (!existsSync(pkg)) {
    console.log("packages: skipped (run ./build.sh first)");
    return;
  }
  const raw = readFileSync(pkg);
  const logical = py(`import sys; raw = open(sys.argv[1], "rb").read()
sys.stdout.buffer.write(b"".join(raw[i * 48:i * 48 + 47] for i in range(20)) + raw[960:])`, pkg);
  ok(eq(logicalImage(raw), logical), "fm1pkg.js logicalImage");
  ok(/^FM-1_43383\d{4}$/.test(productOf(raw)), "fm1pkg.js productOf");
}

/* ------------------------------------------------- update protocol (fm1ota.js) --- */
const HS = [0xF0, 0x00, 0x32, 0x45, 0x00, 0x00, 0x00, 0x40, 0x7F, 0xF7];
const UPGRADE = [0xF0, 0x22, 0x24, 0x35, 0x7F, 0xF7];

/* an FM-1 on WebMIDI: identity, then "device asks, host answers" reads of the image */
class FakeFM1 {
  constructor(image, { unplugAfter = Infinity } = {}) {
    this.image = image; this.unplugAfter = unplugAfter; this.served = 0; this.bad = 0;
    this.access = { inputs: new Map(), outputs: new Map() };
    this.boot("FM-1_015", "FM-1");
  }
  boot(identity, name) {
    this.identity = identity; this.waiting = null; this.queue = [];
    for (const m of [this.access.inputs, this.access.outputs]) { for (const p of m.values()) p.state = "disconnected"; m.clear(); }
    const id = Math.random().toString(36).slice(2);
    this.input = { id: "i" + id, name, state: "connected", onmidimessage: null, open: async () => {} };
    this.output = { id: "o" + id, name, state: "connected", open: async () => {}, send: (d) => {
      if (this.output.state !== "connected") throw new Error("InvalidStateError");
      setTimeout(() => this.rx(Array.from(d)), 1);
    } };
    this.access.inputs.set(this.input.id, this.input);
    this.access.outputs.set(this.output.id, this.output);
  }
  tx(bytes) { const i = this.input; setTimeout(() => { if (i.state === "connected" && i.onmidimessage) i.onmidimessage({ data: Uint8Array.from(bytes) }); }, 1); }
  rx(d) {
    if (eq(d, HS)) {
      const t = [...new TextEncoder().encode(this.identity)];
      const body = [0, 0x59, 0x11, 0, 0, 0, ...t, ...new Array(28 - t.length).fill(0)];
      this.tx([0xF0, ...pack7(body), 0xF7]);
    } else if (eq(d, UPGRADE)) {
      this.queue = this.identity.startsWith("ota-")
        ? [...Array.from({ length: 6 }, (_, k) => [k * 512, 512]), [0xF0000000, 8]]
        : [[0, 64], [0x40, 160], [0x1000, 512], [0xE0000000, 8]];
      this.next();
    } else if (this.waiting) {
      const u = unpack7(d.slice(1, -1));
      const [addr, len] = this.waiting;
      const got = u.slice(14, 14 + (addr >= 0xE0000000 ? 8 : len));
      const want = addr >= 0xE0000000 ? [...new TextEncoder().encode("success"), 0] : Array.from(this.image.subarray(addr, addr + len));
      if (!eq(got, want)) this.bad++;
      this.waiting = null;
      this.served++;
      if (this.served >= this.unplugAfter) { this.input.state = this.output.state = "disconnected"; return; }
      if (addr === 0xE0000000) setTimeout(() => this.boot("ota-FM-1_900", "Felucca Update"), 300);
      else if (addr === 0xF0000000) setTimeout(() => this.boot("FM-1_433830300", "Felucca"), 300);
      else this.next();
    }
  }
  next() {
    const r = this.queue.shift();
    if (!r) return;
    this.waiting = r;
    const [addr, len] = r;
    const u = [0, 0x59, 0x30, 0, 0, 0, 0, addr & 0xFF, (addr >>> 8) & 0xFF, (addr >>> 16) & 0xFF, (addr >>> 24) & 0xFF, len & 0xFF, len >> 8, 0];
    let s = 0;
    for (let i = 6; i < 14; i++) s += u[i];
    u.push(~s & 0xFF);
    this.tx([0xF0, ...pack7(u), 0xF7]);
  }
}

async function updater() {
  const image = Uint8Array.from({ length: 0x2000 }, (_, i) => (i * 7) & 0xFF);
  const dev = new FakeFM1(image);
  const steps = [];
  const got = await new Updater(dev.access).install(image, "FM-1_433830300", (k) => steps.push(k));
  ok(got === "FM-1_433830300" && dev.bad === 0 && steps.includes("write") && steps.at(-1) === "done",
    `fm1ota.js: install: running firmware -> loader -> new firmware (${dev.served} reads)`);

  {                                              // the bar: two passes of our loader, one of the official, a resume
    const size = 594432, run = (passes, from) => {
      const p = installProgress(size, passes), out = [p("start"), p("verify", 18, 0), p("loader")];
      for (let k = 0, n = 0; k < passes; k++) for (let a = k ? 0 : from; a < size; a += 512) out.push(p("write", ++n, a));
      return [...out, p("reboot"), p("done")];
    };
    for (const [passes, from] of [[2, 0], [1, 0], [2, 300032]]) {
      const o = run(passes, from), w = o.filter((x) => x.stage === "write"), c = o.filter((x) => x.stage === "check");
      ok(o.every((x, i) => !i || x.pct >= o[i - 1].pct) && o.at(-1).pct === 100 && w.at(-1).pct > 98 && w.at(-1).pct <= 99 &&
         (passes === 2 ? c.length > 500 && w[0].pct < 52 && c.at(-1).pct < 51 : !c.length && w[0].pct < 3),
        `installer: the bar only rises, and fills with the last block (${passes} pass${passes > 1 ? "es" : ""}${from ? ", resumed" : ""})`);
    }
  }

  const dev2 = new FakeFM1(image, { unplugAfter: 3 });
  dev2.boot("ota-FM-1_900", "Felucca Update");
  const t0 = Date.now();
  const done = await new Updater(dev2.access).resume(image);
  ok(done === false && Date.now() - t0 < 6000, "fm1ota.js: unplugged during the write -> stops at once");

  const dev3 = new FakeFM1(image, { unplugAfter: 2 });
  const e = await new Updater(dev3.access).install(image, "FM-1_433830300").then(() => null, (x) => x);
  ok(e && e.code === "lost", "fm1ota.js: unplugged in step 1 -> error code 'lost'");
  const e2 = await new Updater({ inputs: new Map(), outputs: new Map() }).install(image, "FM-1_433830300").then(() => null, (x) => x);
  ok(e2 && e2.code === "notfound", "fm1ota.js: no device -> error code 'notfound'");
}

/* ------------------------------------------------- the MIDI test page --- */
async function midiPage(html) {                  // every check run in no time, on a page and a port that only record
  const made = [], ids = {}, sent = [];
  const el = () => { const e = { on: {}, append() {}, addEventListener(t, f) { e.on[t] = f; } }; made.push(e); return e; };
  const document = { getElementById: (id) => (ids[id] ??= el()), createElement: el };
  const port = { name: "Felucca", state: "connected", send: (m) => sent.push([...m]) };
  const navigator = { requestMIDIAccess: async () => ({ outputs: new Map([["x", { name: "Other", state: "connected" }], ["f", port]]) }) };
  let wait = (f) => setImmediate(f);
  new Function("document", "navigator", "window", "setTimeout", html.match(/<script>([\s\S]*)<\/script>/)[1])(
    document, navigator, { addEventListener() {} }, (f, ms) => wait(f, ms));
  await ids.connect.on.click();
  const tests = made.filter((e) => e.on.click && e !== ids.connect && e !== ids.stop);
  const sounding = (upTo) => { const s = new Set(); for (const [st, n] of upTo) s[st >> 4 === 9 ? "add" : "delete"](`${st & 15} ${n}`); return s.size; };
  let good = tests.length === 7, most = 0;
  for (const t of tests) {
    sent.length = 0;
    await t.on.click();
    for (let i = 1; i <= sent.length; i++) most = Math.max(most, sounding(sent.slice(0, i)));
    good &&= sent.length > 0 && sounding(sent) === 0 && sent.every(([st, n, v]) => [8, 9].includes(st >> 4) && n < 128 && v < 128);
  }
  ok(good && most === 8, "MIDI page: seven checks, every note ended, eight at once");
  sent.length = 0;
  let asleep = 0;
  wait = () => { asleep++; };                     // (the first wait never ends: Stop in the middle of a note)
  tests[0].on.click();
  ids.stop.on.click();
  ok(asleep === 1 && sent.length === 2 && sounding(sent) === 0, "MIDI page: Stop ends the notes that sound");
}

/* ------------------------------------------------- the installer page (make_site.py) --- */
async function site() {
  const pkg = join(FW_ROOT, "build/firmware.fwsc");
  if (!existsSync(pkg)) {
    console.log("installer page: skipped (run ./build.sh first)");
    return;
  }
  const out = mkdtempSync(join(tmpdir(), "fm1-site-"));
  execFileSync("python3", [join(HERE, "make_site.py"), pkg, "test", out]);
  const html = readFileSync(join(out, "webapp/installer/index.html"), "utf8");
  ok(!html.includes("/*LIB*/") && !html.includes("/*META*/"), "installer page: library and metadata filled in");
  const script = html.slice(html.indexOf('<script type="module">') + 22, html.lastIndexOf("</script>"));
  let parsed = true;
  try { new Function(script); } catch (e) { parsed = false; console.log(e); }
  ok(parsed, "installer page: its script parses");
  await midiPage(readFileSync(join(out, "webapp/midi/index.html"), "utf8"));
  ok(existsSync(join(out, "firmware/firmware-test.fwsc")) && existsSync(join(out, "firmware/LICENSES/index.html")),
    "installer page: the package and its licences beside it");
}

await packages();
await updater();
await site();
console.log(failed ? `WEB TESTS FAILED (${failed})` : "web tests passed");
process.exit(failed ? 1 : 0);
