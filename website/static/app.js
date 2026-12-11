const login = document.querySelector("#login");
const desk = document.querySelector("#desk");
const loginError = document.querySelector("#login-error");
const toast = document.querySelector("#toast");
let timer = 0;

function rupiah(value) {
  return "Rp " + Number(value || 0).toLocaleString("id-ID");
}

function liters(ml) {
  return (Number(ml || 0) / 1000).toLocaleString("id-ID", { maximumFractionDigits: 1 }) + " L";
}

function clock(ms) {
  if (!ms) return "—";
  return new Intl.DateTimeFormat("id-ID", {
    timeZone: "Asia/Jakarta",
    hour: "2-digit",
    minute: "2-digit",
    day: "2-digit",
    month: "short",
  }).format(new Date(Number(ms)));
}

function showToast(text) {
  toast.hidden = false;
  toast.textContent = text;
  clearTimeout(showToast._t);
  showToast._t = setTimeout(() => { toast.hidden = true; }, 2400);
}

async function api(path, options) {
  const response = await fetch(path, {
    credentials: "same-origin",
    headers: { "Content-Type": "application/json" },
    ...options,
  });
  const data = await response.json().catch(() => ({}));
  if (response.status === 401 && path !== "/admin/login") {
    showLogin();
    throw new Error(data.error || "Masuk dulu");
  }
  if (!response.ok) throw new Error(data.error || "Gagal");
  return data;
}

function showLogin() {
  clearInterval(timer);
  desk.hidden = true;
  login.hidden = false;
}

function showDesk() {
  login.hidden = true;
  desk.hidden = false;
  document.querySelector("#origin").textContent = "Alamat tablet: " + location.origin;
}

function qrSvg(text) {
  if (window.qrcode && qrcode.stringToBytesFuncs) {
    qrcode.stringToBytes = qrcode.stringToBytesFuncs["UTF-8"];
  }
  const qr = qrcode(0, "M");
  qr.addData(text || "");
  qr.make();
  return qr.createSvgTag(3, 0);
}

let drawn = "";

function render(data) {
  const signature = JSON.stringify(data);
  if (signature === drawn) return;
  drawn = signature;
  document.querySelector("#money").textContent = rupiah(data.money_today);
  document.querySelector("#waiting").textContent = String(data.pending.length);
  document.querySelector("#machines").textContent = String(data.devices.length);

  const pending = document.querySelector("#pending");
  pending.innerHTML = data.pending.length ? "" : '<p class="empty">Tidak ada tagihan yang menunggu.</p>';
  for (const bill of data.pending) {
    const node = document.createElement("div");
    node.className = "bill";
    node.innerHTML = `
      <div class="qr">${qrSvg(bill.qr)}</div>
      <div class="stack">
        <strong>${rupiah(bill.amount)} · ${bill.ml} ml</strong>
        <span class="muted">${bill.device_id || "perangkat"} · ${clock(bill.created_at)}</span>
      </div>`;
    const button = document.createElement("button");
    button.type = "button";
    button.textContent = "Tandai lunas";
    button.addEventListener("click", () => settle(bill.id, button));
    node.append(button);
    pending.append(node);
  }

  const devices = document.querySelector("#devices");
  devices.innerHTML = data.devices.length ? "" : '<p class="empty">Belum ada tablet yang mengirim laporan.</p>';
  for (const device of data.devices) {
    const node = document.createElement("div");
    node.className = "device";
    node.innerHTML = `
      <div class="stack">
        <strong>${device.id}</strong>
        <span class="muted">Terakhir ${clock(device.seen_at)}</span>
      </div>
      <div class="stack">
        <span>Sisa ${liters(device.tank_ml)}</span>
        <span class="muted">Keluar ${liters(device.out_today_ml)} · ${rupiah(device.money_today)}</span>
      </div>`;
    devices.append(node);
  }

  const orders = document.querySelector("#orders");
  orders.innerHTML = data.orders.length ? "" : '<p class="empty">Belum ada transaksi yang dikirim tablet.</p>';
  for (const order of data.orders) {
    const node = document.createElement("div");
    node.className = "order";
    const note = order.pay_demo ? "uji tablet" : order.simulated ? "katup tidak jalan" : order.status;
    node.innerHTML = `
      <div class="stack">
        <strong>${order.ml} ml · ${rupiah(order.amount)}</strong>
        <span class="muted">${order.device_id} · ${clock(order.created_at)}</span>
      </div>
      <span>${note}</span>`;
    orders.append(node);
  }

  const rateMl = document.querySelector("#rate-ml");
  const ratePrice = document.querySelector("#rate-price");
  if (document.activeElement !== rateMl) rateMl.value = data.rateMl ?? 10;
  if (document.activeElement !== ratePrice) ratePrice.value = data.ratePrice ?? 100;

  const form = document.querySelector("#prices");
  if (!form.dataset.ready) {
    form.innerHTML = "";
    for (const product of data.products) {
      const row = document.createElement("label");
      row.className = "price-row";
      row.innerHTML = `<span>${product.label}</span>`;
      const input = document.createElement("input");
      input.type = "number";
      input.min = "0";
      input.value = product.price;
      input.dataset.sku = product.sku;
      input.dataset.ml = product.ml;
      input.dataset.label = product.label;
      row.append(input);
      form.append(row);
    }
    const save = document.createElement("button");
    save.type = "submit";
    save.textContent = "Simpan harga";
    form.append(save);
    form.dataset.ready = "1";
  }

  const ui = data.ui || {};
  document.querySelector("#ui-note").textContent = ui.ready
    ? `Versi ${ui.version} siap diunduh tablet. Kode cek ${ui.sha256.slice(0, 12)}.`
    : "Paket tampilan belum siap.";
}

async function refresh() {
  render(await api("/admin/overview"));
}

async function settle(id, button) {
  button.disabled = true;
  try {
    await api("/admin/payments/" + id + "/paid", { method: "POST", body: "{}" });
    showToast("Tagihan ditandai lunas. Tablet akan membuka tombol air.");
    await refresh();
  } catch (error) {
    button.disabled = false;
    showToast(error.message);
  }
}

document.querySelector("#login-form").addEventListener("submit", async (event) => {
  event.preventDefault();
  loginError.hidden = true;
  try {
    await api("/admin/login", {
      method: "POST",
      body: JSON.stringify({ pin: document.querySelector("#pin").value }),
    });
    showDesk();
    await refresh();
    timer = setInterval(() => {
      refresh().catch((error) => showToast(error.message));
    }, 4000);
  } catch (error) {
    loginError.hidden = false;
    loginError.textContent = error.message;
  }
});

document.querySelector("#logout").addEventListener("click", async () => {
  await api("/admin/logout", { method: "POST", body: "{}" }).catch(() => {});
  showLogin();
});

document.querySelector("#test-pay").addEventListener("click", async (event) => {
  const button = event.currentTarget;
  button.disabled = true;
  try {
    await fetch("/v1/payments", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ device_id: "uji-situs", sku: "100", ml: 100 }),
    }).then(async (response) => {
      const data = await response.json();
      if (!response.ok) throw new Error(data.error || "Gagal membuat tagihan");
    });
    showToast("Tagihan uji dibuat");
    await refresh();
  } catch (error) {
    showToast(error.message);
  } finally {
    button.disabled = false;
  }
});

document.querySelector("#rate").addEventListener("submit", async (event) => {
  event.preventDefault();
  try {
    await api("/admin/rate", {
      method: "POST",
      body: JSON.stringify({
        rateMl: Number(document.querySelector("#rate-ml").value),
        ratePrice: Number(document.querySelector("#rate-price").value),
      }),
    });
    showToast("Tarif tersimpan");
    await refresh();
  } catch (error) {
    showToast(error.message);
  }
});

document.querySelector("#prices").addEventListener("submit", async (event) => {
  event.preventDefault();
  const products = [...event.currentTarget.querySelectorAll("input")].map((input) => ({
    sku: input.dataset.sku,
    ml: Number(input.dataset.ml),
    label: input.dataset.label,
    price: Number(input.value),
  }));
  try {
    await api("/admin/catalog", { method: "POST", body: JSON.stringify({ products }) });
    showToast("Harga tersimpan");
  } catch (error) {
    showToast(error.message);
  }
});

refresh().then(() => {
  showDesk();
  timer = setInterval(() => {
    refresh().catch((error) => showToast(error.message));
  }, 4000);
}).catch(() => showLogin());
