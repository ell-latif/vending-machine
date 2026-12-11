let latest = null;
let order = null;
let shown = "";
let productSig = "";
let sessionPin = "";
let pinBuf = "";
let busy = false;
let booted = false;
let ticking = false;
let toastTimer = 0;
let payMode = "qris";

const screens = ["screenPick", "screenPay", "screenReady", "screenRun", "screenDone", "screenBad"];

function formatMl(ml) {
  const value = Math.max(0, Math.round(Number(ml) || 0));
  if (value >= 1000) {
    return (value / 1000).toLocaleString("id-ID", { maximumFractionDigits: 1 }) + " L";
  }
  return value.toLocaleString("id-ID") + " ml";
}

function rupiah(n) {
  return "Rp " + Number(n || 0).toLocaleString("id-ID");
}

function showToast(msg) {
  const toast = document.getElementById("toast");
  toast.textContent = msg;
  toast.classList.remove("hidden");
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => toast.classList.add("hidden"), 4200);
}

async function api(path, opt) {
  opt = opt || {};
  const headers = { Accept: "application/json" };
  if (opt.pin) headers["X-Pin"] = opt.pin;
  let body;
  if (opt.body) {
    headers["Content-Type"] = "application/json";
    body = JSON.stringify(opt.body);
  }
  const res = await fetch(path, { method: opt.method || "GET", headers, body });
  const text = await res.text();
  let data = {};
  try {
    data = text ? JSON.parse(text) : {};
  } catch (e) {
    data = { error: "Jawaban tidak dikenal" };
  }
  if (!res.ok) throw new Error(data.error || "Gagal");
  return data;
}

function showOnly(id) {
  for (const name of screens) {
    document.getElementById(name).classList.toggle("hidden", name !== id);
  }
}

function drawQr(text, url) {
  const box = document.getElementById("qrBox");
  box.replaceChildren();
  const rawText = String(text || "").trim();
  const src = String(url || "").trim() || (/^https?:\/\//i.test(rawText) ? rawText : "");
  if (src) {
    const img = document.createElement("img");
    img.src = src;
    img.alt = "QRIS";
    img.style.width = "100%";
    img.style.height = "auto";
    img.style.display = "block";
    img.referrerPolicy = "no-referrer";
    box.append(img);
    return;
  }
  try {
    if (window.qrcode && qrcode.stringToBytesFuncs) {
      qrcode.stringToBytes = qrcode.stringToBytesFuncs["UTF-8"];
    }
    const qr = qrcode(0, "M");
    qr.addData(text || "");
    qr.make();
    box.innerHTML = qr.createSvgTag(5, 2);
  } catch (e) {
    box.textContent = text || "";
  }
}

function rateOf(state) {
  const source = state || latest || {};
  return {
    step: Math.max(50, Number(source.rateMl) || 50),
    unit: Math.max(0, Number(source.ratePrice) || 0),
  };
}

function priceForMl(ml, state) {
  const rate = rateOf(state);
  return Math.ceil(ml / rate.step) * rate.unit;
}

function refreshCustomQuote() {
  const input = document.getElementById("customMl");
  const quote = document.getElementById("customQuote");
  const button = document.getElementById("customGo");
  if (!input || !quote || !button) return;
  const rate = rateOf(latest);
  input.min = String(rate.step);
  input.step = String(rate.step);
  input.max = "20000";
  const raw = input.value.trim();
  const ml = Number(raw);
  const valid =
    raw !== "" &&
    Number.isInteger(ml) &&
    ml >= rate.step &&
    ml <= 20000 &&
    ml % rate.step === 0;
  quote.textContent = valid
    ? rupiah(priceForMl(ml, latest)) + " untuk " + ml + " ml"
    : rupiah(rate.unit) + " tiap " + rate.step + " ml · kelipatan " + rate.step + " ml";
  const tank = latest ? Number(latest.tankMl) : 0;
  button.disabled = busy || !valid || tank < ml;
}

function buildProducts(state) {
  const box = document.getElementById("choices");
  box.replaceChildren();
  for (const product of state.products || []) {
    const button = document.createElement("button");
    button.type = "button";
    button.className = "choice";
    button.dataset.sku = product.sku;
    button.dataset.ml = String(product.ml);
    const ml = document.createElement("span");
    ml.className = "choice-ml";
    ml.textContent = product.label;
    const price = document.createElement("span");
    price.className = "choice-price";
    price.textContent = rupiah(product.price);
    button.append(ml, price);
    button.addEventListener("click", () => choose(product.sku));
    box.append(button);
  }
}

function showScreen(status) {
  const map = {
    pick: "screenPick",
    pending: "screenPay",
    paid: "screenReady",
    dispensing: "screenRun",
    done: "screenDone",
    failed: "screenBad",
    expired: "screenBad",
    cancelled: "screenBad",
  };
  showOnly(map[status] || "screenPick");
  if (status === "pending" && order) {
    const cash = (order.paymentMethod || "") === "OFFLINE";
    document.getElementById("payTitle").textContent = cash ? "Konfirmasi tunai" : "Bayar dengan QRIS";
    document.getElementById("payLabel").textContent = order.label + " · " + rupiah(order.amount);
    document.getElementById("payAmount").textContent = rupiah(order.amount);
    const sim = document.getElementById("simPay");
    const cashYes = document.getElementById("cashYes");
    sim.classList.toggle("hidden", cash || !order.demo);
    sim.disabled = false;
    sim.textContent = "Bayar uji (demo)";
    cashYes.classList.toggle("hidden", !cash);
    document.getElementById("qrBox").classList.toggle("hidden", cash);
    document.getElementById("payHint").textContent = cash
      ? "Uang Rp " + Number(order.amount).toLocaleString("id-ID") + " sudah diterima?"
      : order.demo
        ? "Mode uji lokal tanpa token Insaf."
        : "Pindai dengan e-wallet atau m-banking.";
    if (!cash) drawQr(order.qrText, order.qrUrl);
  }
  if (status === "paid" && order) {
    document.getElementById("readyInfo").textContent =
      rupiah(order.amount) + " sudah masuk. " + order.label + ". Siapkan wadah di bawah saluran.";
  }
  if (status === "dispensing" && order) {
    document.getElementById("runTarget").textContent = "Target " + formatMl(order.ml);
  }
  if (status === "done" && order) {
    document.getElementById("doneInfo").textContent =
      formatMl(order.dispensedMl) + " sudah keluar. " + rupiah(order.amount) + " tercatat.";
    document.getElementById("doneSim").classList.toggle("hidden", !order.simulated);
  }
  if ((status === "failed" || status === "expired" || status === "cancelled") && order) {
    const titles = { failed: "Pengeluaran gagal", expired: "Waktu bayar habis", cancelled: "Dibatalkan" };
    document.getElementById("badTitle").textContent = titles[status] || "Tidak selesai";
    document.getElementById("badText").textContent = order.error || "Silakan pilih ulang.";
    document.getElementById("retryBtn").classList.toggle("hidden", status !== "failed");
  }
}

function paint(state) {
  document.getElementById("todayLabel").textContent = new Date().toLocaleDateString("id-ID", {
    weekday: "long",
    day: "numeric",
    month: "short",
  });
  const today = state.today || { ml: 0, money: 0, count: 0 };
  document.getElementById("outToday").textContent = formatMl(today.ml);
  document.getElementById("tank").textContent = formatMl(state.tankMl);
  document.getElementById("money").textContent = rupiah(today.money);
  document.getElementById("salesCount").textContent = today.count ? today.count + " transaksi selesai" : "";
  const sig = (state.products || []).map((p) => [p.sku, p.ml, p.price, p.label].join(":")).join("|");
  if (sig !== productSig) {
    productSig = sig;
    buildProducts(state);
  }
  for (const button of document.querySelectorAll(".choice")) {
    const ml = Number(button.dataset.ml);
    button.disabled = busy || state.tankMl < ml;
  }
  let banner = "";
  const products = state.products || [];
  const smallest = products.reduce((min, product) => Math.min(min, product.ml), Infinity);
  const rate = rateOf(state);
  const floor = Math.min(smallest === Infinity ? rate.step : smallest, rate.step);
  if (state.tankMl < floor) banner = "Air sedang tidak tersedia.";
  const bannerEl = document.getElementById("banner");
  bannerEl.textContent = banner;
  bannerEl.classList.toggle("hidden", !banner);
  refreshCustomQuote();
  const link = document.getElementById("linkPill");
  if (state.esp === "usb") link.textContent = "USB tersambung";
  else if (state.esp === "wifi" && state.link === "lan") link.textContent = "Wi-Fi satu jaringan";
  else if (state.esp === "wifi") link.textContent = "Hotspot ESP tersambung";
  else if (state.link === "lan") link.textContent = "Mencari ESP di Wi-Fi ini";
  else if (state.link === "ap" || state.link === "wifi") link.textContent = state.wifiNote || "Hotspot ESP belum tersambung";
  else link.textContent = "USB belum terpasang";
  const sync = document.getElementById("syncPill");
  if (state.demo) sync.textContent = "Mode uji · belum login Insaf";
  else if (state.pendingSync > 0) sync.textContent = "Menunggu kirim: " + state.pendingSync;
  else sync.textContent = "Insaf tersinkron";
  const op = document.getElementById("opLine");
  if (op) {
    op.textContent = state.loggedIn
      ? ("Petugas " + (state.userName || ("#" + state.userId)) + " · " + (state.deviceId || ""))
      : "Petugas belum login · QRIS butuh login Insaf";
  }
  const qrisBtn = document.getElementById("qrisMode");
  const cashBtn = document.getElementById("cashMode");
  if (qrisBtn && cashBtn) {
    qrisBtn.classList.toggle("go", payMode === "qris");
    qrisBtn.classList.toggle("ghost", payMode !== "qris");
    cashBtn.classList.toggle("go", payMode === "cash");
    cashBtn.classList.toggle("ghost", payMode !== "cash");
  }
  let step = 1;
  let doneThrough = 0;
  if (order) {
    if (order.status === "pending") step = 2;
    else if (order.status === "paid" || order.status === "dispensing") step = 3;
    else if (order.status === "done") doneThrough = 3;
    else step = 2;
  }
  for (let i = 1; i <= 3; i++) {
    const el = document.getElementById("step" + i);
    el.classList.toggle("did", doneThrough ? i <= doneThrough : i < step);
    el.classList.toggle("on", !doneThrough && i === step);
  }
  if (order && order.status === "pending") {
    const left = Math.max(0, order.expiresAt - Date.now());
    const total = Math.ceil(left / 1000);
    const min = Math.floor(total / 60);
    const sec = String(total % 60).padStart(2, "0");
    document.getElementById("payLeft").textContent = left > 0 ? "Berlaku " + min + ":" + sec : "Waktu bayar habis";
  }
  if (order && order.status === "dispensing") {
    document.getElementById("runMl").textContent = formatMl(order.dispensedMl);
    const pct = Math.max(0, Math.min(100, (order.dispensedMl / order.ml) * 100));
    document.getElementById("barFill").style.width = pct + "%";
  }
  const warn = document.getElementById("readyWarn");
  if (order && order.status === "paid") {
    const waiting = !!state.live && state.esp === "sim";
    warn.classList.toggle("hidden", !waiting);
    warn.textContent = "ESP belum tersambung. Air belum bisa keluar.";
  }
}

function render(state) {
  latest = state;
  if (order && order.status === "cancelled") order = null;
  const key = order ? order.status + ":" + order.id : "pick";
  if (key !== shown) {
    shown = key;
    showScreen(order ? order.status : "pick");
  }
  paint(state);
}

async function tick() {
  const state = await api("/api/state");
  if (state.activeOrderId) {
    const next = await api("/api/orders/" + state.activeOrderId);
    if (!busy) {
      if (["cancelled", "expired", "failed", "done"].includes(next.status)) {
        order = null;
        api("/api/session/ack", { method: "POST", body: {} }).catch(() => {});
      } else {
        order = next;
      }
    }
  } else if (!busy) {
    order = null;
  }
  if (!booted) {
    booted = true;
    document.getElementById("boot").classList.add("hidden");
    document.getElementById("flow").classList.remove("hidden");
  }
  render(state);
}

async function loop() {
  if (ticking) return;
  ticking = true;
  try {
    await tick();
  } catch (e) {
    if (!booted) document.getElementById("boot").textContent = "Menyambung ulang…";
    else showToast(e.message || "Gagal memuat");
  } finally {
    ticking = false;
  }
}

async function choose(sku, ml) {
  if (busy) return;
  busy = true;
  if (latest) paint(latest);
  try {
    const body = ml ? { sku: "custom", ml, pay: payMode } : { sku, pay: payMode };
    order = await api("/api/orders", { method: "POST", body });
    shown = "";
    await tick();
  } catch (e) {
    showToast(e.message);
  } finally {
    busy = false;
    if (latest) paint(latest);
  }
}

async function finishView() {
  try {
    await api("/api/session/ack", { method: "POST", body: {} });
  } catch (e) {}
  order = null;
  shown = "";
  await tick();
}

function renderDots() {
  const box = document.getElementById("pinDots");
  box.replaceChildren();
  for (let i = 0; i < 4; i++) {
    const dot = document.createElement("span");
    if (i < pinBuf.length) dot.className = "on";
    box.append(dot);
  }
}

function openPin() {
  pinBuf = "";
  renderDots();
  document.getElementById("pinOverlay").classList.remove("hidden");
}

function closePin() {
  document.getElementById("pinOverlay").classList.add("hidden");
}

async function submitPin() {
  const entered = pinBuf;
  try {
    await api("/api/pin", { method: "POST", body: { pin: entered } });
    sessionPin = entered;
    pinBuf = "";
    closePin();
    document.getElementById("toast").classList.add("hidden");
    await openSettings();
  } catch (e) {
    pinBuf = "";
    renderDots();
    showToast(e.message);
  }
}

function fillPrices(products) {
  const box = document.getElementById("priceList");
  box.replaceChildren();
  for (const product of products || []) {
    box.append(productRow(product));
  }
}

function productRow(product) {
  const row = document.createElement("div");
  row.className = "price-row";
  row.dataset.sku = product.sku || "";
  row.dataset.volumeId = String(product.volumeId || product.id || 0);

  const label = document.createElement("input");
  label.className = "prod-label";
  label.type = "text";
  label.placeholder = "Nama";
  label.value = product.label || "";

  const ml = document.createElement("input");
  ml.className = "prod-ml";
  ml.type = "number";
  ml.min = "1";
  ml.max = "20000";
  ml.step = "50";
  ml.placeholder = "ml";
  ml.value = String(product.ml || 1000);

  const price = document.createElement("input");
  price.className = "prod-price";
  price.type = "number";
  price.min = "0";
  price.step = "50";
  price.placeholder = "Rp";
  price.value = String(product.price || 0);

  const remove = document.createElement("button");
  remove.type = "button";
  remove.className = "ghost slim";
  remove.textContent = "Hapus";
  remove.addEventListener("click", () => {
    row.remove();
  });

  row.append(label, ml, price, remove);
  return row;
}

function readProducts() {
  const rows = document.querySelectorAll("#priceList .price-row");
  const out = [];
  let index = 1;
  for (const row of rows) {
    const label = (row.querySelector(".prod-label")?.value || "").trim();
    const ml = Number(row.querySelector(".prod-ml")?.value || 0);
    const price = Number(row.querySelector(".prod-price")?.value || 0);
    let sku = String(row.dataset.sku || "").trim();
    let volumeId = Number(row.dataset.volumeId || 0);
    if (!sku) {
      sku = "local-" + Date.now().toString(36) + "-" + index;
    }
    if (volumeId <= 0 && /^\d+$/.test(sku)) volumeId = Number(sku);
    if (!label || !Number.isInteger(ml) || ml < 1 || ml > 20000 || price < 0) {
      throw new Error("Ukuran tetap tidak valid (nama, ml 1–20000, harga)");
    }
    out.push({ sku, ml, label, price, volumeId });
    index += 1;
  }
  if (!out.length) throw new Error("Minimal satu ukuran tetap");
  return out;
}

async function openSettings() {
  const data = await api("/api/settings", { pin: sessionPin });
  const link = data.link === "lan" ? "lan" : (data.link === "ap" || data.link === "wifi" ? "ap" : "usb");
  document.querySelector("input[name=link][value=" + link + "]").checked = true;
  document.getElementById("espSsid").value = data.espSsid || "";
  document.getElementById("espPassword").value = data.espPassword || "";
  document.getElementById("espHost").value = data.espHost || "";
  syncLinkFields();
  document.getElementById("serverBase").value = data.serverBase || "https://app.insaf.id/api";
  document.getElementById("deviceToken").value = data.deviceToken || "";
  document.getElementById("userId").value = data.userId || "";
  document.getElementById("deviceId").value = data.deviceId || "";
  document.getElementById("loginEmail").value = data.loginEmail || "";
  document.getElementById("loginPassword").value = data.loginPassword || "";
  document.getElementById("loginStatus").textContent = data.loggedIn
    ? ("Login: " + (data.userName || ("#" + data.userId)))
    : "Belum login Insaf";
  document.getElementById("newPin").value = "";
  document.getElementById("liters").value = (Number(data.tankMl || 0) / 1000).toString();
  document.getElementById("rateMl").value = String(Math.max(50, Number(data.rateMl) || 50));
  document.getElementById("ratePrice").value = String(data.ratePrice || 100);
  document.getElementById("uiVersion").textContent = data.uiVersion || "1.0.0";
  document.getElementById("updateMsg").textContent = "";
  document.getElementById("installUi").disabled = true;
  fillPrices(data.products || []);
  latest = Object.assign({}, latest || {}, { products: data.products });
  showOperator();
}

function collect() {
  return {
    pin: sessionPin,
    link: document.querySelector("input[name=link]:checked").value,
    espSsid: document.getElementById("espSsid").value.trim(),
    espPassword: document.getElementById("espPassword").value,
    espHost: document.getElementById("espHost").value.trim(),
    serverBase: document.getElementById("serverBase").value.trim() || "https://app.insaf.id/api",
    deviceToken: document.getElementById("deviceToken").value.trim(),
    deviceId: document.getElementById("deviceId").value.trim(),
    loginEmail: document.getElementById("loginEmail").value.trim(),
    loginPassword: document.getElementById("loginPassword").value,
    newPin: document.getElementById("newPin").value.trim(),
    rateMl: Number(document.getElementById("rateMl").value),
    ratePrice: Number(document.getElementById("ratePrice").value),
    products: readProducts(),
  };
}

function showCustomer() {
  sessionPin = "";
  document.getElementById("operator").classList.add("hidden");
  document.getElementById("customer").classList.remove("hidden");
  document.getElementById("navBuy").classList.add("on");
  document.getElementById("navMenu").classList.remove("on");
  document.getElementById("customer").scrollTop = 0;
}

function showOperator() {
  document.getElementById("customer").classList.add("hidden");
  document.getElementById("operator").classList.remove("hidden");
  document.getElementById("navBuy").classList.remove("on");
  document.getElementById("navMenu").classList.add("on");
  document.getElementById("operator").scrollTop = 0;
}

function closeSettings() {
  showCustomer();
}

window.mesinBack = function () {
  if (!document.getElementById("operator").classList.contains("hidden")) {
    showCustomer();
    return true;
  }
  if (!document.getElementById("pinOverlay").classList.contains("hidden")) {
    closePin();
    return true;
  }
  return false;
};

document.getElementById("navMenu").addEventListener("click", () => {
  if (!document.getElementById("operator").classList.contains("hidden")) return;
  openPin();
});
document.getElementById("navBuy").addEventListener("click", showCustomer);
document.getElementById("pinClose").addEventListener("click", closePin);

const pad = document.getElementById("pinPad");
for (const key of ["1", "2", "3", "4", "5", "6", "7", "8", "9", "Hapus", "0", "C"]) {
  const button = document.createElement("button");
  button.type = "button";
  button.textContent = key;
  button.addEventListener("click", () => {
    if (key === "C") pinBuf = "";
    else if (key === "Hapus") pinBuf = pinBuf.slice(0, -1);
    else if (pinBuf.length < 4) pinBuf += key;
    renderDots();
    if (pinBuf.length === 4) submitPin();
  });
  pad.append(button);
}

document.getElementById("customMl").addEventListener("input", refreshCustomQuote);
document.getElementById("customGo").addEventListener("click", () => {
  const ml = Number(document.getElementById("customMl").value);
  choose("custom", ml);
});

document.getElementById("qrisMode").addEventListener("click", () => {
  payMode = "qris";
  if (latest) paint(latest);
});
document.getElementById("cashMode").addEventListener("click", () => {
  payMode = "cash";
  if (latest) paint(latest);
});

document.getElementById("cashYes").addEventListener("click", async () => {
  if (!order || busy) return;
  busy = true;
  try {
    order = await api("/api/orders/" + order.id + "/cash", {
      method: "POST",
      body: { accepted: true },
    });
    shown = "";
    showToast("Tunai diterima");
    await tick();
  } catch (e) {
    showToast(e.message);
  } finally {
    busy = false;
  }
});

document.getElementById("addProductBtn").addEventListener("click", () => {
  document.getElementById("priceList").append(
    productRow({
      sku: "",
      volumeId: 0,
      label: "",
      ml: 1000,
      price: 0,
    }),
  );
});

document.getElementById("loginBtn").addEventListener("click", async () => {
  try {
    const body = collect();
    await api("/api/settings", { method: "POST", body, pin: sessionPin });
    const result = await api("/api/login", {
      method: "POST",
      body: {
        email: body.loginEmail,
        password: body.loginPassword,
      },
    });
    document.getElementById("loginStatus").textContent = "Login: " + (result.userName || result.userId);
    showToast("Login Insaf berhasil · data disimpan");
    await openSettings();
    await tick();
  } catch (e) {
    showToast(e.message);
  }
});

document.getElementById("logoutBtn").addEventListener("click", async () => {
  try {
    await api("/api/logout", { method: "POST", body: {} });
    showToast("Logout");
    await openSettings();
    await tick();
  } catch (e) {
    showToast(e.message);
  }
});

document.getElementById("refreshCfgBtn").addEventListener("click", async () => {
  try {
    await api("/api/config", { method: "POST", body: {} });
    showToast("Paket dari GetLastValue dimuat");
    await openSettings();
    await tick();
  } catch (e) {
    showToast(e.message);
  }
});

document.getElementById("simPay").addEventListener("click", async () => {
  if (!order || busy) return;
  busy = true;
  const amount = order.amount;
  const button = document.getElementById("simPay");
  button.disabled = true;
  button.textContent = "Memproses…";
  try {
    await new Promise((resolve) => setTimeout(resolve, 1200));
    order = await api("/api/orders/" + order.id + "/simulate-pay", { method: "POST", body: {} });
    shown = "";
    showToast(rupiah(amount) + " masuk ke uang hari ini");
    await tick();
  } catch (e) {
    showToast(e.message);
    button.disabled = false;
    button.textContent = "Bayar manual";
  } finally {
    busy = false;
  }
});

document.getElementById("cancelPay").addEventListener("click", async () => {
  if (!order || busy || order.status !== "pending") return;
  busy = true;
  const id = order.id;
  order = null;
  shown = "";
  showOnly("screenPick");
  try {
    await api("/api/orders/" + id + "/cancel", { method: "POST", body: {} });
    await api("/api/session/ack", { method: "POST", body: {} });
    await tick();
  } catch (e) {
    showToast(e.message);
    await tick();
  } finally {
    busy = false;
    if (latest) paint(latest);
  }
});

async function doDispense() {
  if (!order || busy) return;
  busy = true;
  try {
    order = await api("/api/orders/" + order.id + "/dispense", { method: "POST", body: {} });
    shown = "";
    await tick();
  } catch (e) {
    showToast(e.message);
  } finally {
    busy = false;
  }
}

document.getElementById("dispenseBtn").addEventListener("click", doDispense);
document.getElementById("retryBtn").addEventListener("click", doDispense);
document.getElementById("ackDone").addEventListener("click", finishView);
document.getElementById("ackBad").addEventListener("click", finishView);

function syncLinkFields() {
  const link = document.querySelector("input[name=link]:checked").value;
  const hint = document.getElementById("linkHint");
  const host = document.getElementById("espHost");
  document.getElementById("apFields").classList.toggle("hidden", link !== "ap");
  document.getElementById("wifiBtn").classList.toggle("hidden", link !== "ap");
  document.getElementById("hostWrap").classList.toggle("hidden", link === "usb");
  if (link === "lan") {
    hint.textContent = "Tablet dan ESP di Wi-Fi yang sama. Isi alamat IP ESP, misalnya 192.168.1.50. Server online tidak diperlukan.";
    document.getElementById("hostLabel").textContent = "Alamat IP ESP";
    host.placeholder = "192.168.1.50";
  } else if (link === "ap") {
    hint.textContent = "Tablet pindah ke Wi-Fi milik ESP. QRIS dan laporan menunggu sampai tablet kembali ke internet.";
    document.getElementById("hostLabel").textContent = "Alamat ESP";
    host.placeholder = "192.168.4.1";
  } else {
    hint.textContent = "Kabel USB adalah jalur utama. Katup tetap ditutup ESP jika tablet mati.";
  }
}

document.querySelectorAll("input[name=link]").forEach((input) => {
  input.addEventListener("change", () => {
    const link = document.querySelector("input[name=link]:checked").value;
    const host = document.getElementById("espHost");
    if (link === "lan" && host.value.trim() === "192.168.4.1") host.value = "";
    if (link === "ap" && !host.value.trim()) host.value = "192.168.4.1";
    syncLinkFields();
  });
});

document.getElementById("saveSettings").addEventListener("click", async () => {
  try {
    const saved = await api("/api/settings", { method: "POST", body: collect(), pin: sessionPin });
    latest = Object.assign({}, latest || {}, { products: saved.products });
    productSig = "";
    showToast("Pengaturan tersimpan");
    await tick();
  } catch (e) {
    showToast(e.message);
  }
});

document.getElementById("refillBtn").addEventListener("click", async () => {
  const liters = Number(document.getElementById("liters").value);
  if (!Number.isFinite(liters) || liters < 0) {
    showToast("Isi sisa air dalam liter");
    return;
  }
  try {
    await api("/api/refill", { method: "POST", body: { ml: Math.round(liters * 1000) }, pin: sessionPin });
    showToast("Sisa air disimpan");
    await tick();
  } catch (e) {
    showToast(e.message);
  }
});

document.getElementById("wifiBtn").addEventListener("click", async () => {
  try {
    await api("/api/settings", { method: "POST", body: collect(), pin: sessionPin });
    const result = await api("/api/wifi/connect", { method: "POST", body: {}, pin: sessionPin });
    showToast(result.message || "Permintaan terkirim");
  } catch (e) {
    showToast(e.message);
  }
});

document.getElementById("checkUi").addEventListener("click", async () => {
  try {
    const info = await api("/api/ui/check", { method: "POST", body: {}, pin: sessionPin });
    document.getElementById("updateMsg").textContent = info.message || "";
    document.getElementById("installUi").disabled = !info.available;
  } catch (e) {
    showToast(e.message);
  }
});

document.getElementById("installUi").addEventListener("click", async () => {
  try {
    const info = await api("/api/ui/install", { method: "POST", body: {}, pin: sessionPin });
    if (info.reload) location.replace("/?v=" + Date.now());
  } catch (e) {
    showToast(e.message);
  }
});

setInterval(loop, 500);
loop();
