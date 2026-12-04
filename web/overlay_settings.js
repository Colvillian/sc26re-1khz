/* Overlay settings: one list for the overlay's own panel (overlay.html, H) and the remapper's
 * Overlay tab (remap.html), so both show the same controls. Values live in localStorage:
 * the overlay page on its own under "sc26re_overlay2", the remapper's overlay (in the tab and in
 * the window on top) under "sc26re_overlay_tab"; a change in one document reaches the others
 * through the storage event. */
(function () {
  /* rows shown only with another setting: hidden wins over the pages' display:flex */
  try { const st = document.createElement("style"); st.textContent = "[data-show][hidden]{display:none!important}"; document.head.appendChild(st); } catch (e) {}
  const POS = [["auto", "the input's side"], ["center", "the centre"], ["custom", "where I put it"]];
  /* sliders whose box shows another unit: gyro speed as a factor, the pulls as seconds (the sliders are log scales) */
  const NUM = {
    sens: { to: v => v / 100, from: n => n * 100, step: 0.01, dp: 2, unit: "×" },
    levelK: { to: k => 10 * Math.pow(0.01, (k - 1) / 99), from: t => 1 + 99 * Math.log(Math.max(t, 1e-3) / 10) / Math.log(0.01), step: 0.01, dp: 2, unit: " s" },
    yawK: { to: k => 60 * Math.pow(1 / 60, (k - 1) / 99), from: t => 1 + 99 * Math.log(Math.max(t, 1e-3) / 60) / Math.log(1 / 60), step: 0.1, dp: 1, unit: " s" },
  };
  const G = [
    { g: "model", name: "3D controller", rows: [
      [{ t: "check", id: "modelOn", label: "3D controller", def: true }],
      [{ t: "range", id: "modelX", label: "X", min: 0, max: 100, def: 50, unit: "%", title: "0 = left edge, 100 = right edge" }],
      [{ t: "range", id: "modelY", label: "Y", min: 0, max: 100, def: 50, unit: "%", title: "0 = top, 100 = bottom" }],
      [{ t: "range", id: "modelSize", label: "Area", min: 10, max: 100, def: 100, unit: "%", title: "the part of the window the model is drawn in" }],
      [{ t: "range", id: "zoom", label: "Size", min: 40, max: 160, def: 100, unit: "%", title: "the model inside its area" }],
      [{ t: "range", id: "tilt", label: "View tilt", min: -30, max: 90, def: 20 }],
      [{ t: "select", id: "mdl", label: "Model", opts: [["valve", "Valve’s official model (exact shape)"], ["detail", "detailed, textured"]], def: "valve" }],
      [{ t: "select", id: "src", label: "Shows", opts: [["raw", "the physical controller (native, also when remapped)"], ["steam", "what Steam receives"]], def: "raw" }],
      [{ t: "color", id: "hiCol", label: "Pressed", def: "#1a9fff" }, { t: "color", id: "touchCol", label: "Touched", def: "#5fe39a" }],
      [{ t: "check", id: "xray", label: "see-through body (back buttons and triggers stay visible)", def: false }],
      [{ t: "range", id: "xrayPct", show: "xray", label: "Body", min: 0, max: 100, def: 30, unit: "%", title: "how solid the see-through body is: 0 = invisible, 100 = solid" }],
      [{ t: "label", label: "Pop out" }, { t: "check", id: "popTrig", label: "triggers", def: true }, { t: "check", id: "popBump", label: "bumpers", def: true }, { t: "check", id: "popBack", label: "back buttons", def: true }],
      [{ t: "check", id: "gripShow", label: "grip sense shown through the body", def: true }],
    ] },
    { g: "motion", name: "3D controller: movement", rows: [
      [{ t: "check", id: "useGyro", label: "the gyro turns the model", def: true }, { t: "button", id: "recenter", label: "Recenter (R)" }],
      [{ t: "range", id: "sens", label: "Gyro speed", min: 10, max: 300, def: 100, title: "how far the model turns for a turn of the controller (1.00x = the same)" }],
      [{ t: "label", label: "Invert" }, { t: "check", id: "invP", label: "pitch", def: false }, { t: "check", id: "invY", label: "yaw", def: false }, { t: "check", id: "invR", label: "roll", def: false }],
      [{ t: "sub", label: "Ratchet" }],
      [{ t: "select", id: "ratchet", label: "Only while", opts: [["always", "always (no ratchet)"], ["gmfw", "while the gyro mouse works (the controller says; firmware v51.16+)"], ["gmjs", "while the gyro mouse works (worked out from its settings)"], ["steam", "while this button is held / toggled (Steam Input)"]], def: "always",
        title: "ratchet: the model turns only while the gyro is active; when it stops, the model is back at the default position at once (Recenter sets it)" }],
      [{ t: "select", id: "ratBtn", label: "Button", show: "ratchet=steam", opts: [[0, "A"], [1, "B"], [2, "X"], [3, "Y"], [19, "LB"], [9, "RB"], [27, "LT (full pull)"], [23, "RT (full pull)"], [17, "L4"], [18, "L5"], [7, "R4"], [8, "R5"], [15, "L3"], [5, "R3"], [6, "Menu"], [14, "View"], [4, "QAM"],
        [13, "D-pad up"], [10, "D-pad down"], [12, "D-pad left"], [11, "D-pad right"], [24, "left stick touch"], [20, "right stick touch"], [25, "left pad touch"], [21, "right pad touch"], [26, "left pad click"], [22, "right pad click"], [29, "left grip"], [28, "right grip"]], def: 20,
        title: "for \u201cSteam Input\u201d: the button that turns the gyro on in Steam" },
       { t: "select", id: "ratMode", opts: [[1, "hold to turn on"], [2, "hold to turn off"], [3, "press to toggle"]], def: 1 }],
      [{ t: "sub", label: "Drift" }],
      [{ t: "check", id: "gravity", label: "tilt from the accelerometer", def: true, title: "the model\u2019s tilt (forward / back, sideways) follows gravity, so it stands as the controller does; the gyro still moves it in between. The time: how fast a tilt error closes" }],
      [{ t: "range", id: "levelK", label: "Time", show: "gravity", min: 1, max: 100, def: 50 }],
      [{ t: "check", id: "yawFix", label: "correct heading drift", def: false, title: "the heading drifts slowly (nothing measures it): pulls it back to where Recenter put it; the time is how long it takes" }],
      [{ t: "range", id: "yawK", label: "Time", show: "yawFix", min: 1, max: 100, def: 30 }],
      [{ t: "sub", label: "Back to the default position" }],
      [{ t: "check", id: "autoHome", label: "turn back when the controller rests", def: true, title: "the default position is the one Recenter (R) set, seen as you set the view (tilt, drag); after the controller has not moved for a while, the model turns back to it (drift too is undone this way)" }],
      [{ t: "range", id: "homeWait", label: "After", min: 0, max: 3000, step: 100, def: 500, unit: " ms", title: "how long the controller has to rest first", show: "autoHome" }],
      [{ t: "range", id: "homeTime", show: "autoHome", label: "Takes", min: 0, max: 2000, step: 50, def: 300, unit: " ms", title: "how long the turn back takes (0 = at once)" }],
      [{ t: "sub", label: "Gyro" }],
      [{ t: "check", id: "imuOn", label: "turn gyro on without Steam", def: false }],
    ] },
    { g: "binds", name: "3D controller: bindings", rows: [
      [{ t: "check", id: "bindOn", label: "bindings on the model", def: true, title: "what each button, trigger, stick and trackpad does in the remapper's active profile right now (shift and action layer included); the Steam button's name where nothing is bound or the remapper is off" }],
      [{ t: "range", id: "bindSize", label: "Text size", min: 50, max: 200, def: 100, unit: "%", show: "bindOn" }],
      [{ t: "color", show: "bindOn", id: "bindCol", label: "Colour", def: "#ffffff" }],
    ] },
    { g: "menu", name: "On-screen menus", rows: [
      [{ t: "check", id: "menuOn", label: "on-screen menus", def: true, title: "radial menus and touch menus (3 x 3 grids) drawn with what each slice does, while a pad is touched or a stick pushed (v51 test 84 or newer)" }],
      [{ t: "sub", label: "Radial menu" }],
      [{ t: "select", id: "radPos", label: "Place", opts: POS, def: "auto" }],
      [{ t: "range", id: "radX", show: "radPos=custom", label: "X", min: 0, max: 100, def: 50, unit: "%", title: "0 = left edge, 100 = right edge" }],
      [{ t: "range", id: "radY", show: "radPos=custom", label: "Y", min: 0, max: 100, def: 50, unit: "%", title: "0 = top, 100 = bottom" }],
      [{ t: "range", id: "radSize", label: "Size", min: 20, max: 250, def: 100, unit: "%" }],
      [{ t: "sub", label: "Touch menu (3 × 3 grid)" }],
      [{ t: "select", id: "gridPos", label: "Place", opts: POS, def: "auto" }],
      [{ t: "range", id: "gridX", show: "gridPos=custom", label: "X", min: 0, max: 100, def: 50, unit: "%", title: "0 = left edge, 100 = right edge" }],
      [{ t: "range", id: "gridY", show: "gridPos=custom", label: "Y", min: 0, max: 100, def: 50, unit: "%", title: "0 = top, 100 = bottom" }],
      [{ t: "range", id: "gridSize", label: "Size", min: 20, max: 250, def: 100, unit: "%" }],
      [{ t: "sub", label: "Look" }],
      [{ t: "color", id: "menuCol", label: "Chosen slice", def: "#1a9fff" }],
      [{ t: "range", id: "menuAlpha", label: "Opacity", min: 20, max: 100, def: 94, unit: "%" }],
      [{ t: "sub", label: "Profile changes" }],
      [{ t: "check", id: "toastOn", label: "show the profile's name when it changes", def: true, title: "for a moment, also when an action layer comes on" }],
      [{ t: "range", id: "toastY", show: "toastOn", label: "Y", min: 0, max: 100, def: 8, unit: "%" }],
    ] },
    { g: "look", name: "Window", rows: [
      [{ t: "select", id: "bg", label: "Background", opts: [["#00ff00", "green (chroma key)"], ["#ff00ff", "magenta (chroma key)"], ["#0d1320", "dark"], ["#ffffff", "white"], ["custom", "my colour"], ["transparent", "transparent"]], def: "#00ff00" }, { t: "color", id: "bgCol", def: "#202020", title: "the colour for “my colour”" }],
      [{ t: "select", id: "quality", label: "Quality", opts: [["sharp", "sharp (smooth edges)"], ["light", "light (for playing: half the GPU work)"]], def: "sharp", title: "light: no edge smoothing and the canvas at the window's own resolution. Pick it when the overlay stutters next to a game." }],
      [{ t: "select", id: "fps", label: "Frame rate", opts: [["0", "as the screen"], ["30", "30"], ["60", "60"], ["120", "120"], ["144", "144"], ["240", "240"]], def: "0", out: "fpsV" }],
    ] },
  ];
  const all = []; for (const g of G) for (const r of g.rows) for (const it of r) if (it.id && it.t !== "button") all.push(it);
  const esc = s => String(s).replace(/&/g, "&amp;").replace(/"/g, "&quot;").replace(/</g, "&lt;");
  function item(it, p) {
    const id = p + it.id, tt = it.title ? ` title="${esc(it.title)}"` : "";
    switch (it.t) {
      case "sub": return `<b class="ovsub">${it.label}</b>`;
      case "label": return `<label${tt}>${it.label}</label>`;
      case "check": return `<label${tt}><input type="checkbox" id="${id}"${it.def ? " checked" : ""}> ${it.label}</label>`;
      case "button": return `<button id="${id}">${it.label}</button>`;
      case "color": return (it.label ? `<label${tt}>${it.label}</label>` : "") + `<input type="color" id="${id}" value="${it.def}"${tt}>`;
      case "select": return (it.label ? `<label${tt}>${it.label}</label>` : "") + `<select id="${id}"${tt}>${it.opts.map(([v, n]) => `<option value="${esc(v)}"${v === it.def ? " selected" : ""}>${n}</option>`).join("")}</select>` + (it.out ? `<span id="${p + it.out}" class="note"></span>` : "");
      case "range": { const cv = NUM[it.id] || { to: v => v, step: it.step || 1, unit: it.unit || "" };
        /* the slider and a box to type the value in (the same value; some shown in their own unit) */
        return (it.label ? `<label${tt}>${it.label}</label>` : "") + `<input type="range" id="${id}" min="${it.min}" max="${it.max}" value="${it.def}"${it.step ? ` step="${it.step}"` : ""}${tt}>` +
          `<input type="number" class="ovnum" data-for="${id}" data-k="${it.id}" min="${cv.to(it.min)}" max="${cv.to(it.max)}" step="${cv.step}" style="width:64px"${tt}>` + (cv.unit ? `<span class="note">${cv.unit.trim()}</span>` : ""); }
    }
    return "";
  }
  /* rows of one group */
  /* a row with "show": only while that box is ticked (or that list has that value) */
  function rows(g, p = "") { return G.find(x => x.g === g).rows.map(r => { const sh = r.find(it => it.show); return `<div class="row"${sh ? ` data-show="${p}${sh.show}"` : ""}>${r.map(it => item(it, p)).join("")}</div>`; }).join(""); }
  /* the number next to a slider */
  function showVals(root) {
    root.querySelectorAll("[data-show]").forEach(r => { const [id, v] = r.dataset.show.split("="), e = root.querySelector("#" + id); if (e) r.hidden = v === undefined ? !e.checked : e.value !== v; }); root.querySelectorAll(".ovnum").forEach(n => { const e = root.querySelector("#" + n.dataset.for); if (!e || n === document.activeElement) return;
    const cv = NUM[n.dataset.k]; n.value = cv ? +cv.to(+e.value).toFixed(cv.dp) : e.value; }); }
  /* a typed value: into the slider (clamped, on its steps), then the slider's own events save it */
  document.addEventListener("change", ev => { const n = ev.target; if (!n.classList || !n.classList.contains("ovnum")) return;
    const e = document.getElementById(n.dataset.for); if (!e || n.value === "") return; const cv = NUM[n.dataset.k];
    let v = cv ? cv.from(+n.value) : +n.value; const st = +(e.step || 1); v = Math.round(v / st) * st; v = Math.max(+e.min, Math.min(+e.max, v));
    e.value = v; e.dispatchEvent(new Event("input", { bubbles: true })); e.dispatchEvent(new Event("change", { bubbles: true })); showVals(document); }, true); /* capture: before a page's own handlers redraw the boxes */
  function read(key) { try { return JSON.parse(localStorage.getItem(key) || "{}"); } catch (e) { return {}; } }
  /* values into the inputs (p = id prefix); returns the ids that changed */
  function apply(root, o, p = "") {
    const ch = [];
    for (const it of all) { if (!(it.id in o)) continue; const e = root.querySelector("#" + p + it.id); if (!e) continue;
      if (e.type === "checkbox") { if (e.checked !== !!o[it.id]) { e.checked = !!o[it.id]; ch.push(e); } }
      else if (e.value !== String(o[it.id])) { e.value = o[it.id]; ch.push(e); } }
    showVals(root); return ch;
  }
  function collect(root, p = "") { const o = {}; for (const it of all) { const e = root.querySelector("#" + p + it.id); if (e) o[it.id] = e.type === "checkbox" ? e.checked : e.value; } return o; }
  window.OVS = { groups: G, all, rows, apply, collect, read, showVals, ids: all.map(x => x.id), TAB_KEY: "sc26re_overlay_tab", PAGE_KEY: "sc26re_overlay2",
    /* defaults that differ inside the remapper: a dark background */
    tabDefaults: { bg: "#0d1320" },
    /* the overlay app over the whole screen: the 3D controller small, bottom right */
    appDefaults: { modelSize: 30, modelX: 85, modelY: 78 } };
})();
