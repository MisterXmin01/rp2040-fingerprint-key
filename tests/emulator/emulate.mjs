// Boots the real firmware file in an RP2040 emulator and plays both the PC (USB
// host) and the ZW111 sensor.
//
//   node emulate.mjs SCENARIO fingerprint_key.uf2 disk.img bootrom.ts
import {readFileSync} from "node:fs";
import {Simulator} from "rp2040js";

const [scenario, uf2Path, diskPath, romPath] = process.argv.slice(2);
const SPEED = 4;  // simulated time per CPU cycle, to keep the test short
const NS = SPEED * 1e9 / 125e6;
let failures = 0;
const check = (name, ok, extra = "") => { console.log(`${ok ? "ok  " : "FAIL"} ${name}${ok ? "" : "  " + extra}`); if (!ok) failures++; };
const hex = a => Buffer.from(a).toString("hex");

const rom = Uint32Array.from(readFileSync(romPath, "utf8").match(/0x[0-9a-f]+/gi).map(Number)).slice(0, 4096);
const romBytes = new DataView(rom.buffer);
const romFunc = code => {
  let p = romBytes.getUint16(0x14, true);
  for (; romBytes.getUint16(p, true); p += 4)
    if (romBytes.getUint16(p, true) === (code.charCodeAt(0) | code.charCodeAt(1) << 8)) return romBytes.getUint16(p + 2, true) & ~1;
  throw new Error("bootrom function " + code + " not found");
};

class Sensor {  // see tests/sim_sensor.h for the same model in C
  constructor(seed) { this.t = new Array(40).fill(0); this.buf = {}; this.finger = 0; this.auto = 0; this.n = 0; this.note = Array.from({length: 16}, () => new Uint8Array(32)); this.serial = new Uint8Array(32).fill(seed); this.rx = []; }
  byte(b) {
    this.rx.push(b);
    const r = this.rx;
    if (r.length < 9 || r.length < 9 + (r[7] << 8 | r[8])) return null;
    this.rx = [];
    const sum = r.slice(6, -2).reduce((a, x) => a + x, 0) & 0xffff;
    if (r[0] !== 0xEF || r[1] !== 1 || sum !== (r.at(-2) << 8 | r.at(-1))) return this.reply(1);
    return this.run(r[9], r.slice(10, -2));
  }
  reply(cc, d = []) {
    const b = [7, 0, d.length + 3, cc, ...d], s = b.reduce((a, x) => a + x, 0);
    return [0xEF, 1, 255, 255, 255, 255, ...b, s >> 8 & 255, s & 255];
  }
  run(op, a) {
    switch (op) {
      case 0x01: if (this.auto) this.finger = this.n++ % 2 ? 0 : this.auto; this.image = this.finger; return this.reply(this.finger ? 0 : 2);
      case 0x29: if (this.auto) this.finger = this.auto; this.image = this.finger; return this.reply(this.finger ? 0 : 2);
      case 0x02: this.buf[a[0]] = this.image; return this.reply(0);
      case 0x04: { const from = a[1] << 8 | a[2], to = from + (a[3] << 8 | a[4]), i = this.t.findIndex((x, n) => x && x === this.buf[1] && n >= from && n < to); return i < 0 ? this.reply(9, [0, 0, 0, 0]) : this.reply(0, [0, i, 0, 80]); }
      case 0x05: return this.reply([2, 3, 4, 5, 6].every(i => this.buf[i] === this.buf[1]) ? 0 : 10);
      case 0x06: this.t[a[1] << 8 | a[2]] = this.buf[1]; return this.reply(0);
      case 0x0C: this.t[a[0] << 8 | a[1]] = 0; return this.reply(0);
      case 0x0D: this.t.fill(0); return this.reply(0);
      case 0x0F: return this.reply(0, [0, 6, 2, 0, 0, 40, 0, 18, 255, 255, 255, 255, 0, 2, 0, 6]);
      case 0x18: this.note[a[0]] = Uint8Array.from(a.slice(1)); return this.reply(0);
      case 0x19: return this.reply(0, [...this.note[a[0]]]);
      case 0x1F: { const m = new Uint8Array(32); this.t.forEach((x, i) => { if (x) m[i >> 3] |= 1 << (i & 7); }); return this.reply(0, [...m]); }
      case 0x34: return this.reply(0, [...this.serial]);
      case 0x3C: this.ring = a[0] === 4 ? 0 : a[1]; return this.reply(0);
      case 0x13: return this.reply(0);
      default: return this.reply(1);
    }
  }
}

class Board {
  constructor(sensor, flash, rosc = () => Math.random() < 0.5 ? 1 : 0) {
    this.sim = new Simulator();
    this.mcu = this.sim.rp2040;
    this.mcu.loadBootrom(rom);
    this.sensor = sensor;
    if (flash) this.mcu.flash.set(flash);
    const u = readFileSync(uf2Path);  // flashing keeps sectors the file does not contain
    for (let i = 0; i < u.length; i += 512) this.mcu.flash.set(u.subarray(i + 32, i + 32 + u.readUInt32LE(i + 16)), u.readUInt32LE(i + 12) - 0x10000000);
    this.mcu.logger = {debug() {}, info() {}, warn() {}, error(c, m) { throw new Error(`[${c}] ${m}`); }};
    this.rosc = rosc;
    const plain = this.mcu.peripherals[0x40060];
    const read = plain.readUint32.bind(plain);
    plain.readUint32 = o => o === 0x1c ? this.rosc() : read(o);
    // The emulator leaves out the flash pins. These are the reset values from the
    // RP2040 datasheet, and a chip-select line that shows the BOOT button only
    // while the firmware has let go of it.
    [0x56, 0x5a, 0x52, 0x52, 0x52, 0x52].forEach((v, i) => { this.mcu.qspi[i].padValue = v; });
    const ioq = this.mcu.peripherals[0x40018], ctrl = {};
    ioq.readUint32 = o => ctrl[o] ?? 0;
    ioq.writeUint32 = (o, v) => { ctrl[o] = v; if (o === 0x0c) this.chipSelect(); };
    this.chipSelect = () => this.mcu.qspi[1].setInputValue((ctrl[0x0c] >> 12 & 3) === 2 ? !this.pressed : true);
    this.hooks = new Map();
    for (const f of ["IF", "EX", "FC", "CX"]) this.hooks.set(romFunc(f), () => {});
    this.hooks.set(romFunc("RE"), r => { this.erases = (this.erases || 0) + 1; this.mcu.flash.fill(0xFF, r[0], r[0] + r[1]); });
    this.hooks.set(romFunc("RP"), r => { for (let i = 0; i < r[2]; i++) this.mcu.flash[r[0] + i] &= this.mcu.readUint8(r[1] + i); });
    this.out = [];
    this.nextByte = 0;
    this.mcu.uart[0].onByte = b => { const a = sensor.byte(b); if (a) { this.out.push(...a); this.nextByte = this.ns + 2e6; } };
    this.boot(false);
    this.ns = 0;
    this.usbReset = false; this.pull = false; this.ep0 = []; this.in = {}; this.armed = {}; this.outQ = {};
    const usb = this.usb = this.mcu.usbCtrl;
    // The emulator sends the second half of a double buffer first. The chip
    // starts with buffer 0.
    const update = usb.DPRAMUpdated.bind(usb);
    usb.DPRAMUpdated = (offset, value) => {
      const q = usb.endpointWriteAlarms[(offset - 0x80) >> 3]?.buffers, n = q?.length;
      update(offset, value);
      if (q && q.length === n + 2) q.push(...q.splice(n, 2).reverse());
    };
    usb.onUSBEnabled = () => {};
    usb.onResetReceived = () => { this.usbReset = true; };
    usb.onEndpointWrite = (ep, b) => { if (ep === 0) { this.ep0.push(Uint8Array.from(b)); } else (this.in[ep] ||= []).push(Uint8Array.from(b)); };
    usb.onEndpointRead = (ep, n) => {
      if (ep === 0) { if (this.ctrlOut) { const d = this.ctrlOut; this.ctrlOut = null; usb.endpointReadDone(0, d); } return; }
      this.armed[ep] = n; this.feed(ep);
    };
    this.watchdogs = 0;
    this.mcu.peripherals[0x40058].onWatchdogTrigger = () => { this.watchdogs++; };
    this.mcu.core.PC = 0x10000000;
  }
  feed(ep) { if (this.armed[ep] !== undefined && this.outQ[ep]?.length) { this.armed[ep] = undefined; this.usb.endpointReadDone(ep, this.outQ[ep].shift()); } }
  run(ms, stop) {
    const end = this.ns + ms * 1e6, {core} = this.mcu, {clock} = this.sim;
    let k = 0;
    while (this.ns < end) {
      let dt;
      if (core.waiting) { dt = Math.min(Math.max(clock.nanosToNextAlarm, 1000), 1e6); }
      else {
        const pc = core.PC;
        if (pc < 0x4000 && this.hooks.has(pc)) { this.hooks.get(pc)(core.registers); core.PC = core.LR & ~1; }
        dt = core.executeInstruction() * NS;
      }
      clock.tick(dt);
      this.ns += dt;
      if (this.out.length && this.ns >= this.nextByte) { this.mcu.uart[0].feedByte(this.out.shift()); this.nextByte = this.ns + 174000; }
      if ((++k & 1023) === 0) {
        const up = !!(this.mcu.readUint32(0x5011004c) & 1 << 16);
        if (up && !this.pull) this.attached = true;
        if (!up && this.pull) { this.pid = undefined; }
        this.pull = up;
        if (stop && stop()) return true;
      }
    }
    return stop ? stop() : true;
  }
  control(type, req, value, index, length, data) {
    this.ep0 = [];
    this.ctrlOut = data ? Uint8Array.from(data) : null;
    this.usb.sendSetupPacket(Uint8Array.from([type, req, value & 255, value >> 8, index & 255, index >> 8, length & 255, length >> 8]));
    const got = () => this.ep0.reduce((n, b) => n + b.length, 0);
    const done = type & 0x80 ? () => got() >= length || (this.ep0.length && this.ep0.at(-1).length < 64) : () => this.ep0.length > 0;
    if (!this.run(400, done)) throw new Error(`no answer to USB request ${type}/${req}/${value}`);
    this.run(2);
    return Uint8Array.from(this.ep0.flatMap(b => [...b]));
  }
  // Waits for the device to plug itself in, then does what Windows does.
  enumerate(ms = 3000) {
    if (!this.run(ms, () => this.attached)) return false;
    this.attached = false;
    this.run(20);
    this.in = {}; this.armed = {}; this.outQ = {}; this.usbReset = false;
    this.usb.resetDevice();
    this.run(50, () => this.usbReset); this.run(10);
    const d = this.control(0x80, 6, 0x0100, 0, 18);
    this.control(0, 5, 7, 0, 0);
    const total = this.control(0x80, 6, 0x0200, 0, 9);
    this.config = this.control(0x80, 6, 0x0200, 0, total[2] | total[3] << 8);
    this.interfaces = [];
    for (let i = 0; i < this.config.length; i += this.config[i]) if (this.config[i + 1] === 4) this.interfaces.push([...this.config.subarray(i + 5, i + 8)].join("/"));
    this.control(0, 9, 1, 0, 0);
    this.pid = d[10] | d[11] << 8;
    this.run(20);
    return true;
  }
  boot(on) { this.pressed = on; this.chipSelect(); }
  hold(ms) { this.boot(true); this.run(ms); this.boot(false); }
  touch(finger, ms = 1500) {
    this.in[1] = [];
    this.sensor.finger = finger; this.mcu.gpio[27].setInputValue(true);
    for (let t = 0; t < ms; t += 400) { if (this.hinting) this.hinting(); this.run(Math.min(400, ms - t)); }
    this.sensor.finger = 0; this.mcu.gpio[27].setInputValue(false);
    this.run(100);
    return this.in[1].filter(r => r[0] || r[2]).map(r => hex([r[0], r[2]])).join(" ");
  }
  // --- config protocol
  request(op, ...body) {
    const msg = [op, ...body.flat()];
    for (let pos = 0, seq = 0; pos < msg.length || !seq; seq++) {
      const r = new Uint8Array(64), first = !seq, n = Math.min(first ? 60 : 62, msg.length - pos);
      r[0] = first ? 0x80 : seq; r[1] = n + (first ? 2 : 0);
      if (first) { r[2] = msg.length & 255; r[3] = msg.length >> 8; }
      r.set(msg.slice(pos, pos + n), first ? 4 : 2);
      (this.outQ[1] ||= []).push(r); pos += n;
    }
    this.feed(1);
  }
  answer(op, ms = 3000) {
    let msg = [], want = 0, result;
    this.run(ms, () => {
      while (!result && this.in[1]?.length) {
        const r = this.in[1].shift();
        let d = [...r.slice(2, 2 + r[1])];
        if (r[0] & 0x80) { want = d[0] | d[1] << 8; msg = []; d = d.slice(2); }
        msg.push(...d);
        if (msg.length >= want && msg[0] === op) result = msg;
      }
      return !!result;
    });
    return result;
  }
  call(op, ...body) { this.request(op, ...body); const r = this.answer(op | 0x80); if (!r) throw new Error("no reply to command " + op); return r; }
}

const text = s => { const b = [...Buffer.from(s, "utf8")]; return [b.length, ...b]; };
const PASSWORD = "Ab1@ß";
const TYPED = "0204 0005 001e 4014 002d 0028";  // on a German keyboard, then Enter

function openSetup(b, finger) {
  b.boot(true); b.run(3200); b.boot(false);
  if (finger) { b.sensor.finger = finger; b.run(100); b.mcu.gpio[27].setInputValue(true); b.run(900); }
  const ok = b.enumerate(2500) && b.pid === 3;
  b.sensor.finger = 0; b.mcu.gpio[27].setInputValue(false);
  return ok;
}
function saveWithButton(b, press = true) {
  b.request(0x40);
  if (!b.answer(0xE1)) throw new Error("device did not ask for the button");
  if (press) { b.run(100); b.hold(150); }
  return b.answer(0xC0, press ? 3000 : 1500);
}
function provision(b) {
  if (!openSetup(b)) throw new Error("setup mode did not start");
  const hello = b.call(0x01, 3, Array.from({length: 32}, (_, i) => i));
  if (hello[1]) throw new Error("hello failed");
  const st = [b.call(0x30, 2, 0, 0, 0, 1, 0)[1], b.call(0x10, 255, 1, text("Windows"), text(PASSWORD))[1]];
  b.sensor.auto = 501;
  b.request(0x20, text("Index"));
  const enrolled = b.answer(0xA0, 8000);
  b.sensor.auto = 0; b.sensor.finger = 0;
  st.push(enrolled?.[1], b.call(0x21, 0, text("Index"), 0, new Array(8).fill(255))[1]);
  return st;
}

function mainScenario() {
  const sensor = new Sensor(0xA5);
  let b = new Board(sensor);
  check("starts and connects", b.enumerate());
  check("is only a keyboard", b.pid === 1 && b.interfaces.join() === "3/1/1", `${b.pid} ${b.interfaces}`);
  check("an empty device types nothing", b.touch(501, 700) === "");
  const st = provision(b);
  check("setup mode: config interface and drive, no keyboard", b.interfaces.join() === "3/0/0,8/6/80", b.interfaces.join());
  check("stores a password and enrols a finger", st.join() === "0,0,0,0", st.join());
  const before = hex(b.mcu.flash.subarray(0x1FE000, 0x200000));
  check("saving without the BOOT button does nothing", !saveWithButton(b, false) && hex(b.mcu.flash.subarray(0x1FE000, 0x200000)) === before);
  b.request(0x23);
  check("cancel is reported", b.answer(0xC0)?.[1] === 11);
  check("saving with the BOOT button works", saveWithButton(b)?.[1] === 0);

  const disk = readFileSync(diskPath);
  const scsi = (cdb, len, dir) => {
    b.in[2] = [];
    const c = Buffer.alloc(31); c.write("USBC"); c.writeUInt32LE(9, 4); c.writeUInt32LE(len, 8); c[12] = dir; c[14] = 10; Buffer.from(cdb).copy(c, 15);
    (b.outQ[2] ||= []).push(Uint8Array.from(c)); b.feed(2);
    b.run(1500, () => b.in[2].length && hex(b.in[2].at(-1).subarray(0, 4)) === "55534253");
    return b.in[2];
  };
  let same = true, detail = "";
  for (let lba = 0; lba < 64; lba += 8) {
    const r = scsi([0x28, 0, 0, 0, 0, lba, 0, 0, 8, 0], 4096, 0x80);
    const got = Buffer.concat(r.slice(0, -1)), want = disk.subarray(lba * 512, lba * 512 + 4096);
    if (got.equals(want) && r.at(-1)?.[12] === 0) continue;
    same = false;
    detail ||= `sector ${lba}: ${got.length} bytes, first difference at ${got.findIndex((x, i) => x !== want[i])}, status ${r.at(-1)?.[12]}`;
  }
  check("the drive serves the setup page byte for byte", same, detail);
  b.call(0x41);
  check("returns to being a keyboard", b.enumerate() && b.pid === 1);
  check("the enrolled finger types the exact password", (sensor.t[0] === 501) && b.touch(501) === TYPED, b.in[1]?.map(hex).join(" "));
  check("another finger types nothing", b.touch(777) === "");

  const flash = b.mcu.flash.slice();
  check("flash contains no readable password or name", !Buffer.from(flash).includes("Ab1@") && !Buffer.from(flash.subarray(0x1FE000, 0x200000)).includes("Windows"));
  check("only one copy of the vault remains", [0x1FE000, 0x1FF000].filter(o => Buffer.from(flash).toString("latin1", o, o + 4) === "FPK1").length === 1);
  check("watchdog stayed quiet", b.watchdogs === 0);

  b = new Board(sensor, flash);
  check("still works after a power cut", b.enumerate() && b.touch(501) === TYPED);
  const thief = new Sensor(0xA5);  // same serial, own finger, but not the secret
  thief.t[0] = 666;
  b = new Board(thief, flash);
  check("a swapped sensor types nothing", b.enumerate() && b.touch(666) === "");
}

function recoveryScenario() {
  const sensor = new Sensor(0x11);
  let b = new Board(sensor);
  b.enumerate();
  provision(b);
  check("saved", saveWithButton(b)?.[1] === 0);
  b.call(0x30, 2, 1, 2, 0, 4, 0);  // app mode, light only while a password field is selected
  check("saved again", saveWithButton(b)?.[1] === 0);
  b.call(0x41);
  check("app mode adds a receive-only interface", b.enumerate() && b.pid === 2 && b.interfaces.join() === "3/1/1,3/0/0", `${b.pid} ${b.interfaces}`);
  const hint = (place, field) => b.control(0x21, 9, 0x0200, 1, 8, [0x46, 0x4B, 2, place, field, 0, 0, 0]);
  check("types nothing while the app is not heard", b.touch(501) === "");
  hint(0, 0);
  check("types nothing outside a password field", b.touch(501) === "");
  hint(0, 2);
  check("types nothing into a text field", b.touch(501) === "");
  hint(0, 0); b.run(1400);
  check("the ring is dark outside password fields", sensor.ring === 0, sensor.ring);
  hint(0, 1); b.run(100);
  check("the ring lights up at a password field", sensor.ring === 4, sensor.ring);
  b.hinting = () => hint(0, 1);
  check("types into a password field", b.touch(501) === TYPED, b.in[1]?.map(hex).join(" "));
  b.hinting = null;
  b.boot(true); b.run(3200); b.boot(false);
  sensor.finger = 777; b.mcu.gpio[27].setInputValue(true); b.run(1200);
  sensor.finger = 0; b.mcu.gpio[27].setInputValue(false); b.run(200);
  check("BOOT plus a strange finger does not open setup", b.pid === 2 && !b.attached);
  b.hold(10400);
  b.run(1500);
  check("BOOT held for 10 seconds erases passwords and fingers", b.mcu.flash.subarray(0x1FE000, 0x200000).every(x => x === 255) && sensor.t.every(x => !x));
  check("watchdog stayed quiet", b.watchdogs === 0);
}

function entropyScenario() {
  const b = new Board(new Sensor(0x22), null, () => 1);  // oscillator stuck at 1
  check("starts with a broken random source", b.enumerate());
  b.boot(true); b.run(3200); b.boot(false);
  check("refuses setup instead of making weak keys", !b.enumerate(2500) && b.mcu.flash.subarray(0x1FE000, 0x200000).every(x => x === 255));
  b.rosc = () => Math.random() < 0.5 ? 1 : 0;
  check("the same steps open setup once the source is healthy", openSetup(b));
}

const t0 = Date.now();
try { ({main: mainScenario, recovery: recoveryScenario, entropy: entropyScenario})[scenario](); }
catch (e) { console.log("FAIL", e.stack); failures++; }
console.log(`${scenario}: ${failures ? failures + " failure(s)" : "passed"} in ${((Date.now() - t0) / 1000).toFixed(0)} s`);
process.exit(failures ? 1 : 0);
