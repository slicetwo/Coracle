// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
//
// Node checks of the web pages' JS (no browser, no hardware). Run from the repo root:
//   node web/test_web.mjs
// - (Coracle 1.8) the old web editor (editor.html) is gone: the unit has no editor since ms8, the site only
//   coracle.html (install, backups: web/test_backup.mjs)
// - learn/index.html: its steps, stills and links
// - fm1pkg.js: productOf and logicalImage on build/felucca.fwsc (skipped without a build)
// - fm1ota.js: a full install and an unplug during the write against a simulated FM-1

import { execFileSync } from "node:child_process";
import { existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import vm from "node:vm";
import { logicalImage, productOf, flashSpan, validateStockPackage } from "./fm1pkg.js";
import { Updater, pack7, unpack7, WriteMeter, packageFor, needsStockUpdate, stockRefusal } from "./fm1ota.js";

let failed = 0;
const ok = (cond, what) => { console.log(`${what.padEnd(64)} ${cond ? "ok" : "FAIL"}`); if (!cond) failed++; };
const eq = (a, b) => a.length === b.length && a.every((v, i) => v === b[i]);
const py = (code, ...args) => execFileSync("python3", ["-c", code, ...args], { maxBuffer: 1 << 26 });
const HERE = new URL(".", import.meta.url).pathname;
/* what lives outside web/, each overridable (a web-only checkout passes them, or the checks skip):
   FELUCCA_DESC  the firmware's parameter / protocol table (tests/descdump.c -> build/host/desc.json)
   FELUCCA_TOOLS the firmware's tools (tools/fm1_sample_upload.py, the sample format's reference; tools/gen_ui_palettes.py, the themes' colours)
   FELUCCA_ROOT  the Felucca tree with a ./build.sh build (the package check) */
const DESC = process.env.FELUCCA_DESC || join(HERE, "../build/host/desc.json");
const TOOLS = process.env.FELUCCA_TOOLS || join(HERE, "../tools");
const FW_ROOT = process.env.FELUCCA_ROOT || join(HERE, "..");


/* ------------------------------------------------------------ the Learn page --- */
/* web/learn/index.html (one page, every chapter) against steps.js (from the video captures) and ../panel.js */
function learnPage() {
  const page = readFileSync(join(HERE, "learn/index.html"), "utf8");
  const LEARN = vm.runInNewContext(readFileSync(join(HERE, "learn/steps.js"), "utf8") + ";LEARN");
  const win = {};
  vm.runInNewContext(readFileSync(join(HERE, "panel.js"), "utf8"), { window: win });
  const P = win.PANEL;
  const steps = [...page.matchAll(/<li class="step" id="([^"]+)"/g)].map((m) => m[1]);
  const ids = new Set([...page.matchAll(/\sid="([^"]+)"/g)].map((m) => m[1]));
  const sections = [...page.matchAll(/<section class="chapter[^"]*" id="([^"]+)"/g)].map((m) => m[1]);
  ok(steps.length === new Set(steps).size && steps.every((id) => sections.includes(id.split("/")[0])),
    `learn: ${steps.length} step ids, unique, each "<chapter>/<step>" of its section`);
  const stray = Object.keys(LEARN.steps).filter((k) => !steps.includes(k));
  ok(!stray.length, `learn: every step in steps.js is on the page${stray.length ? " (not: " + stray + ")" : ""}`);
  const part = Object.keys(LEARN.chapters).filter((c) => steps.some((s) => s.startsWith(c + "/") && !LEARN.steps[s]));
  ok(!part.length, `learn: a chapter with video data has all its steps' data${part.length ? " (not: " + part + ")" : ""}`);
  const noImg = Object.keys(LEARN.steps).filter((k) => !existsSync(join(HERE, "learn/img", k + ".png")));
  ok(!noImg.length, `learn: every step with data has its still${noImg.length ? " (missing: " + noImg + ")" : ""}`);
  const bad = [...page.matchAll(/href="#([^"]*)"/g)].map((m) => m[1]).filter((h) => h && !h.includes("${") && !ids.has(h));   // (not the script's templates)
  ok(!bad.length, `learn: every # link has its target${bad.length ? " (not: " + bad + ")" : ""}`);
  const keys = new Set(Array.from({ length: 27 }, (_, k) => P.keyName(k)));
  const known = new Set([...Object.keys(P.B), ...P.KNOBS, "SHIFT"]);
  const kbd = [...page.matchAll(/<kbd>([^<]*)<\/kbd>/g)].map((m) => m[1].replace("−", "-"));
  const odd = kbd.filter((k) => !known.has(k) && !keys.has(k.replace("#", "♯")));
  ok(kbd.length && !odd.length, `learn: every <kbd> is a control of the panel (${kbd.length}${odd.length ? ", unknown: " + odd : ""})`);
  const vids = [...page.matchAll(/data-video="([^"]*)"/g)].map((m) => m[1]);
  ok(vids.length === sections.filter((s) => !["glossary", "troubleshooting", "reference"].includes(s)).length && vids.every((v) => v === "" || /^[\w-]{11}$/.test(v)),
    "learn: each chapter has data-video, empty or a YouTube id");
  const css = page.slice(page.indexOf("<style>"), page.indexOf("</style>"));
  ok(!/#[0-9a-f]{3,6}\b/i.test(css.replace(/:root[^}]*\}/g, "")), "learn: no colours beyond the :root tokens in the styles");
  const script = page.slice(page.lastIndexOf("<script>") + 8, page.lastIndexOf("</script>"));
  let err = null;
  try { new vm.Script(script); } catch (e) { err = e.message; }
  ok(!err, "learn: page script compiles" + (err ? ` (${err})` : ""));
}

/* ------------------------------------------------------- packages: JS == Python --- */
async function packages() {
  const pkg = join(FW_ROOT, "build/felucca.fwsc");
  if (!existsSync(pkg)) {
    console.log("packages: skipped (run ./build.sh first)");
    return;
  }
  const raw = readFileSync(pkg);
  const logical = py(`import sys; raw = open(sys.argv[1], "rb").read()
sys.stdout.buffer.write(b"".join(raw[i * 48:i * 48 + 47] for i in range(20)) + raw[960:])`, pkg);
  ok(eq(logicalImage(raw), logical), "fm1pkg.js logicalImage");
  ok(/^FM-1_5\d\d$/.test(productOf(raw)), "fm1pkg.js productOf");   /* Coracle's identities (Skiff's: FM-1_7xx; Felucca's: FM-1_9xx) */
}

/* ------------------------------------------------- update protocol (fm1ota.js) --- */
const HS = [0xF0, 0x00, 0x32, 0x45, 0x00, 0x00, 0x00, 0x40, 0x7F, 0xF7];
const UPGRADE = [0xF0, 0x22, 0x24, 0x35, 0x7F, 0xF7];

/* an FM-1 on WebMIDI: identity, then "device asks, host answers" reads of the image */
class FakeFM1 {
  /* writeReads: the loader's [addr, len] reads (default: six of 512 B); drops: request counts at which it drops
     off the bus and comes back in update mode 200 ms later (a pulled cable, a power cut, a loader reset);
     loader: the identity the update loader reports (the STARRYKEY37 PLAY build: its package identity, no hyphen) */
  constructor(image, { unplugAfter = Infinity, back = ["FM-1_900", "Felucca"], writeReads = null, drops = [],
                       loaderName = "Felucca Update", loader = "ota-FM-1_900" } = {}) {
    this.image = image; this.unplugAfter = unplugAfter; this.served = 0; this.bad = 0; this.back = back;
    this.writeReads = writeReads; this.drops = new Set(drops); this.loaderName = loaderName; this.loader = loader;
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
        ? [...(this.writeReads || Array.from({ length: 6 }, (_, k) => [k * 512, 512])), [0xF0000000, 8]]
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
      if (this.drops.delete(this.served)) {
        this.input.state = this.output.state = "disconnected";
        setTimeout(() => this.boot(this.loader, "Felucca Update"), 200);
        return;
      }
      if (addr === 0xE0000000) setTimeout(() => this.boot(this.loader, this.loaderName), 300);
      else if (addr === 0xF0000000) setTimeout(() => this.boot(...this.back), 300);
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
  const got = await new Updater(dev.access).install(image, "FM-1_900", (k) => steps.push(k));
  ok(got === "FM-1_900" && dev.bad === 0 && steps.includes("write") && steps.at(-1) === "done",
    `fm1ota.js: install: running firmware -> loader -> Felucca (${dev.served} reads)`);

  const dev2 = new FakeFM1(image, { unplugAfter: 3 });
  dev2.boot("ota-FM-1_900", "Felucca Update");
  const t0 = Date.now();
  const done = await new Updater(dev2.access, null, { resumeWaitMs: 500 }).resume(image, null, "FM-1_900");
  ok(done === false && Date.now() - t0 < 6000, "fm1ota.js: unplugged during the write, never back -> stops after the wait");
  /* resume() checks the loader's model against the package, as install() checks the running firmware */
  const smkOta = new FakeFM1(image);
  smkOta.boot("ota-SMK-37 Pro_900", "Felucca Update");
  const m1 = await new Updater(smkOta.access).resume(image, null, "FM-1_900").then(() => null, (x) => x);
  ok(m1 && m1.code === "model" && smkOta.served === 0, "fm1ota.js: an SMK-37 Pro in update mode is never given an FM-1 package ('model')");
  const fm1Ota = new FakeFM1(image);
  fm1Ota.boot("ota-FM-1_900", "Felucca Update");
  const m3 = await new Updater(fm1Ota.access).resume(image, null, "SMK-37 Pro_900").then(() => null, (x) => x);
  ok(m3 && m3.code === "model" && fm1Ota.served === 0, "fm1ota.js: an FM-1 in update mode is never given an SMK package ('model')");
  const noPkg = new FakeFM1(image);
  noPkg.boot("ota-FM-1_900", "Felucca Update");
  const m2 = await new Updater(noPkg.access).resume(image).then(() => null, (x) => x);
  ok(m2 && m2.code === "model" && noPkg.served === 0, "fm1ota.js: resume without the package's identity writes nothing");
  const elite = new FakeFM1(image);
  elite.boot("ota-SMK-37 Elite_900", "Felucca Update");
  const m4 = await new Updater(elite.access).resume(image, null, "SMK-37 Pro_900").then(() => null, (x) => x);
  ok(m4 && m4.code === "model" && elite.served === 0, "fm1ota.js: an SMK-37 Elite in update mode is never given an SMK-37 Pro package ('model')");
  const smkPro = new FakeFM1(image, { back: ["SMK-37 Pro_900", "Felucca"] });
  smkPro.boot("ota-SMK-37 Pro_900", "Felucca Update");
  const r3 = await new Updater(smkPro.access).resume(image, null, "SMK-37 Pro_900");
  ok(r3 === true && smkPro.served > 0 && smkPro.bad === 0, "fm1ota.js: resume: an SMK-37 Pro in update mode takes an SMK-37 Pro package");

  /* the STARRYKEY-37 PLAY, a fourth name of the same keyboard: its package identity has no hyphen
     ("STARRYKEY37 PLAY_nnn", the package's marker string keeps 20 characters), the unit reports the true name */
  const starry = new FakeFM1(image, { back: ["STARRYKEY-37 PLAY_900", "Felucca"], loader: "ota-STARRYKEY37 PLAY_900" });
  starry.boot("STARRYKEY-37 PLAY_016", "STARRYKEY-37 PLAY");
  const gs = await new Updater(starry.access).install(image, "STARRYKEY37 PLAY_900");
  ok(gs === "STARRYKEY-37 PLAY_900" && starry.bad === 0 && starry.served > 0,
    "fm1ota.js: install: the STARRYKEY-37 PLAY takes its hyphen-less package and reports its true name back");
  const starrySmk = new FakeFM1(image);
  starrySmk.boot("SMK-37 Pro_016", "SMK-37 Pro Midi");
  const es = await new Updater(starrySmk.access).install(image, "STARRYKEY37 PLAY_900").then(() => null, (x) => x);
  ok(es && es.code === "model" && starrySmk.served === 0, "fm1ota.js: a STARRYKEY37 PLAY package is never given to an SMK-37 Pro ('model')");
  const smkStarry = new FakeFM1(image);
  smkStarry.boot("STARRYKEY-37 PLAY_016", "STARRYKEY-37 PLAY Midi");
  const es2 = await new Updater(smkStarry.access).install(image, "SMK-37 Pro_900").then(() => null, (x) => x);
  ok(es2 && es2.code === "model" && smkStarry.served === 0, "fm1ota.js: an SMK-37 Pro package is never given to a STARRYKEY-37 PLAY ('model')");

  const dev3 = new FakeFM1(image, { unplugAfter: 2 });
  const e = await new Updater(dev3.access).install(image, "FM-1_900").then(() => null, (x) => x);
  ok(e && e.code === "lost", "fm1ota.js: unplugged in step 1 -> error code 'lost'");
  const e2 = await new Updater({ inputs: new Map(), outputs: new Map() }).install(image, "FM-1_900").then(() => null, (x) => x);
  ok(e2 && e2.code === "notfound", "fm1ota.js: no device -> error code 'notfound'");
  /* (2.2, #83) the loader not found in time (here it comes up under a name the installer passes by): the error says
     which MIDI ports the computer showed meanwhile, for a report */
  const hidden = new FakeFM1(image, { loaderName: "USB Audio Device" });
  const eh = await new Updater(hidden.access, null, { loaderWaitMs: 1500 }).install(image, "FM-1_900").then(() => null, (x) => x);
  ok(eh && eh.code === "noloader" && /USB Audio Device/.test(eh.detail) && /MIDI ports seen/.test(eh.message),
    "fm1ota.js: (2.2, #83) no update loader in time -> 'noloader' with the MIDI ports seen meanwhile");
  /* (2.5, #83) macOS showed an SMK-37 Elite's update loader as "FMini-1 Update": the installer probes that name too */
  const fmini = new FakeFM1(image, { loaderName: "FMini-1 Update" });
  const gf = await new Updater(fmini.access, null, { loaderWaitMs: 5000 }).install(image, "FM-1_900");
  ok(gf === "FM-1_900" && fmini.bad === 0, "fm1ota.js: (2.5, #83) the loader as macOS names it ('FMini-1 Update') is found");

  /* (launch hardening) a drop during the write waits for the same model's loader and resumes, up to resumeMax */
  const flaky = new FakeFM1(image, { drops: [2, 5] });
  flaky.boot("ota-FM-1_900", "Felucca Update");
  const fsteps = [];
  const fr = await new Updater(flaky.access, null, { resumeWaitMs: 3000 }).resume(image, (k, a) => fsteps.push(k === "resume" ? `resume ${a}` : k), "FM-1_900");
  ok(fr === true && flaky.bad === 0 && fsteps.filter((k) => k === "dropped").length === 2 && fsteps.includes("resume 3") && fsteps.at(-1) === "done",
    "fm1ota.js: dropped twice during the write -> waits, resumes, finishes");
  const always = new FakeFM1(image, { drops: Array.from({ length: 40 }, (_, i) => i + 1) });
  always.boot("ota-FM-1_900", "Felucca Update");
  const asteps = [];
  const ar = await new Updater(always.access, null, { resumeWaitMs: 3000, resumeMax: 5 }).resume(image, (k) => asteps.push(k), "FM-1_900");
  ok(ar === false && asteps.filter((k) => k === "dropped").length === 4, "fm1ota.js: dropping on every try -> gives up after 5 tries");
  /* an FM-1 and an SMK-37 Pro on one computer, the SMK listed first and running: an FM-1 package goes to the FM-1
     and its return is the FM-1's, not the SMK's identity */
  const twoSmk = new FakeFM1(image), twoFm1 = new FakeFM1(image);
  twoSmk.boot("SMK-37 Pro_016", "SMK-37 Pro");
  const both = { get inputs() { return new Map([...twoSmk.access.inputs, ...twoFm1.access.inputs]); },
                 get outputs() { return new Map([...twoSmk.access.outputs, ...twoFm1.access.outputs]); } };
  const tw = await new Updater(both).install(image, "FM-1_900").then((v) => v, (x) => x);
  ok(tw === "FM-1_900" && twoFm1.bad === 0 && twoFm1.served > 0 && twoSmk.served === 0,
    "fm1ota.js: two units, the other one listed first: the package's own unit and its return");
  const flaky2 = new FakeFM1(image, { drops: [9] });
  const ir = await new Updater(flaky2.access, null, { resumeWaitMs: 3000 }).install(image, "FM-1_900");
  ok(ir === "FM-1_900" && flaky2.bad === 0, "fm1ota.js: install() resumes a dropped write too");

  /* the write's progress moves forward only: Skiff's loader (check pass, write pass, header sector last) and
     M-VAVE's (one pass, top down), counted in flash.bin bytes (a synthetic image with a file list) */
  const encIt = (b, off, size) => { let key = 0xFFFF; for (let i = 0; i < size; i++) { b[off + i] ^= key & 0xFF; key = ((key * 2) ^ (key & 0x8000 ? 0x1021 : 0)) & 0xFFFF; } };
  const big = Uint8Array.from({ length: 0x20000 }, (_, i) => (i * 13) & 0xFF);
  const hdr = new Uint8Array(0x40), ent = new Uint8Array(0x50), lo = 0x400, size = 0x20000 - 0x400;
  hdr[8] = 1; ent[8] = lo & 0xFF; ent[9] = lo >> 8; ent[12] = size & 0xFF; ent[13] = (size >> 8) & 0xFF; ent[14] = size >> 16;
  encIt(hdr, 0, 0x40); encIt(ent, 0, 0x50); big.set(hdr, 0); big.set(ent, 0x40);
  const span = flashSpan(big);
  ok(span && span.off === lo && span.size === size, "fm1pkg.js: flashSpan finds flash.bin in the file list");
  const range = (a, b, s) => { const r = []; for (let x = a; s > 0 ? x < b : x > b; x += s) r.push(x); return r; };
  const ours = [[lo + 0x4000, 32], ...range(0, size, 512).map((o) => [lo + o, 512]),
    ...range(0x5000, size, 512).map((o) => [lo + o, 512]), ...range(0x4000, 0x5000, 512).map((o) => [lo + o, 512])];
  const mvave = [[0, 64], ...range(size - 512, -1, -512).map((o) => [lo + o, 512])];
  for (const [name, reads] of [["Skiff's loader: check pass, write pass, header last", ours], ["M-VAVE's loader: one pass, top down", mvave]]) {
    const m = new WriteMeter(big), v = reads.map(([a, n]) => m.add(a, n));
    ok(v.every((x, i) => i === 0 || x >= v[i - 1]) && v.at(-1) >= 90 && v.at(-1) <= 99, `fm1ota.js: progress forward only, to ${v.at(-1)} %: ${name}`);
  }
  const pdev = new FakeFM1(big, { writeReads: ours });
  pdev.boot("ota-FM-1_900", "Felucca Update");
  const pv = [];
  await new Updater(pdev.access).resume(big, (k, a) => { if (k === "write") pv.push(a); }, "FM-1_900");
  ok(pv.length > 400 && pv.every((x, i) => i === 0 || x >= pv[i - 1]) && pdev.bad === 0, "fm1ota.js: the write's step('write', %) moves forward only");

  /* the site's packages: one per model; a stock SMK older than V016 is sent to M-VAVE's updater first */
  const pk = [{ product: "FM-1_714", pkg: "a" }, { product: "SMK-37 Pro_714", pkg: "b" }, { product: "SMK-37 Elite_714", pkg: "c" }, { product: "MKE-P37_714", pkg: "d" }, { product: "STARRYKEY37 PLAY_714", pkg: "e" }];
  ok(packageFor(pk, "FM-1").pkg === "a" && packageFor(pk, "ota-SMK-37 Pro").pkg === "b" && packageFor(pk, "SMK-37 Elite").pkg === "c"
     && packageFor(pk, "MKE-P37").pkg === "d" && packageFor(pk, "STARRYKEY-37 PLAY").pkg === "e" && packageFor(pk, "SMK-37") === null,
    "installer: the package for the connected model, never another model's");
  const idOf = (txt) => { const m = /^([^_]+)_(\d+)$/.exec(txt); return { text: txt, model: m[1], version: parseInt(m[2], 10) }; };
  ok(needsStockUpdate(idOf("SMK-37 Pro_012")) && needsStockUpdate(idOf("SMK-37 Elite_015")) && needsStockUpdate(idOf("MKE-P37_013"))
     && needsStockUpdate(idOf("STARRYKEY-37 PLAY_012")) && !needsStockUpdate(idOf("STARRYKEY-37 PLAY_016"))
     && !needsStockUpdate(idOf("SMK-37 Pro_016")) && !needsStockUpdate(idOf("SMK-37 Pro_714")) && !needsStockUpdate(idOf("SMK-37 Pro_900"))
     && !needsStockUpdate(idOf("SMK-37 Pro_000")) && !needsStockUpdate(idOf("FM-1_015")), "installer: a stock SMK below V016 is updated with M-VAVE's tool first");
  const v016 = process.env.SMK_STOCK_DIR && join(process.env.SMK_STOCK_DIR, "SMK-37_Pro_016.fwsc");
  if (v016 && existsSync(v016)) {
    const st = await validateStockPackage(new Uint8Array(readFileSync(v016)));
    ok(st.product === "SMK-37 Pro_016" && st.image.length > 0x9D000, "fm1pkg.js: the official SMK-37 Pro V016 is accepted for the return to stock");
  } else console.log("official SMK-37 Pro V016: skipped (SMK_STOCK_DIR not set)");
  const notStock = await validateStockPackage(new Uint8Array(705252)).then(() => null, (x) => x);
  ok(notStock && /official firmware/.test(notStock.message), "fm1pkg.js: a file of V016's size that is not V016 is refused");
  /* (2.0.2, #64) the official FM-1 V15 and V16 (FM1_STOCK_DIR: FM-1.fwsc, FM-1_016.fwsc), each accepted as itself */
  for (const [f, product, fl] of [["FM-1.fwsc", "FM-1_015", 0x93000], ["FM-1_016.fwsc", "FM-1_016", 0xA9000]]) {
    const p = process.env.FM1_STOCK_DIR && join(process.env.FM1_STOCK_DIR, f);
    if (p && existsSync(p)) {
      const st = await validateStockPackage(new Uint8Array(readFileSync(p)));
      ok(st.product === product && st.image.length > fl, `fm1pkg.js: the official ${product} is accepted for the return to stock`);
    } else console.log(`official ${product}: skipped (FM1_STOCK_DIR not set)`);
  }
  const notV16 = await validateStockPackage(new Uint8Array(718196)).then(() => null, (x) => x);
  ok(notV16 && /official firmware/.test(notV16.message), "fm1pkg.js: a file of V16's size that is not V16 is refused");
  const stopped = (served, code = "stopped") => Object.assign(new Error(code), { code, served });
  ok(stockRefusal("FM-1_015", stopped(4)) === "stockNeedsV16" && stockRefusal("FM-1_016", stopped(4)) === "stockNeedsV15"
     && stockRefusal("FM-1_016", stopped(35)) === "stockNeedsV15" && stockRefusal("FM-1_016", stopped(2)) === "stockSkiffOld"
     && stockRefusal("FM-1_015", stopped(3)) === null && stockRefusal("FM-1_015", stopped(36)) === null
     && stockRefusal("FM-1_015", stopped(4, "lost")) === null,
    "installer: where a running Skiff stopped reading an official FM-1 file names the version the unit needs, or a Skiff too old for V16");
  ok(stockRefusal("SMK-37 Pro_016", stopped(4)) === "stockSmkHead" && stockRefusal("SMK-37 Pro_016", stopped(35)) === "stockSmkHead"
     && stockRefusal("SMK-37 Pro_016", stopped(2)) === null && stockRefusal("SMK-37 Pro_016", stopped(36)) === null
     && stockRefusal("SMK-37 Pro_016", stopped(4, "lost")) === null && stockRefusal("Other_016", stopped(4)) === null,
    "installer: (2.0.3, #64) an SMK-37 whose start-up part is not V016's is told so (nothing written), not to replug");
  const pkgPage = readFileSync(join(HERE, "index_pkg.html"), "utf8");   // (#156) m-bootloader's start-up part: neither
  ok(["stockNeedsV16", "stockNeedsV15"].every((k) => (pkgPage.match(new RegExp(`${k}: "[^"]*M-Flasher[^"]*"`, "g")) || []).length === 2),
    "installer: (#156) both FM-1 start-up messages, Japanese and English, say to put the stock bootloader back after M-Flasher's m-bootloader");
}

learnPage();
await packages();
await updater();
console.log(failed ? `WEB TESTS FAILED (${failed})` : "web tests passed");
process.exit(failed ? 1 : 0);
