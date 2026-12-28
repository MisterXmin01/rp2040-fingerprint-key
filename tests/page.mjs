// Drives the real setup page in headless Chrome against the real session code.
// node tests/page.mjs CHROME HOST_DEVICE SETUP_HTML [SCREENSHOT_DIR]
import {spawn} from "node:child_process";
import {mkdtempSync, rmSync, writeFileSync} from "node:fs";
import {tmpdir} from "node:os";
import {join, resolve} from "node:path";
import {pathToFileURL} from "node:url";
import {createInterface} from "node:readline";

const [chrome, device, page, shots] = process.argv.slice(2);
const port = 9400 + process.pid % 500, profile = mkdtempSync(join(tmpdir(), "fkpage-"));
const sleep = ms => new Promise(r => setTimeout(r, ms));
const flags = ["--headless=new", `--remote-debugging-port=${port}`, "--no-first-run", "--lang=de-DE", "--accept-lang=de-DE,de", "--window-size=900,1250", `--user-data-dir=${profile}`];
if (process.env.CI) flags.push("--no-sandbox");
const browser = spawn(chrome, [...flags, "about:blank"], {stdio: "ignore"});
const dev = spawn(resolve(device), {stdio: ["pipe", "pipe", "inherit"]});
let failures = 0;
const check = (name, ok, extra = "") => { console.log(`${ok ? "ok  " : "FAIL"} ${name} ${ok ? "" : extra}`); if (!ok) failures++; };

try {
  let target;
  for (let i = 0; i < 80 && !target; i++) {
    await sleep(150);
    try { target = (await (await fetch(`http://127.0.0.1:${port}/json`)).json()).find(t => t.type === "page"); } catch {}
  }
  const ws = new WebSocket(target.webSocketDebuggerUrl);
  await new Promise(r => { ws.onopen = r; });
  let id = 0; const wait = {}, requests = [], problems = [];
  let saved = [], savedDone;
  ws.onmessage = e => {
    const m = JSON.parse(e.data);
    if (m.id) return wait[m.id]?.(m);
    if (m.method === "Runtime.bindingCalled") dev.stdin.write(m.params.payload + "\n");
    if (m.method === "Network.requestWillBeSent") requests.push(m.params.request.url);
    if (m.method === "Runtime.exceptionThrown") problems.push(m.params.exceptionDetails.exception?.description);
  };
  const cdp = (method, params = {}) => new Promise(r => { wait[++id] = r; ws.send(JSON.stringify({id, method, params})); });
  const js = async expression => {
    const m = await cdp("Runtime.evaluate", {expression, awaitPromise: true, returnByValue: true, userGesture: true});
    if (m.result.exceptionDetails) throw new Error(m.result.exceptionDetails.exception?.description || "eval failed");
    return m.result.result.value;
  };
  createInterface({input: dev.stdout}).on("line", l => {
    if (l.startsWith("#")) { saved.push(l); if (l.startsWith("# end")) savedDone(); }
    else js(`__fromDevice("${l}")`);
  });
  const flash = () => new Promise(r => { saved = []; savedDone = () => r(saved.join("\n")); dev.stdin.write("?\n"); });
  const until = async (expr, what) => {
    for (let i = 0; i < 100; i++) { if (await js(expr)) return; await sleep(50); }
    throw new Error("timed out: " + what);
  };
  const click = sel => js(`document.querySelector(${JSON.stringify(sel)}).click()`);
  const type = async (sel, text) => { await js(`(e=>{e.value="";e.focus()})(document.querySelector(${JSON.stringify(sel)}))`); await cdp("Input.insertText", {text}); };
  const shot = async name => { if (shots) writeFileSync(join(shots, name + ".png"), Buffer.from((await cdp("Page.captureScreenshot")).result.data, "base64")); };

  await cdp("Runtime.enable"); await cdp("Page.enable"); await cdp("Network.enable");
  await cdp("Runtime.addBinding", {name: "__toDevice"});
  await cdp("Page.addScriptToEvaluateOnNewDocument", {source: `
    const L = {};
    const fake = {opened: false, async open() { this.opened = true; }, addEventListener(t, f) { L[t] = f; },
      async sendReport(id, b) { __toDevice([...b].map(x => x.toString(16).padStart(2, "0")).join("")); }};
    window.__filters = null;
    window.__fromDevice = h => L.inputreport({data: new DataView(Uint8Array.from(h.match(/../g), x => parseInt(x, 16)).buffer)});
    Object.defineProperty(Navigator.prototype, "hid", {value: {addEventListener() {}, async requestDevice(o) { window.__filters = o.filters; return [fake]; }}});`});
  await cdp("Page.navigate", {url: pathToFileURL(resolve(page)).href});
  await until(`document.readyState === "complete" && !!document.querySelector("#connect").onclick`, "page load");
  await shot("1-start");

  await click("#connect");
  await until(`!document.querySelector("#app").hidden && document.querySelector("#layout").value === "2"`, "connect");
  check("connects and preselects the German layout", true);
  check("asks only for this device", await js(`JSON.stringify(__filters)`) === `[{"vendorId":4617,"productId":3,"usagePage":65280}]`);

  const PW = "Grüße^Zy@{1}|\\~€", MASTER = "correct horse battery";
  await click("#addEntry");
  await type("#eLabel", "Windows sign-in"); await type("#eSecret", PW);
  check("password field is masked", await js(`getComputedStyle(eSecret).webkitTextSecurity`) === "disc");
  check("password field is invisible to password managers", await js(`eSecret.type === "text" && eSecret.autocomplete === "off" && !eSecret.spellcheck && !document.querySelector("form")`));
  await shot("2-add-password");
  await click("#eOk"); await until(`document.querySelectorAll("#entries li").length === 1`, "add entry");
  check("password field is cleared", await js(`eSecret.value`) === "");

  await click("#addEntry"); await type("#eLabel", "Bad"); await type("#eSecret", "日本"); await click("#eOk");
  await until(`eErr.textContent.includes("keyboard layout")`, "layout error");
  check("refuses characters the layout cannot type", true);
  await js(`dEntry.close()`);

  await click("#save");
  check("refuses to save without a finger", (await js(`document.querySelector("#status").textContent`)).includes("Enrol at least one"));
  await click("#addFinger"); await type("#fLabel", "Right index <b>x</b>"); await js(`m0.value = "0"`); await click("#fOk");
  await until(`document.querySelectorAll("#fingers li").length === 1 && fingers.textContent.includes("Windows sign-in")`, "enrol");
  check("enrols a finger and assigns the password", true);
  check("labels are shown as text, not HTML", await js(`!fingers.querySelector("b")`));
  await click("#save"); await until(`document.querySelector("#status").textContent === "Everything is saved"`, "save");
  let f = await flash();
  check("the exact password reached the vault", f.includes(`entry 0 flags 1 status 0 secret ${PW}\n`) && f.includes("layout 2 finger0 types 0"), f);

  await js(`document.querySelector("#btButtons button").click()`);
  await until(`btText.textContent.startsWith("Paired")`, "pairing");
  check("shows the number to compare and pairs", await js(`wNumber.textContent`) === "012 345");
  await js(`dWait.showModal()`); await shot("6-pairing"); await js(`dWait.close()`);
  await js(`document.querySelectorAll("#btButtons button")[1].click()`);
  await until(`btText.textContent.startsWith("Off")`, "forget");
  check("forgets the paired device", true);

  await js(`document.querySelector("#passButtons button").click()`);
  await type("#pOne", "too short"); await click("#pOk"); await until(`pErr.textContent.includes("14")`, "short passphrase");
  await type("#pOne", "five random words go here"); await type("#pTwo", "five random words go here"); await click("#pOk");
  await until(`passText.textContent.startsWith("Unlocked")`, "passphrase set");
  await click("#addEntry"); await type("#eLabel", "Bitwarden"); await type("#eSecret", MASTER); await js(`eProt.checked = true`); await click("#eOk");
  await until(`document.querySelectorAll("#entries li").length === 2`, "protected entry");
  await js(`modeApp.checked = true, modeApp.onchange(), lShow.value = "2", lShow.onchange(), 0`);
  await until(`fingers.textContent.includes("Password fields:") && state.light[0] === 2 && state.options === 3`, "app mode on");
  check("app mode and light settings are stored", await js(`signin.checked && !signinRow.hidden && !lMore.hidden`));
  await js(`document.querySelector("#fingers button").click()`); await js(`m2.value = "1"`);
  await shot("3-finger"); await click("#fOk"); await until(`fingers.textContent.includes("Bitwarden: Bitwarden")`, "context rule");
  await shot("4-overview");
  await cdp("Emulation.setEmulatedMedia", {features: [{name: "prefers-color-scheme", value: "dark"}]}); await shot("5-dark");
  await click("#save"); await until(`document.querySelector("#status").textContent === "Everything is saved"`, "save 2");
  f = await flash();
  check("protected password is stored", f.includes(`entry 1 flags 5 status 0 secret ${MASTER}`), f);

  check("no password is left anywhere in the page", await js(`!document.documentElement.outerHTML.includes("horse") && ![...document.querySelectorAll("input")].some(i => /horse|Gr/.test(i.value))`));
  check("nothing in browser storage", await js(`(() => { try { return localStorage.length + sessionStorage.length === 0 && !document.cookie; } catch { return true; } })()`));
  check("the page cannot reach the network", await js(`fetch("https://example.com").then(() => false, () => true)`));
  const outside = requests.filter(u => !u.startsWith("file:") && u !== "https://example.com/");
  check("the page requested nothing else", outside.length === 0, outside.join());
  await js(`leave.click()`); await until(`!start.hidden && app.hidden`, "leave");
  check("no script errors", problems.length === 0, problems.join());
} catch (e) { console.log("FAIL " + e.message); failures++; }
finally {
  dev.kill(); browser.kill(); await sleep(700);
  try { rmSync(profile, {recursive: true, force: true}); } catch {}
}
console.log(failures ? `${failures} failure(s)` : "page test passed");
process.exit(failures ? 1 : 0);
