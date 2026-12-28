// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// The setup page in a real browser, with a small server in place of the StackChan.
// npm install playwright && npx playwright install chromium && node tests/setup_page/setup_page_test.js
const { chromium } = require("playwright");
const fs = require("fs");
const http = require("http");
const path = require("path");

const PAGE = path.join(__dirname, "../../main/tara/device/setup_page.html");
const LANGUAGES = {
  de: { saved: "Gespeichert", key: "Schlüssel" },
  en: { saved: "Saved", key: "key" },
  fr: { saved: "Enregistré", key: "clé" },
  es: { saved: "Guardado", key: "clave" },
  "pt-PT": { saved: "Guardado", key: "chave" },
  "pt-BR": { saved: "Salvo", key: "chave" },
};
// The texts and choices come from the device, here from the same sources
const source = file => fs.readFileSync(path.join(__dirname, "../../main/tara", file), "utf8");
const TEXTS = Object.fromEntries([...source("core/texts.def").matchAll(/^X\((\w+), (.*)\)$/gm)].map(m => [m[1], JSON.parse(`[${m[2]}]`)]));
const LABELS = [...source("device/setup_settings.cpp").match(/#define LABELS\(X\)([^]*?)\n\n/)[1].matchAll(/X\((\w+)\)/g)].map(m => m[1]);
const SET = {
  model: "gpt-a", search: "gpt-b", voice: "marin", volume: 60, mic: 1, mic_by: 0, listen: 5, spoken: -1, wake: 0, wake_level: 1, idle: 2, no_dim: 1, no_off: 1, to_base: 1,
  reactions: true, dim_after: 75, off_after: 300, receive: true, by_sender: false, tone: true, note_volume: 70, leds: true, on_card: false,
  cam_by: 0, cam_timer: 0, cam_delay: 10, cam_sound: true, cam_effect: 0, cam_light: 0,
  move: false, dark: true, bright: 75, dim: 20, turn: 0, tilt: 10, base_menu: false, ntp: true, zone: "Europe/Berlin",
  sounds: true, sound_volume: 70, hidden: 0, servers: "ntp.example,time.example,third.example", day: "2026-03-04", time: "05:06",
};
const DATA = {
  servers: "ntp.example,time.example,third.example",
  models: [["gpt-a", "$10/$20"], ["gpt-c", "$32/$64"]], searches: [["gpt-b", "$1/$5"]], voices: ["marin", "cedar"],
  languages: ["Deutsch", "English", "Français", "Español", "Português (PT)", "Português (BR)"], zones: ["UTC", "Europe/Berlin", "Asia/Tokyo"],
  dim_steps: [10, 30, 60, 120, 300, 600, -1], off_steps: [60, 120, 300, 600, 1800, 3600, -1],
  device: { wifi: "Example <b>", rssi: -55, ip: "192.0.2.77", asks: true, version: "1.2.3" },
  notify: "http://192.0.2.77:8080/notify",
  notify_key: "abcdefghijkmnpqrstuvwxyz",
  ha_url: "http://ha.example:8123",
  printer: "192.0.2.50:7125",
  max: 12,
  rooms: [["Office", "First floor"], ["Kitchen", ""]],
  devices: [["light.office", "Office </script>", 0], ["switch.a", "", 0], ["light.new"]],
  keys: { ha_token: "ab12", openai: "", printer_key: null },
};
// 17 lights and 3 covers, two thirds of them in a room, and the light already chosen
const ENTITIES = {
  rooms: [["Kitchen", "Ground floor"], ["Office <b>", "First floor"]],
  devices: [...Array(20)].map((_, i) => [(i < 17 ? "light.l" : "cover.l") + i, "Lamp " + i].concat(i % 3 < 2 ? [i % 3] : []))
    .concat([["light.office", "Office new", 1]]),
};

// What the StackChan recognizes for the printer, and everything the printer reports
const SAMPLE = JSON.parse(fs.readFileSync(path.join(__dirname, "../printer/samples/enclosed.json"), "utf8")).status;
Object.assign(SAMPLE.result.status, { "gcode_macro PARK": {}, "gcode_macro _HIDDEN": {} });
const PRINTER = {
  auto: { h: ["extruder"], v: [["heater_bed", "temperature", "t", "", 1], ["temperature_sensor chamber", "temperature", "t", "", 2]],
    source: "spoolman", spoolman: true, l: "neopixel case_light" },
  reply: SAMPLE,
};

let failed = 0;
function check(what, ok) {
  console.log(ok ? "ok    " : "FAILED", what);
  if (!ok) failed++;
}

async function run(browser, language) {
  console.log("== " + language);
  const texts = LANGUAGES[language];
  // Like the StackChan: what was saved is there when loading again
  const stored = { ...SET, language: Object.keys(LANGUAGES).indexOf(language) };
  const html = () => {
    const labels = Object.fromEntries(LABELS.map(name => [name, TEXTS[name][stored.language]]));
    return fs.readFileSync(PAGE, "utf8").replace("{{lang}}", Object.keys(LANGUAGES)[stored.language])
      .replace("{{data}}", () => JSON.stringify({ ...DATA, set: stored, labels }).replace(/</g, "\\u003c"));
  };
  const posts = [];
  let error = null, dropped = [];
  const memory = { apps: [258048, 21504], content: [[1, "printers", 1, 700], [2, "devices", 12, 4300], [3, "notes", 0, 90], [4, "", 0, 120]], card: "none" }, folders = { list: [["StackChan", 0, "files", 3, 153600], ["Messages", 1, "notes", 1, 5120], ["Camera", 1, "photos", 2, 148480], ["Urlaub <b>", 0, "files", 1234, 3221225472, true]] };
  const server = http.createServer((request, response) => {
    let body = "";
    request.on("data", part => body += part).on("end", () => {
      if (request.url == "/123456/save") {
        posts.push(JSON.parse(body));
        response.statusCode = error ? 400 : 200;
        if (!error) Object.assign(stored, posts.at(-1).set, { clock: undefined });
        response.end(JSON.stringify(error ? { error } : { dropped, day: stored.day, time: stored.time, ...(stored.receive && !(stored.hidden & 8) ? { notify: DATA.notify, notify_key: DATA.notify_key } : {}) }));
      } else if (request.url == "/123456/storage/format") {
        Object.assign(memory, { card: "formatting", space: undefined, posted: request.method });
        response.end(JSON.stringify(memory));
      } else if (request.url == "/123456/storage") {
        response.end(JSON.stringify(memory));
      } else if (request.url == "/123456/storage/folders") {
        response.end(JSON.stringify(folders));
      } else if (request.url == "/123456/entities") {
        response.end(JSON.stringify(ENTITIES));
      } else if (request.url == "/123456/printer") {
        response.end(JSON.stringify(PRINTER));
      } else {
        response.setHeader("content-type", "text/html");
        response.end(html());
      }
    });
  });
  await new Promise(done => server.listen(0, "127.0.0.1", done));

  const page = await browser.newPage({ viewport: { width: 390, height: 844 }, hasTouch: true });
  const errors = [];
  page.on("pageerror", e => errors.push(e.message));
  const text = selector => page.textContent(selector);
  const count = selector => page.locator(selector).count();
  const save = async () => {
    const before = posts.length;
    await page.click("#save");
    await page.waitForFunction(() => document.querySelector("#msg").textContent);
    return posts[before];
  };

  await page.goto(`http://127.0.0.1:${server.address().port}/123456`);
  check("a name cannot end the script", (await text("#chosen")).includes("Office </script>"));
  check("the keys themselves are not on the page", await page.inputValue("#ha_token") == "");

  const tabs = () => page.locator("section:not([hidden])").evaluateAll(l => l.map(e => e.id).join());
  check("one tab at a time, the assistant first", await tabs() == "ai_box" && await count("[role=tab]:not([hidden])") == 5 && await count("#menu button") == 5);
  // The dot is set after the event
  const dots = async () => {
    await page.evaluate(() => new Promise(done => setTimeout(done, 20)));
    return page.evaluate(() => [...document.querySelectorAll("[role=tab].changed")].map(e => e.id.slice(4)).join() + "/"
      + [...document.querySelectorAll("#menu button")].map((b, i) => b.classList.contains("changed") ? i : "").join(""));
  };
  check("no dot as long as nothing is changed", await dots() == "/");
  await page.fill("#openai", "sk-new");
  await page.selectOption("#set_mic select", "2");
  check("a dot at a changed key and setting", await dots() == "ai/0");
  await page.fill("#openai", "");
  check("still one while the setting is changed", await dots() == "ai/0");
  await page.selectOption("#set_mic select", `${SET.mic}`);
  check("none after changing it back", await dots() == "/");
  await page.evaluate(() => $("set_app1").querySelector("input").click());
  check("a switch per app marks only its own", await dots() == "printer/0");
  await page.evaluate(() => { $("set_app1").querySelector("input").click(); $("set_off3").querySelector("input").click(); });
  check("under Display too", await dots() == "notes/0");
  await page.evaluate(() => $("set_off3").querySelector("input").click());
  const address = await page.inputValue("#printer");
  await page.evaluate(() => { $("printer").value += "1"; $("printer").dispatchEvent(new Event("input", { bubbles: true })); });
  await page.evaluate(() => { const box = $("set_dark").querySelector("input"); box.click(); });
  check("in every area", await dots() == "printer,display/01");
  await page.evaluate(value => { $("printer").value = value; $("set_dark").querySelector("input").click(); }, address);
  check("none again", await dots() == "/");
  await page.fill("#openai", "");
  await page.keyboard.press("Shift+Tab");
  await page.locator("#tab_ai").focus();
  await page.keyboard.press("ArrowLeft");
  check("with the arrow keys", await tabs() == "notes_box" && await page.evaluate(() => document.activeElement.id) == "tab_notes");
  check("example with a sender", JSON.parse((await text("#example_sender")).match(/-d "(.*)" http/)[1].replaceAll('\\"', '"')).sender);
  await page.reload();
  check("the tab stays open when loading again", await tabs() == "notes_box");
  check("nothing is wider than the screen", await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth));
  await page.click("#tab_home");

  await page.click("#load");
  await page.waitForSelector("#found .row", { state: "attached" });
  check("all devices loaded", await count("#found .row") == 21);
  const noRoom = await page.evaluate(() => t.noRoom);
  check("chosen devices sorted into the new rooms",
    (await page.locator("#chosen h3").allTextContents()).join("|") == "Office <b> · First floor|" + noRoom);
  check("rooms are closed", await count("#found details[open]") == 0);

  await page.fill("#filter", "kitchen");
  check("search by room", await count("#found .row") == 7);
  await page.fill("#filter", "");
  await page.click("#found summary");
  await page.locator("#found input").first().click();
  check("a room stays open", await count("#found details[open]") == 1);

  await page.fill("#filter", "Lamp 1");
  for (let left = await count("#found input:not(:checked)"); left; left--) await page.locator("#found input:not(:checked)").first().click();
  check("upper limit", await text("#count") == "12/12" && (await text("#msg")).includes("12"));
  await page.fill("#filter", "");
  await page.click("#suggest");
  check("the suggestion ends at the limit", await text("#count") == "12/12");

  // Pages for Home Assistant: the rooms are known since the devices were loaded
  check("without pages of one's own nothing is stored", JSON.stringify(posts.at(-1).home) == "[]");
  await page.click("#design");
  await page.waitForSelector("#ha:not([hidden])");
  const homeTitles = () => page.locator("#ha_pages button").allTextContents().then(l => l.map(x => x.replace(/^\d+\s+/, "")).join("|"));
  const [all, favorites] = await page.evaluate(() => [t.haAll, t.haFavorites]);
  const homeRooms = await page.evaluate(() => byRoom(devices).flatMap(([room, l]) => Array(Math.ceil(l.length / 6)).fill(room < 0 ? t.noRoom : rooms[room][0])));
  check("nothing is preselected for inserting", await page.inputValue("#ha_pages select") == "");
  check("favourites, rooms and the list are suggested", await homeTitles() == [favorites, ...homeRooms, all].join("|") && await page.isDisabled("#ha_reset"));
  check("the choice for the printer is not touched before loading", posts.at(-1).layout === undefined);
  await page.click("#tab_printer");
  await page.click("#values");
  await page.waitForSelector("#pr:not([hidden])");
  const titles = () => page.locator("#pages button").allTextContents().then(l => l.map(x => x.replace(/^\d+\s+/, "")).join("|"));
  const names = await page.evaluate(() => t.prPages);
  check("four pages are suggested", await titles() == [names.j, names.h, names.f, names.a].join("|") && await page.isDisabled("#reset"));
  const field = i => page.locator(`#screen [data-at="${i}"]`);
  const row = name => page.locator("#found_v .row").filter({ hasText: name }).first();
  // Not below the picture, which stays at the upper edge
  const click = async (where, i) => {
    const at = i === undefined ? where : where.nth(i);
    await at.evaluate(e => e.scrollIntoView({ block: "center" }));
    await at.click();
  };
  const open = i => click(page.locator("#pages button"), i);
  const slots = () => page.evaluate(() => choice().p?.[pr.open]);
  // With a mouse or, on the phone, with a finger
  const cdp = await page.context().newCDPSession(page);
  const drag = async (from, to, touch) => {
    await from.evaluate(e => e.scrollIntoView({ block: "center" }));
    const middle = b => [b.x + b.width / 2, b.y + b.height / 2];
    const a = middle(await from.boundingBox()), b = Array.isArray(to) ? to : middle(await to.boundingBox());
    const steps = [1, 2, 3, 4].map(i => [a[0] + (b[0] - a[0]) * i / 4, a[1] + (b[1] - a[1]) * i / 4]);
    if (!touch) {
      await page.mouse.move(...a);
      await page.mouse.down();
      for (const p of steps) await page.mouse.move(...p);
      await page.mouse.up();
    } else {
      const send = (type, points) => cdp.send("Input.dispatchTouchEvent", { type, touchPoints: points.map(([x, y]) => ({ x, y })) });
      await send("touchStart", [a]);
      for (const p of steps) await send("touchMove", [p]);
      await send("touchEnd", []);
    }
    await page.waitForTimeout(20);
  };

  const tile = i => page.locator(`#ha_screen [data-at="${i}"]`);
  const device = i => page.locator("#ha_list .row").nth(i);
  const homeSlots = () => page.evaluate(() => [...ha.pages[ha.open].fields]);
  const ids = await page.evaluate(() => sorted().map(d => d.id));
  await page.click("#tab_home");
  await drag(tile(5), page.locator("#ha_url"));
  check("a device dragged out of the picture", (await homeSlots())[5] === "");
  await drag(device(0), tile(5));
  check("a device dragged into a field", (await homeSlots())[5] == ids[0]);
  await drag(device(1).locator(".grip"), tile(4), true);
  check("with a finger", (await homeSlots())[4] == ids[1]);
  await drag(tile(4), tile(5));
  check("two devices change places", (await homeSlots())[4] == ids[0] && (await homeSlots())[5] == ids[1]);
  await click(device(2));
  await click(tile(3));
  check("tapped: first the device, then the field", (await homeSlots())[3] == ids[2]);
  await page.fill("#ha_title", "Mine");
  await click(tile(0));
  await click(page.locator("#ha_edit .buttons button"));
  if (process.env.SHOTS) await page.locator("#home_box").screenshot({ path: path.join(process.env.SHOTS, `home_${language}.png`) });
  const tileIcons = () => page.evaluate(() => [...ha.pages[ha.open].icons]);
  await click(tile(4));
  check("no icon at first", await page.locator("#ha_edit .icons [aria-pressed=true]").getAttribute("class") == "none" && await tile(4).locator("svg").count() == 0);
  await click(page.locator("#ha_edit .icons button"), 12);
  check("an icon for a tile", (await tileIcons())[4] == 12 && await tile(4).locator("svg").count() == 1
    && await page.locator("#ha_edit .icons [aria-pressed=true]").count() == 1);
  if (process.env.SHOTS) await page.locator("#home_box").screenshot({ path: path.join(process.env.SHOTS, `home_icons_${language}.png`) });
  const captions = () => page.evaluate(() => [...ha.pages[ha.open].captions]);
  const original = await page.getAttribute("#ha_caption", "placeholder");
  await page.fill("#ha_caption", 'Desk "left"');
  check("a caption of its own", original && (await tile(4).textContent()).startsWith('Desk "left"') && !(await tile(4).textContent()).includes(original));
  if (process.env.SHOTS) await page.locator("#home_box").screenshot({ path: path.join(process.env.SHOTS, `home_caption_${language}.png`) });
  await drag(tile(4), tile(5));
  check("the caption moves with its device", (await captions())[5] == 'Desk "left"' && !(await captions())[4]);
  check("it is sent with its device", await page.evaluate(() => { const v = homeChoice()[ha.open][6]; return Array.isArray(v) && v[0] % 1000 > 0 && v[1] == 'Desk "left"' }));
  await page.fill("#ha_caption", " ");
  check("an empty caption brings back the name", (await tile(5).textContent()).startsWith(await page.getAttribute("#ha_caption", "placeholder")));
  check("the icon moves with its device", (await tileIcons())[5] == 12 && !(await tileIcons())[4]);
  check("it is sent with the number of the device", await page.evaluate(() => homeChoice()[ha.open][6] == 12000 + sorted().findIndex(d => d.id == ha.pages[ha.open].fields[5]) + 1));
  await drag(tile(4), tile(5));
  await click(page.locator("#ha_edit .icons button"), 0);
  await click(tile(4));
  await click(page.locator("#ha_edit .icons button"), 0);
  check("back to no icon", (await tileIcons()).every(x => !x));
  await click(tile(4));
  const offered = () => page.locator("#ha_list .row").allTextContents(), every = (await offered()).length;
  await page.fill("#filter_ha", ids[1].split(".").reverse().join(" "));
  check("devices found by several words", (await offered()).length < every && (await offered()).some(x => x.includes(ids[1])));
  await page.fill("#filter_ha", "no such thing");
  check("no device found", await page.locator("#ha_list .row").count() == 0 && await page.isVisible("#ha_list small"));
  await page.fill("#filter_ha", "");
  await page.locator("#ha_pages select").selectOption("empty");
  check("an empty page is inserted", (await homeSlots()).every(x => !x) && await tile(0).textContent() == "+");
  // Layouts of a page, in the order of the keys: 1, 2, 2, 3, 3, 4 and 6 tiles
  const layout = async i => { await click(page.locator("#ha_edit .layouts button"), i); };
  const lost = () => page.locator("#layout_lost li").count();
  await layout(3);
  check("a page with three tiles", (await homeSlots()).length == 3 && await page.locator("#ha_edit .layouts [aria-pressed=true]").count() == 1);
  await drag(device(0), tile(0));
  await drag(device(1), tile(2));
  await click(page.locator("#ha_edit .icons button"), 5);
  if (process.env.SHOTS) await page.locator("#home_box").screenshot({ path: path.join(process.env.SHOTS, `home_layout_${language}.png`) });
  await layout(1);
  check("a device moves to a free tile with its icon", !await page.isVisible("#ask_layout") && JSON.stringify(await homeSlots()) == JSON.stringify([ids[0], ids[1]])
    && (await tileIcons())[1] == 5);
  await layout(0);
  check("asked before a device leaves the page", await page.isVisible("#ask_layout") && await lost() == 1 && (await homeSlots()).length == 2);
  if (process.env.SHOTS) await page.screenshot({ path: path.join(process.env.SHOTS, `ask_layout_${language}.png`) });
  await page.locator("#ask_layout button").nth(1).click();
  check("cancelled: nothing changes", (await homeSlots()).length == 2);
  await layout(0);
  await page.locator("#ask_layout button").nth(0).click();
  await page.waitForFunction(() => ha.pages[ha.open].fields.length == 1);
  check("confirmed: only the first one stays", JSON.stringify(await homeSlots()) == JSON.stringify([ids[0]])
    && await page.evaluate(id => devices.some(d => d.id == id) && JSON.stringify(homeChoice()[ha.open]) == JSON.stringify([["", 1], sorted().findIndex(d => d.id == ha.pages[ha.open].fields[0]) + 1]), ids[1]));
  await layout(6);
  check("back to six tiles", (await homeSlots()).length == 6 && await page.evaluate(() => homeChoice()[ha.open][0] === ""));
  await click(page.locator("#ha_drop"));
  await drag(page.locator("#ha_pages button").last(), page.locator("#ha_pages button").first());
  check("the list is dragged to the front", (await homeTitles()).startsWith(all + "|Mine|"));
  check("no search on the page with all rooms", !await page.isVisible("#filter_ha"));
  const kept = await page.evaluate(() => JSON.stringify([devices, ha.pages]));
  await page.click("#clear");
  check("all devices removed", await page.evaluate(() => !devices.length && ha.pages.every(p => p.list || p.fields.every(x => !x)))
    && !await page.isVisible("#clear") && await dots() != "/");
  await page.evaluate(k => { [devices, ha.pages] = JSON.parse(k); show(); }, kept);
  const gone = ids[2];
  await page.locator("#chosen button").nth(2 * 2 + 1).click();
  const home = await page.evaluate(() => homeChoice());
  check("a removed device leaves its field, the others keep their numbers", await count("#chosen .row") == 11
    && !await page.evaluate(id => ha.pages.some(p => p.fields?.includes(id)), gone)
    && home[0] === 0 && JSON.stringify(home[1]) == JSON.stringify(["Mine", 0, ...home[1].slice(2, 4), 0, 1, 2]));

  await page.click("#tab_printer");
  await drag(row("heater_bed · "), field(0));
  check("a value dragged into the first field", JSON.stringify(await slots()) == JSON.stringify(["j", ["heater_bed", "temperature", "t", ""], "layer", "elapsed", "left", "end"]));
  await drag(field(0), field(4));
  check("two fields change places", (await slots())[1] == "end" && (await slots())[5][0] == "heater_bed");
  await drag(field(0), page.locator("#printer"));
  check("dragged out of the picture", (await slots())[1] === "");
  await click(field(0));
  await click(row(await page.evaluate(() => t.prItems.speed)));
  check("tapped: first the field, then the value", (await slots())[1] == "speed");
  if (process.env.SHOTS) await page.locator("#printer_box").screenshot({ path: path.join(process.env.SHOTS, `printer_${language}_job.png`) });

  await open(1);
  check("names of the recognized readings", (await field(4).textContent()).includes(await page.evaluate(() => t.prRoles[1])));
  await drag(field(4), field(1));
  check("a reading does not fit among the heads", (await text("#msg")) == await page.evaluate(() => t.prNoFit) && (await slots())[2] === "");
  await page.fill("#filter_v", "bme280");
  await page.waitForTimeout(20);
  check("search in all values", await count("#found_v .row") == 2);
  await drag(row("humidity").locator(".grip"), field(6), true);
  check("dragged with a finger", (await slots())[7]?.[1] == "humidity");
  await page.fill("#name_f", "Humidity");
  check("the name appears in the picture", (await field(6).textContent()).includes("Humidity"));
  await page.fill("#filter_v", "");
  if (process.env.SHOTS) await page.locator("#printer_box").screenshot({ path: path.join(process.env.SHOTS, `printer_${language}.png`) });

  await open(2);
  await page.fill("#filter_v", "filament_detected");
  await click(row("filament_detected"));
  await click(field(1));
  check("part of a spool", JSON.stringify((await slots())[2]) == JSON.stringify(["", "", "", "", "filament_switch_sensor runout|filament_detected", 0]));
  await page.fill("#filter_v", "");

  await open(3);
  check("hidden macros are not offered", await row("PARK").count() == 1 && await row("_HIDDEN").count() == 0);
  await drag(row("PARK"), field(2));
  await click(field(0));
  await page.selectOption("#edit select", "output_pin enabled_pin");
  await click(page.locator("#edit .icons button"), 3);
  await click(field(2));
  await click(page.locator("#edit .icons button"), 41);
  check("icons for keys", JSON.stringify([(await slots())[1], (await slots())[3]]) == JSON.stringify([["light", "", 3], ["gcode_macro PARK", "", 41]])
    && await page.locator("#screen svg").count() == 2);
  check("read back unchanged", await page.evaluate(() => JSON.stringify(unpacked([choice().p[pr.open]])[0].fields.map(f => f && [f.k, f.o || f.id, f.n || "", f.icon || 0]))
    == JSON.stringify(pr.pages[pr.open].fields.map(f => f && [f.k, f.o || f.id, f.n || "", f.icon || 0]))));
  if (process.env.SHOTS) await page.locator("#printer_box").screenshot({ path: path.join(process.env.SHOTS, `printer_icons_${language}.png`) });
  await click(page.locator("#edit .icons button"), 0);
  check("the usual icon again", (await slots())[3] == "gcode_macro PARK");
  await drag(field(0), field(1));
  check("the icon moves with its key", (await slots())[2]?.[2] == 3);
  await drag(field(0), field(1));

  await page.locator("#pages select").selectOption("r");
  check("a page is inserted behind the open one", (await titles()).endsWith("|" + names.r) && await count("#screen .empty") == 10);
  await drag(page.locator("#pages button").nth(4), page.locator("#pages button").nth(0));
  check("a page is dragged to the front", (await titles()).startsWith(names.r + "|" + names.j));
  await drag(page.locator("#pages button").nth(0), page.locator("#pages button").nth(1), true);
  check("with a finger, too", (await titles()).startsWith(names.j + "|" + names.r));
  await page.click("#drop");
  check("a page is removed", await titles() == [names.j, names.h, names.f, names.a].join("|"));
  await page.click("#earlier");

  error = "home";
  await page.evaluate(() => say(""));
  await save();
  check("an error opens its tab", await tabs() == "home_box");
  error = "key";
  await page.click("#tab_ai");
  await page.fill("#openai", "sk test");
  await page.evaluate(() => say(""));
  await save();
  check("an error is explained", (await text("#msg")).toLowerCase().includes(texts.key.toLowerCase()));

  error = null;
  dropped = ["ha_token"];
  await page.evaluate(() => say(""));
  await save();
  await page.waitForFunction(() => document.querySelector("#msg").textContent == t.dropped);
  check("a deleted key is reported and missing", await tabs() == "home_box" && await count("#erase_ha_token[hidden]") == 1 &&
    await page.getAttribute("#ha_token", "placeholder") == await page.evaluate(() => t.none) && await page.isEnabled("#save"));

  dropped = [];
  await page.evaluate(() => say(""));
  const before = posts.length;
  await page.click("#tab_ai");
  await page.fill("#openai", "sk test");
  await page.click("#keep");
  await page.waitForFunction(() => document.querySelector("#msg").textContent == t.kept);
  check("no dot after saving", await dots() == "/");
  check("saved in between, the page stays usable", posts.length == before + 1 && posts[before].final === false &&
    posts[before].openai == "sk test" && await page.isEnabled("#save") && await page.isEnabled("#keep"));
  const post = await save();
  await page.waitForFunction(start => document.querySelector("#msg").textContent.startsWith(start), texts.saved);
  check("saved", post.final === true && post.openai == "" && post.devices.length == 11
    && post.devices.every(id => typeof id == "string"));
  const bed = ["heater_bed", "temperature", "t", ""];
  check("the pages are sent", JSON.stringify(post.layout) == JSON.stringify({ p: [
    ["h", "extruder", "", "", "", bed, ["temperature_sensor chamber", "temperature", "t", ""], ["bme280 enclosure", "humidity", "p", "Humidity"], "", ""],
    ["j", "speed", "layer", "elapsed", "left", bed],
    ["f", 1, ["", "", "", "", "filament_switch_sensor runout|filament_detected", 0], "", ""],
    ["a", ["light", "", 3], "start", "gcode_macro PARK", "stop"]], l: "output_pin enabled_pin" }));
  check("stored pages are read again", await page.evaluate(() => {
    const before = JSON.stringify(choice().p);
    pr.pages = unpacked(JSON.parse(before));
    return JSON.stringify(choice().p) == before;
  }));
  check("the pages for Home Assistant are sent", JSON.stringify(post.home) == JSON.stringify(home));
  check("a number stands for an earlier reading", await page.evaluate(() => unpacked([["r", ["fan", "speed", "f"], ["a", "b", "n", "x"]], ["j", 2]])[1].fields[0].n == "x"));

  // The settings of the menus
  const area = i => page.locator("#menu button").nth(i).click();
  const put = async work => {
    const at = posts.length;
    await work();
    await page.evaluate(() => say(""));
    await page.click("#keep");
    await page.waitForFunction(() => document.querySelector("#msg").textContent);
    return posts[at];
  };
  await page.reload();
  check("nothing changed, nothing sent", JSON.stringify((await put(async () => {})).set) == "{}");
  const settings = await page.evaluate(() => Object.keys(SETTINGS));
  check("every setting has exactly one place and a name", (await page.locator(".set").evaluateAll(l => l.map(e => e.id.slice(4)).sort().join())) == settings.sort().join()
    && await page.locator(".set > span:first-child").evaluateAll(l => l.every(e => e.textContent && e.textContent != "undefined")));
  const missing = Object.keys(SET).filter(k => !["hidden", "no_dim", "no_off", "to_base"].includes(k) && !settings.includes(k == "servers" ? "server0" : k));
  check("every value of the device can be set", !missing.length);
  check("every text exists", await page.evaluate(() => [...document.querySelectorAll("[data-t]")].every(e => t[e.dataset.t])));
  for (const name of await page.evaluate(() => TABS)) {
    await page.evaluate(n => openTab(n), name);
    const wide = await page.evaluate(() => document.documentElement.scrollWidth > innerWidth ||
      [...document.querySelectorAll("nav button span, #menu button")].some(e => e.offsetParent && e.scrollWidth > e.clientWidth));
    if (wide) check("too wide: " + name, false);
    if (process.env.SHOTS) await page.screenshot({ path: path.join(process.env.SHOTS, `tab_${language}_${name}.png`), fullPage: true });
  }
  if (process.env.SHOTS) {
    await page.setViewportSize({ width: 1280, height: 900 });
    for (const name of ["ai", "display"]) {
      await page.evaluate(n => openTab(n), name);
      await page.screenshot({ path: path.join(process.env.SHOTS, `wide_${language}_${name}.png`) });
    }
    await page.setViewportSize({ width: 390, height: 844 });
    await page.evaluate(() => (openTab("notes"), openTab("version")));
  }
  await area(0);
  check("an area opens its last tab", await tabs() == "notes_box");
  const ai = (await put(async () => {
    await page.click("#tab_ai");
    await page.selectOption("#set_model select", "gpt-c");
    await page.selectOption("#set_search select", "");
    await page.selectOption("#set_spoken select", "1");
    await page.selectOption("#set_wake select", "2");
    await page.fill("#set_listen input", "12");
    await page.locator("#set_volume input").fill("35");
    await page.click("#set_dim0 input");
    await page.click("#set_base0 input");
    await page.click("#erase_openai");
  }));
  check("settings of the assistant", JSON.stringify(ai.set) == JSON.stringify({ model: "gpt-c", search: "", volume: 35, listen: 12, spoken: 1, wake: 2, no_dim: 0, to_base: 0 })
    && !await page.isVisible("#set_wake_level"));
  check("a stored key is deleted", ai.erase.join() == "openai" && !await page.isVisible("#erase_openai"));
  check("a time of one's own is kept", await page.locator("#set_dim_after select").inputValue() == "75");
  await page.click("#tab_ai");
  await area(1);
  await page.click("#tab_display");
  await page.selectOption("#set_off_after select", "own");
  await page.fill("#set_off_after input", "0:05");
  await page.click("#tab_language");
  const sent = posts.length;
  await page.click("#keep");
  await page.waitForFunction(() => document.querySelector("#msg.error"));
  check("a wrong time is not sent and shown", posts.length == sent && await tabs() == "display_box" && (await text("#msg")).includes("mm:ss"));
  await page.selectOption("#set_off_after select", "60");
  await area(1);
  await page.click("#tab_display");
  await page.fill("#set_turn input", "200");
  await page.click("#keep");
  await page.waitForFunction(() => document.querySelector("#msg").textContent.includes("128"));
  check("a wrong number is not sent", posts.length == sent && await tabs() == "display_box");
  const surface = await put(async () => {
    await page.fill("#set_turn input", "-20");
    await page.click("#set_dark input");
    await page.click("#tab_time");
    await page.click("#set_ntp input");
    await page.click("#set_clock input");
    await page.selectOption("#set_zone select", "Asia/Tokyo");
    await area(0);
    await page.click("#tab_notes");
    await page.click("#set_app3 input");
  });
  check("settings of the interface", JSON.stringify({ ...surface.set, clock: 0 }) == JSON.stringify({ off_after: 60, dark: false, turn: -20, ntp: false, zone: "Asia/Tokyo", hidden: 8, clock: 0 })
    && Math.abs(surface.set.clock - Date.now() / 1000) < 20);
  await area(0);
  await page.click("#tab_notes");
  check("no messages while their app is hidden", await page.isVisible("#app3_note") && !await page.isVisible("#set_receive") && !await page.isVisible("#example"));
  await page.click("#tab_ai");
  await page.click("#set_app0 input");
  await area(1);
  await page.click("#tab_sounds");
  await page.click("#set_sounds input");
  check("no volume without sounds", !await page.isVisible("#set_sound_volume"));
  await page.click("#set_sounds input");
  await area(0);
  await page.click("#tab_ai");
  check("a hidden app only says so", await page.locator("#ai_box > :visible").count() == 1 && await page.isVisible("#app0_note"));
  await page.click("#set_app0 input");
  await page.click("#tab_notes");
  await page.click("#set_app3 input");
  check("receiving comes first, the rest belongs to it", await page.locator("#notes_box h2").first().textContent() == await page.evaluate(() => t.receive)
    && await page.locator("#notes_box > :visible").count() == 5);
  await page.click("#set_receive input");
  check("the rest is hidden without receiving", await page.locator("#notes_box > :visible").count() == 2);
  await page.click("#set_receive input");
  await page.click("#set_tone input");
  check("no volume without a tone", !await page.isVisible("#set_note_volume") && await page.isVisible("#set_leds"));
  await page.click("#set_tone input");
  check("the values were kept", await page.evaluate(() => changes().hidden === 0 && Object.keys(changes()).length == 1));
  await page.click("#tab_camera");
  await page.selectOption("#set_cam_timer select", "1");
  await page.selectOption("#set_cam_by select", "1");
  check("the display is only one of the triggers", await page.inputValue("#set_cam_timer select") == "0"
    && await count("#set_cam_timer option[value='1']:disabled") == 1);
  await page.selectOption("#set_cam_effect select", "2");
  await page.selectOption("#set_cam_light select", "-1");
  await page.fill("#set_cam_delay input", "30");
  error = "camera";
  await put(async () => {});
  check("no camera without a card", await text("#msg") == await page.evaluate(() => L.cameraNeedsCard) && await tabs() == "camera_box");
  error = null;
  const { cam_by, cam_timer, cam_delay, cam_effect, cam_light } = (await put(async () => {})).set;
  check("settings of the camera", [cam_by, cam_timer, cam_delay, cam_effect, cam_light].join() == "1,,30,2,-1");
  await page.click("#set_app4 input");
  check("a hidden camera needs a card", await page.locator("#camera_box > :visible").count() == 1 && await page.isVisible("#app4_note"));
  await page.click("#set_app4 input");
  await page.click("#tab_ai");
  await page.click("#tab_notes");
  await area(1);
  await page.click("#tab_time");
  check("without the internet there are fields for the clock", await page.isVisible("#set_day") && !await page.isVisible("#set_server0"));
  await page.fill("#set_day input", "2027-02-03");
  await page.fill("#set_time input", "14:15");
  const entered = await put(async () => {});
  check("date and time by hand", entered.set.day == "2027-02-03" && entered.set.time == "14:15" && await dots() == "/");
  await page.fill("#set_time input", "");
  const sentClock = posts.length;
  await page.click("#keep");
  await page.waitForFunction(() => $("msg").textContent.includes(t.badClock));
  check("an incomplete time is not sent", posts.length == sentClock);
  await page.fill("#set_time input", "14:15");
  await page.click("#set_ntp input");
  check("time servers with the internet", !await page.isVisible("#set_day") && await page.isVisible("#servers_note"));
  if (process.env.SHOTS) await page.screenshot({ path: path.join(process.env.SHOTS, `servers_${language}.png`), fullPage: true });
  await page.fill("#set_server0 input", "192.0.2.1");
  await page.fill("#set_server1 input", " ");
  await page.fill("#set_server2 input", "a/b");
  await page.click("#keep");
  await page.waitForFunction(() => $("msg").textContent.includes(t.badServer));
  check("a wrong server is not sent", posts.length == sentClock);
  await page.fill("#set_server2 input", "");
  check("servers", (await put(async () => {})).set.servers == "192.0.2.1");
  await page.fill("#set_server0 input", "");
  check("none", (await put(async () => {})).set.servers === "" && await page.inputValue("#set_server2 input") == "third.example" && await dots() == "/");
  await page.click("#set_ntp input");
  await put(async () => {});
  await area(0);
  await page.click("#tab_notes");
  check("the time is only set once", !("clock" in (await put(async () => {})).set));
  await area(2);
  check("the system page shows, but does not change", await text("#set_wifi output") == "Example <b>" && await count("#wifi_box input, #security_box input, #version_box input") == 0);
  await area(1);
  await page.click("#tab_language");
  const other = language == "fr" ? 3 : 2;
  const asked = posts.length;
  await page.selectOption("#set_language select", `${other}`);
  const asks = await page.locator("#relang").isVisible();
  if (process.env.SHOTS) await page.screenshot({ path: path.join(process.env.SHOTS, `relang_${language}.png`) });
  await page.click("#relang button[value='']");
  await page.waitForFunction(before => $("set_language").querySelector("select").value == before, `${Object.keys(LANGUAGES).indexOf(language)}`);
  check("asks before changing the language, cancelling keeps it", asks && posts.length == asked && !await page.locator("#relang").isVisible()
    && !await page.evaluate(() => $("tab_language").classList.contains("changed")));
  await page.evaluate(() => { $("ha_url").value = "http://not-saved.example:8123"; });
  await page.selectOption("#set_language select", `${other}`);
  await Promise.all([page.waitForNavigation(), page.click("#relang button[value=yes]")]);
  check("everything is saved before", posts.length == asked + 1 && !posts[asked].final && posts[asked].ha_url == "http://not-saved.example:8123"
    && posts[asked].set.language == other);
  check("the page changes its language", await page.evaluate(() => document.documentElement.lang) == Object.keys(LANGUAGES)[other]
    && await tabs() == "language_box" && await text("#msg") == await page.evaluate(() => t.kept));
  // Afterwards the device no longer answers, so the page has to change before
  const last = other == 2 ? 1 : 2, sentBefore = posts.length;
  await page.evaluate(to => { cfg.language = to; }, last);
  await Promise.all([page.waitForNavigation(), page.click("#save")]);
  await page.waitForFunction(() => document.querySelector("#msg").textContent == t.saved);
  check("also with the button that finishes", await page.evaluate(() => document.documentElement.lang) == Object.keys(LANGUAGES)[last]
    && posts.slice(sentBefore).map(p => p.final).join() == "false,true" && posts[sentBefore].set.language == last);
  // Memory: asked for again and again while the tab is open
  await page.reload();
  await page.evaluate(() => openTab("storage"));
  const shown = selector => page.waitForSelector(selector);
  await page.click("#tab_storage");
  await shown("#space_apps progress");
  check("space for the apps", (await text("#space_apps")).includes("252 KB") && (await text("#space_apps")).includes("21 KB"));
  check("no card", (await text("#space_card")).includes(TEXTS.cardNone[last]) && !await page.isVisible("#format") && !await page.isVisible("#folders_card"));
  Object.assign(memory, { card: "ready", space: [31902400512, 1503238553] });
  await shown("#folders .row");
  check("a card is noticed", /29[.,]7 GB/.test(await text("#space_card")) && /1[.,]4 GB/.test(await text("#space_card")));
  check("folders", (await page.locator("#folders .row span").allTextContents()).join("|") == "📁 StackChan|📁 Messages|📁 Camera|📁 Urlaub <b>" &&
    await page.evaluate(() => { const l = [...document.querySelectorAll("#folders .row span")].map(e => e.getBoundingClientRect().left); return l[1] > l[0] && l[0] == l[3]; }));
  const plain = async selector => (await page.locator(selector).allTextContents()).map(s => s.replace(/(\d)[\s.,](\d{3})/g, "$1$2").replace(/(\d)[\s.,](\d{3})/g, "$1$2").replace(",", "."));
  const units = await page.evaluate(() => t.units), inside = await plain("#folders .row small");
  check("number and size in every folder", inside.join("|") == `3 ${units.files[1]} · 150 KB|1 ${units.notes[0]} · 5 KB|2 ${units.photos[1]} · 145 KB|≥ 1234 ${units.files[1]} · 3145728 KB`);
  check("what the apps keep in the device", (await plain("#space_apps output")).slice(3).join("|") ==
    `1 ${units.printers[0]} · 0.7 KB|12 ${units.devices[1]} · 4.2 KB|0 ${units.notes[last == 2 || last == 4 || last == 5 ? 0 : 1]} · 0.1 KB|${await page.evaluate(() => t.onlySet)} · 0.1 KB`);
  if (process.env.SHOTS) await page.screenshot({ path: path.join(process.env.SHOTS, `storage_${language}.png`), fullPage: true });
  await page.click("#format");
  await page.click("#ask_format button >> nth=1");
  check("formatting asks first", memory.card == "ready");
  await page.click("#format");
  await page.click("#ask_format button >> nth=0");
  await page.waitForFunction(() => !$("space_card").textContent.includes("GB"));
  check("then the card is formatted", memory.posted == "POST" && await page.isHidden("#format") && await page.isHidden("#folders_card"));
  Object.assign(memory, { card: "unreadable", failed: true });
  await shown("#space_card .error");
  check("an error and another try", await page.isVisible("#format"));
  await page.evaluate(() => openTab("notes"));
  await page.click("#set_on_card input");
  check("a hint at the switch for the card", (await text("#on_card_note")) == TEXTS.notesCardNote[last]);
  error = "card";
  await page.click("#keep");
  await page.waitForFunction(() => $("msg").textContent == L.notesCardNeeded);
  check("the messages need a card", await tabs() == "notes_box");
  error = null;
  await page.click("#keep");
  await page.waitForFunction(() => $("msg").textContent == t.kept);
  await page.click("#set_on_card input");
  check("what happens when it is switched off", posts.at(-1).set.on_card === true && (await text("#on_card_note")) == TEXTS.askCardOffHint[last]);
  await page.click("#set_on_card input");
  await page.addStyleTag({ content: "footer button{letter-spacing:1.5px}" });
  check("both buttons fit side by side in a wide font, too", await page.evaluate(() => $("keep").offsetTop == $("save").offsetTop));
  check("both buttons fit side by side", await page.evaluate(() => $("keep").offsetTop == $("save").offsetTop &&
    document.documentElement.scrollWidth <= innerWidth));
  check("no errors in the page", errors.length == 0);
  if (errors.length) console.log(errors);
  await page.close();
  server.close();
}

(async () => {
  const browser = await chromium.launch();
  for (const language of process.argv.slice(2).length ? process.argv.slice(2) : Object.keys(LANGUAGES)) await run(browser, language);
  await browser.close();
  console.log(failed + " failed");
  process.exit(failed ? 1 : 0);
})();
