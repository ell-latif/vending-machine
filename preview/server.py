"""Pratinjau browser: UI tablet + ESP nyata di COM12 (USB serial JSON)."""

from __future__ import annotations

import json
import threading
import time
import uuid
import urllib.error
import urllib.parse
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlparse

try:
    import serial
    from serial import SerialException
except ImportError as exc:  # pragma: no cover
    raise SystemExit("Pasang pyserial dulu: py -m pip install pyserial") from exc

ROOT = Path(__file__).resolve().parents[1] / "android" / "app" / "src" / "main" / "assets" / "www"
SETTINGS_FILE = Path(__file__).resolve().parent / "settings.json"
PORT = 8090
COM_PORT = "COM12"
BAUD = 115200
UI_VERSION = "1.0.9"
DEFAULT_SERVER = "https://app.insaf.id/api"

PRODUCTS = [
    {"sku": "19L", "ml": 19000, "price": 9500, "label": "Galon penuh 19 L", "volumeId": 0},
    {"sku": "10L", "ml": 10000, "price": 5000, "label": "10 liter", "volumeId": 0},
    {"sku": "5L", "ml": 5000, "price": 2500, "label": "5 liter", "volumeId": 0},
]

lock = threading.Lock()
meta = {
    "link": "usb",
    "espSsid": "",
    "espPassword": "",
    "espHost": "",
    "serverBase": DEFAULT_SERVER,
    "deviceToken": "",
    "userId": 0,
    "userName": "",
    "deviceId": "",
    "loginEmail": "",
    "loginPassword": "",
    "tankMl": 20000,
    "rateMl": 50,
    "ratePrice": 100,
    "pin": "2580",
    "active": None,
    "fails": 0,
    "lockUntil": 0,
    "esp": "sim",
    "espNote": "Menunggu COM12",
    "runBase": 0,
    "rinseEnabled": False,
}
orders: dict[str, dict] = {}
products = [dict(item) for item in PRODUCTS]

serial_lock = threading.Lock()
ser = None
serial_buf = ""


class ApiError(Exception):
    def __init__(self, status, message):
        super().__init__(message)
        self.status = status


def demo():
    token = meta["deviceToken"]
    return not token or token.startswith("preview-")


def live_session():
    return bool(meta["deviceToken"]) and not demo() and meta["userId"] > 0 and bool(meta["deviceId"])


def persist_settings():
    payload = {
        "serverBase": meta["serverBase"],
        "deviceToken": meta["deviceToken"],
        "userId": meta["userId"],
        "userName": meta["userName"],
        "deviceId": meta["deviceId"],
        "loginEmail": meta.get("loginEmail", ""),
        "loginPassword": meta.get("loginPassword", ""),
        "tankMl": meta["tankMl"],
        "rateMl": meta["rateMl"],
        "ratePrice": meta["ratePrice"],
        "pin": meta["pin"],
        "products": products,
    }
    SETTINGS_FILE.write_text(json.dumps(payload, ensure_ascii=False, indent=2), encoding="utf-8")


def load_settings():
    if not SETTINGS_FILE.exists():
        return
    try:
        data = json.loads(SETTINGS_FILE.read_text(encoding="utf-8"))
    except Exception as exc:
        print("Gagal baca settings.json:", exc)
        return
    if not isinstance(data, dict):
        return
    meta["serverBase"] = str(data.get("serverBase") or DEFAULT_SERVER).rstrip("/")
    meta["deviceToken"] = str(data.get("deviceToken") or "")
    meta["userId"] = int(data.get("userId") or 0)
    meta["userName"] = str(data.get("userName") or "")
    meta["deviceId"] = str(data.get("deviceId") or "")
    meta["loginEmail"] = str(data.get("loginEmail") or "")
    meta["loginPassword"] = str(data.get("loginPassword") or "")
    meta["tankMl"] = int(data.get("tankMl") or meta["tankMl"])
    meta["rateMl"] = max(50, int(data.get("rateMl") or 50))
    if meta["rateMl"] % 50:
        meta["rateMl"] = 50
    meta["ratePrice"] = int(data.get("ratePrice") if data.get("ratePrice") is not None else 100)
    pin = str(data.get("pin") or "").strip()
    if len(pin) == 4 and pin.isdigit():
        meta["pin"] = pin
    incoming = data.get("products") or []
    parsed = []
    for item in incoming:
        if not isinstance(item, dict):
            continue
        sku = str(item.get("sku") or "").strip()
        label = str(item.get("label") or "").strip()
        ml = int(item.get("ml") or 0)
        price = int(item.get("price") or 0)
        volume_id = int(item.get("volumeId") or item.get("id") or 0)
        if volume_id <= 0 and sku.isdigit():
            volume_id = int(sku)
        if not sku or not label or ml < 1 or ml > 20000 or price < 0:
            continue
        parsed.append({"sku": sku, "ml": ml, "price": price, "label": label, "volumeId": volume_id})
    if parsed:
        products[:] = parsed


def perform_login(email, password):
    email = str(email or "").strip()
    password = str(password or "")
    if not email or not password:
        raise ApiError(400, "Email dan kata sandi wajib")
    if not meta["deviceId"]:
        raise ApiError(400, "Isi ID perangkat Insaf dulu di pengaturan, lalu Simpan")
    meta["loginEmail"] = email
    meta["loginPassword"] = password
    response = insaf_request(
        "POST",
        "/login",
        {"email": email, "password": password},
        auth=False,
        timeout=15,
    )
    token = str(response.get("access_token") or "")
    if not token:
        raise ApiError(401, response.get("message") or "Login gagal")
    user = response.get("user") or {}
    user_id = int(user.get("id") or 0)
    user_name = str(user.get("name") or email)
    allow = response.get("allowDevice")
    allow_all = False
    devices = []
    if isinstance(allow, dict):
        device_id = str(allow.get("id_device") or "")
        if device_id.lower() == "all":
            allow_all = True
        elif device_id:
            devices.append(allow)
    elif isinstance(allow, list):
        for item in allow:
            if not isinstance(item, dict):
                continue
            device_id = str(item.get("id_device") or "")
            if device_id.lower() == "all":
                allow_all = True
            elif device_id:
                devices.append(item)
    if not allow_all:
        match = next((d for d in devices if str(d.get("id_device")) == meta["deviceId"]), None)
        if match is None:
            raise ApiError(403, "Akun tidak terdaftar di mesin ini")
        if str(match.get("status") or "").lower() != "allow":
            raise ApiError(403, str(match.get("keterangan") or "Mesin tidak tersedia"))
    meta["deviceToken"] = token
    meta["userId"] = user_id
    meta["userName"] = user_name
    refresh_volumes(replace_products=False)
    persist_settings()
    print("Login Insaf OK user=%s device=%s" % (user_name, meta["deviceId"]))
    return {
        "ok": True,
        "userId": user_id,
        "userName": user_name,
        "deviceId": meta["deviceId"],
        "message": "QRIS memakai Winpay sungguhan",
    }


def try_auto_login():
    if live_session():
        print("Sesi Insaf aktif user=%s device=%s" % (meta["userName"], meta["deviceId"]))
        return
    email = str(meta.get("loginEmail") or "").strip()
    password = str(meta.get("loginPassword") or "")
    if not email or not password or not meta["deviceId"]:
        return
    perform_login(email, password)
    print("Auto-login Insaf OK user=%s" % meta["userName"])


def insaf_request(method: str, path: str, body=None, auth=True, timeout=15):
    base = (meta["serverBase"] or DEFAULT_SERVER).rstrip("/")
    url = base + path
    data = None
    headers = {
        "Accept": "application/json",
        "User-Agent": "MesinAir-Preview/1.3",
    }
    if body is not None:
        data = json.dumps(body).encode("utf-8")
        headers["Content-Type"] = "application/json; charset=utf-8"
    if auth:
        token = meta["deviceToken"]
        if not token or token.startswith("preview-"):
            raise ApiError(401, "Login Insaf dulu untuk QRIS sungguhan")
        headers["Authorization"] = "Bearer " + token
    req = urllib.request.Request(url, data=data, headers=headers, method=method)
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            text = resp.read().decode("utf-8", errors="replace")
    except urllib.error.HTTPError as exc:
        text = exc.read().decode("utf-8", errors="replace")
        try:
            err = json.loads(text)
            message = err.get("message") or err.get("error") or ("Server menjawab %s" % exc.code)
        except Exception:
            message = "Server menjawab %s" % exc.code
        raise ApiError(exc.code if exc.code in (400, 401, 403, 404, 409, 422) else 409, message) from exc
    except urllib.error.URLError as exc:
        raise ApiError(409, "Tidak terjangkau app.insaf.id: %s" % exc.reason) from exc
    if not text:
        return {}
    try:
        return json.loads(text)
    except json.JSONDecodeError as exc:
        raise ApiError(409, "Jawaban Insaf bukan JSON") from exc


def parse_number(raw):
    if raw is None:
        return 0.0
    if isinstance(raw, (int, float)):
        return float(raw)
    text = str(raw).strip().replace("-", "0")
    try:
        return float(text)
    except ValueError:
        return 0.0


def refresh_volumes(replace_products=True):
    if not live_session():
        return
    response = insaf_request("GET", "/GetLastValue?id_device=" + urllib.parse.quote(meta["deviceId"]))
    if str(response.get("status", "")).lower() != "sukses":
        raise ApiError(409, response.get("message") or "Gagal GetLastValue")
    value = response.get("value") or {}
    listing = response.get("ListVolume") or []
    parsed = []
    for item in listing:
        if not isinstance(item, dict):
            continue
        volume_id = int(item.get("id") or 0)
        litter = parse_number(item.get("litter"))
        price = int(parse_number(item.get("price")))
        label = str(item.get("keterangan") or ("%s L" % int(litter))).strip()
        ml = max(1, min(20000, int(litter * 1000)))
        if volume_id <= 0 or price < 0:
            continue
        parsed.append({
            "sku": str(volume_id),
            "ml": ml,
            "price": price,
            "label": label,
            "volumeId": volume_id,
        })
    if replace_products and parsed:
        products[:] = parsed
    rinse1 = int(parse_number(value.get("firtsTimeAktif")))
    meta["rinseEnabled"] = bool(value.get("bilasAktif", rinse1 > 0)) and rinse1 > 0


def volume_id_of(product):
    volume_id = int(product.get("volumeId") or 0)
    if volume_id > 0:
        return volume_id
    sku = str(product.get("sku") or "").strip()
    if sku.isdigit():
        return int(sku)
    return 0


def create_qris(product):
    qty = 1
    query = {
        "totalPrice": product["price"],
        "id_device": meta["deviceId"],
        "user_id": meta["userId"],
    }
    volume_id = volume_id_of(product)
    if volume_id > 0:
        query["id_volume"] = volume_id
        query["qty"] = qty
    path = "/generate-qris?" + urllib.parse.urlencode(query)
    response = insaf_request("GET", path, auth=True, timeout=20)
    if str(response.get("status", "")).lower() != "sukses":
        raise ApiError(409, response.get("message") or "Gagal generate-qris")
    data = response.get("data") or {}
    order = response.get("order") or {}
    # Winpay kadang hanya mengirim qrUrl (gambar), qrContent kosong.
    # Jangan pakai order.qr_content: bisa QR statis hardcode merchant lain.
    qr = str(data.get("qrContent") or "").strip()
    qr_url = str(data.get("qrUrl") or data.get("qr_url") or "").strip()
    if not qr and not qr_url:
        raise ApiError(409, "Server tidak mengirim QR (qrContent/qrUrl kosong)")
    order_number = str(order.get("order_number") or "")
    if not order_number:
        raise ApiError(409, "order_number kosong")
    contract = str(order.get("contractId") or "")
    if not contract:
        info = data.get("additionalInfo") or {}
        contract = str(info.get("contractId") or "")
    amount_raw = order.get("amount")
    if isinstance(amount_raw, str):
        amount = int(amount_raw.split(".", 1)[0] or product["price"])
    else:
        amount = int(parse_number(amount_raw) or product["price"])
    expires_at = int(time.time() * 1000) + 7 * 60 * 1000
    info = data.get("additionalInfo") or {}
    expired_text = str(info.get("expiredAt") or order.get("expiredAt") or "")
    return {
        "id": order_number,
        "amount": amount,
        "qr": qr,
        "qrUrl": qr_url,
        "contractId": contract,
        "expiresAt": expires_at,
        "expiredText": expired_text,
    }


def poll_qris_once(order):
    if order.get("demo") or order.get("paymentMethod") != "QRIS|ONLINE" or order["status"] != "pending":
        return
    path = "/CekPymentLokal?order_number=" + urllib.parse.quote(order["id"])
    try:
        response = insaf_request("GET", path, auth=True, timeout=8)
    except ApiError as exc:
        print("poll QRIS:", exc)
        return
    data = response.get("data") or {}
    status = str(data.get("payment_status") or "").lower()
    now = int(time.time() * 1000)
    if status in ("success", "paid", "settlement"):
        order["status"] = "paid"
        order["paidAt"] = now
        print("QRIS lunas", order["id"])
    elif status in ("failed", "cancelled", "canceled", "expired", "expire"):
        order["status"] = "expired"
        order["error"] = "Pembayaran tidak berhasil atau dibatalkan"
    elif now > order["expiresAt"]:
        contract = order.get("contractId") or ""
        if contract:
            try:
                insaf_request(
                    "POST",
                    "/kiosk/orders/%s/cancel" % urllib.parse.quote(order["id"], safe=""),
                    {"contractId": contract, "reason": "timeout"},
                )
            except ApiError:
                pass
        order["status"] = "expired"
        order["error"] = "Waktu pembayaran habis"


def payment_loop():
    while True:
        time.sleep(3)
        with lock:
            pending = [o for o in orders.values() if o["status"] == "pending" and not o.get("demo") and o.get("paymentMethod") == "QRIS|ONLINE"]
            for order in pending:
                poll_qris_once(order)


def order_json(order):
    return {
        "id": order["id"],
        "sku": order["sku"],
        "label": order["label"],
        "ml": order["ml"],
        "amount": order["amount"],
        "status": order["status"],
        "qrText": order["qrText"],
        "qrUrl": order.get("qrUrl", ""),
        "demo": order["demo"],
        "simulated": order["simulated"],
        "expiresAt": order["expiresAt"],
        "dispensedMl": order["dispensedMl"],
        "error": order["error"],
        "paymentMethod": order.get("paymentMethod", "QRIS|ONLINE"),
        "contractId": order.get("contractId", ""),
    }


def today():
    now = time.localtime()
    start = time.time() - (now.tm_hour * 3600 + now.tm_min * 60 + now.tm_sec)
    start_ms = int(start * 1000)
    ml = money = count = 0
    for order in orders.values():
        if order["dispensedMl"] > 0 and order["createdAt"] >= start_ms:
            ml += order["dispensedMl"]
        if order["paidAt"] >= start_ms and order["status"] in ("paid", "dispensing", "done", "failed"):
            money += order["amount"]
        if order["status"] == "done" and order["doneAt"] >= start_ms:
            count += 1
    return {"ml": ml, "money": money, "count": count}


def clear_stale_active():
    order = orders.get(meta["active"] or "")
    if not order or order["status"] not in ("pending", "paid", "dispensing"):
        meta["active"] = None


def state():
    clear_stale_active()
    return {
        "esp": meta["esp"],
        "link": "usb",
        "demo": demo(),
        "live": True,
        "uiVersion": UI_VERSION,
        "tankMl": meta["tankMl"],
        "today": today(),
        "pendingSync": 0,
        "products": products,
        "rateMl": meta["rateMl"],
        "ratePrice": meta["ratePrice"],
        "activeOrderId": meta["active"],
        "wifiNote": meta["espNote"],
        "loggedIn": bool(meta["userId"] and meta["deviceToken"]),
        "userName": meta["userName"],
        "userId": meta["userId"],
        "deviceId": meta["deviceId"],
        "rinseEnabled": meta["rinseEnabled"],
    }


def check_pin(pin):
    now = time.time()
    if now < meta["lockUntil"]:
        raise ApiError(403, "Terlalu banyak percobaan. Tunggu sebentar.")
    if pin != meta["pin"]:
        meta["fails"] += 1
        if meta["fails"] >= 5:
            meta["lockUntil"] = now + 30
            meta["fails"] = 0
        raise ApiError(401, "PIN salah")
    meta["fails"] = 0


def close_serial():
    global ser, serial_buf
    with serial_lock:
        if ser is not None:
            try:
                ser.close()
            except Exception:
                pass
        ser = None
        serial_buf = ""
    meta["esp"] = "sim"
    meta["espNote"] = "COM12 putus"


def open_serial():
    global ser, serial_buf
    with serial_lock:
        if ser is not None and getattr(ser, "is_open", False):
            return True
        try:
            port = serial.Serial()
            port.port = COM_PORT
            port.baudrate = BAUD
            port.timeout = 0.05
            port.write_timeout = 1.0
            port.dtr = False
            port.rts = False
            port.open()
            port.dtr = False
            port.rts = False
            ser = port
            serial_buf = ""
            meta["esp"] = "usb"
            meta["espNote"] = "USB %s tersambung" % COM_PORT
            print("ESP tersambung di", COM_PORT)
            try:
                port.write(b'{"cmd":"status"}\n')
            except Exception:
                pass
            return True
        except Exception as exc:
            ser = None
            meta["esp"] = "sim"
            meta["espNote"] = "COM12 belum siap: %s" % exc
            return False


def send_esp(payload: dict) -> bool:
    line = (json.dumps(payload, separators=(",", ":")) + "\n").encode("utf-8")
    with serial_lock:
        if ser is None or not getattr(ser, "is_open", False):
            return False
        try:
            ser.write(line)
            return True
        except Exception as exc:
            print("gagal kirim ESP:", exc)
            return False


def apply_esp_line(line: str):
    line = line.strip()
    if not line or line[0] != "{":
        if line:
            print("ESP:", line)
        return
    try:
        obj = json.loads(line)
    except json.JSONDecodeError:
        print("ESP:", line)
        return
    if "state" not in obj:
        print("ESP:", line)
        return

    order_id = meta["active"]
    order = orders.get(order_id or "")
    if not order or order["status"] != "dispensing":
        return

    total = meta["runBase"] + int(obj.get("ml") or 0)
    if total < order["dispensedMl"]:
        total = order["dispensedMl"]
    delta = total - order["dispensedMl"]
    if delta > 0:
        take = min(delta, meta["tankMl"], order["ml"] - order["dispensedMl"])
        order["dispensedMl"] += take
        meta["tankMl"] -= take

    state_name = str(obj.get("state") or "")
    msg = str(obj.get("msg") or "")
    if state_name == "done" or order["dispensedMl"] >= order["ml"]:
        order["status"] = "done"
        order["doneAt"] = int(time.time() * 1000)
        order["error"] = ""
        order["dispensedMl"] = min(order["dispensedMl"], order["ml"])
        return
    if state_name == "error":
        order["status"] = "failed"
        order["error"] = msg or "ESP menghentikan pengisian"
        return
    if meta["tankMl"] <= 0 and order["dispensedMl"] < order["ml"]:
        order["status"] = "failed"
        order["error"] = "Air di tangki habis"
        send_esp({"cmd": "stop"})


def read_serial():
    global serial_buf
    with serial_lock:
        if ser is None or not getattr(ser, "is_open", False):
            return
        try:
            chunk = ser.read(4096)
        except Exception:
            chunk = b""
            close_needed = True
        else:
            close_needed = False
    if close_needed:
        close_serial()
        return
    if not chunk:
        return
    serial_buf += chunk.decode("utf-8", errors="replace")
    while "\n" in serial_buf or "\r" in serial_buf:
        if "\n" in serial_buf:
            line, serial_buf = serial_buf.split("\n", 1)
        else:
            line, serial_buf = serial_buf.split("\r", 1)
        with lock:
            apply_esp_line(line)


def serial_loop():
    last_try = 0.0
    while True:
        now = time.time()
        if meta["esp"] != "usb" and now - last_try > 2.0:
            last_try = now
            open_serial()
        read_serial()
        time.sleep(0.05)


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        print("%s %s" % (self.command, self.path.split("?")[0]))

    def do_GET(self):
        parsed = urlparse(self.path)
        path = parsed.path.rstrip("/") or "/"
        if path.startswith("/api/"):
            self.api("GET", path, {})
            return
        self.file(path)

    def do_POST(self):
        parsed = urlparse(self.path)
        path = parsed.path.rstrip("/") or "/"
        length = int(self.headers.get("Content-Length") or 0)
        raw = self.rfile.read(length).decode("utf-8") if length else ""
        try:
            body = json.loads(raw) if raw else {}
        except json.JSONDecodeError:
            body = {}
        if not isinstance(body, dict):
            body = {}
        self.api("POST", path, body)

    def file(self, path):
        rel = "index.html" if path == "/" else path.lstrip("/")
        target = (ROOT / rel).resolve()
        if ROOT.resolve() not in target.parents and target != ROOT.resolve():
            self.send_json(403, {"error": "Dilarang"})
            return
        if not target.is_file():
            self.send_json(404, {"error": "Tidak ditemukan"})
            return
        ext = target.suffix.lower()
        mime = {
            ".html": "text/html; charset=utf-8",
            ".css": "text/css; charset=utf-8",
            ".js": "text/javascript; charset=utf-8",
            ".json": "application/json; charset=utf-8",
            ".txt": "text/plain; charset=utf-8",
        }.get(ext, "application/octet-stream")
        data = target.read_bytes()
        self.send_response(200)
        self.send_header("Content-Type", mime)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def send_json(self, status, payload):
        data = json.dumps(payload, ensure_ascii=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def pin_of(self, body):
        return body.get("pin") or self.headers.get("X-Pin") or ""

    def api(self, method, path, body):
        parts = [part for part in path.split("/") if part]
        try:
            with lock:
                payload = self.route(method, parts, body)
            self.send_json(200, payload)
        except ApiError as exc:
            self.send_json(exc.status, {"error": str(exc)})
        except Exception as exc:
            self.send_json(500, {"error": str(exc)})

    def route(self, method, parts, body):
        if parts == ["api", "state"] and method == "GET":
            return state()
        if parts == ["api", "orders"] and method == "POST":
            return self.create_order(body)
        if parts == ["api", "login"] and method == "POST":
            return self.login(body)
        if parts == ["api", "logout"] and method == "POST":
            meta["deviceToken"] = ""
            meta["userId"] = 0
            meta["userName"] = ""
            persist_settings()
            return {"ok": True}
        if parts == ["api", "config"] and method == "POST":
            refresh_volumes(replace_products=True)
            persist_settings()
            return {"ok": True, "demo": demo(), "products": products, "rinseEnabled": meta["rinseEnabled"]}
        if parts == ["api", "pin"] and method == "POST":
            check_pin(self.pin_of(body))
            return {"ok": True}
        if parts == ["api", "settings"] and method == "GET":
            check_pin(self.headers.get("X-Pin") or "")
            return self.settings()
        if parts == ["api", "settings"] and method == "POST":
            return self.save_settings(body)
        if parts == ["api", "refill"] and method == "POST":
            check_pin(self.pin_of(body))
            ml = int(body.get("ml", -1))
            if ml < 0 or ml > 500000:
                raise ApiError(400, "Sisa air di luar batas")
            meta["tankMl"] = ml
            return {"ok": True, "tankMl": ml}
        if parts[:2] == ["api", "session"] and method == "POST":
            order = orders.get(meta["active"] or "")
            if order and order["status"] not in ("pending", "paid", "dispensing"):
                meta["active"] = None
            return {"ok": True}
        if parts == ["api", "wifi", "connect"] and method == "POST":
            check_pin(self.pin_of(body))
            raise ApiError(400, "Pratinjau ini hanya USB COM12")
        if parts == ["api", "ui", "check"] and method == "POST":
            check_pin(self.pin_of(body))
            return {"current": UI_VERSION, "available": None, "message": "Pratinjau lokal memakai UI aset tablet."}
        if parts == ["api", "ui", "install"] and method == "POST":
            check_pin(self.pin_of(body))
            raise ApiError(409, "Tidak ada paket UI untuk dipasang di pratinjau")
        if len(parts) == 3 and parts[:2] == ["api", "orders"] and method == "GET":
            order = orders.get(parts[2])
            if not order:
                raise ApiError(404, "Transaksi tidak ditemukan")
            return order_json(order)
        if len(parts) == 4 and parts[:2] == ["api", "orders"] and method == "POST":
            order = orders.get(parts[2])
            if not order:
                raise ApiError(404, "Transaksi tidak ditemukan")
            action = parts[3]
            if action == "simulate-pay":
                return self.simulate(order)
            if action == "cash":
                return self.confirm_cash(order, bool(body.get("accepted", True)))
            if action == "cancel":
                return self.cancel(order)
            if action == "dispense":
                return self.dispense(order)
        raise ApiError(404, "Tidak ditemukan")

    def login(self, body):
        return perform_login(body.get("email"), body.get("password"))

    def create_order(self, body):
        if meta["active"]:
            current = orders.get(meta["active"])
            if current and current["status"] in ("pending", "paid", "dispensing"):
                raise ApiError(409, "Selesaikan transaksi yang masih tampil")
            meta["active"] = None
        pay = str(body.get("pay") or "qris").lower()
        method = "OFFLINE" if pay in ("cash", "tunai", "offline") else "QRIS|ONLINE"
        sku = str(body.get("sku") or "")
        if sku == "custom":
            ml = int(body.get("ml") or 0)
            step = max(50, int(meta["rateMl"] or 50))
            if ml < step or ml > 20000:
                raise ApiError(400, "Ukuran manual antara %s dan 20000 ml" % step)
            if ml % step != 0:
                raise ApiError(400, "Ukuran manual harus kelipatan %s ml" % step)
            if meta["tankMl"] < ml:
                raise ApiError(409, "Sisa air tidak cukup")
            blocks = (ml + step - 1) // step
            product = {
                "sku": "custom",
                "ml": ml,
                "price": blocks * int(meta["ratePrice"]),
                "label": "%s ml" % ml,
                "volumeId": 0,
            }
        else:
            product = next((item for item in products if item["sku"] == sku), None)
            if not product:
                raise ApiError(404, "Ukuran tidak dikenal")
            if meta["tankMl"] < product["ml"]:
                raise ApiError(409, "Sisa air tidak cukup")
        now = int(time.time() * 1000)
        if method == "QRIS|ONLINE" and live_session():
            quote = create_qris(product)
            order = {
                "id": quote["id"],
                "sku": product["sku"],
                "label": product["label"],
                "ml": product["ml"],
                "amount": quote["amount"],
                "status": "pending",
                "qrText": quote["qr"],
                "qrUrl": quote.get("qrUrl", ""),
                "demo": False,
                "simulated": False,
                "createdAt": now,
                "paidAt": 0,
                "doneAt": 0,
                "expiresAt": quote["expiresAt"],
                "dispensedMl": 0,
                "error": "",
                "paymentMethod": "QRIS|ONLINE",
                "contractId": quote["contractId"],
            }
            orders[order["id"]] = order
            meta["active"] = order["id"]
            print("QRIS live", order["id"], "Rp", order["amount"])
            return order_json(order)
        if method == "QRIS|ONLINE" and not live_session():
            raise ApiError(401, "Login Insaf dulu (pengaturan) agar QRIS ke Winpay")
        order_id = str(uuid.uuid4())
        order = {
            "id": order_id,
            "sku": product["sku"],
            "label": product["label"],
            "ml": product["ml"],
            "amount": product["price"],
            "status": "pending",
            "qrText": "",
            "qrUrl": "",
            "demo": demo(),
            "simulated": False,
            "createdAt": now,
            "paidAt": 0,
            "doneAt": 0,
            "expiresAt": now + 30 * 60 * 1000,
            "dispensedMl": 0,
            "error": "",
            "paymentMethod": "OFFLINE",
            "contractId": "",
        }
        orders[order_id] = order
        meta["active"] = order_id
        return order_json(order)

    def confirm_cash(self, order, accepted):
        if order.get("paymentMethod") != "OFFLINE":
            raise ApiError(409, "Bukan order tunai")
        if order["status"] != "pending":
            return order_json(order)
        if not accepted:
            order["status"] = "cancelled"
            order["error"] = "Tunai dibatalkan"
            if meta["active"] == order["id"]:
                meta["active"] = None
            return order_json(order)
        order["status"] = "paid"
        order["paidAt"] = int(time.time() * 1000)
        return order_json(order)

    def simulate(self, order):
        if not order["demo"]:
            raise ApiError(403, "Simulasi hanya untuk mode uji")
        if order["status"] != "pending":
            return order_json(order)
        order["status"] = "paid"
        order["paidAt"] = int(time.time() * 1000)
        return order_json(order)

    def cancel(self, order):
        if order["status"] == "dispensing":
            send_esp({"cmd": "stop"})
            order["status"] = "failed"
            order["error"] = "Dibatalkan"
            return order_json(order)
        if order["status"] != "pending":
            raise ApiError(409, "Transaksi ini tidak bisa dibatalkan")
        if not order.get("demo") and order.get("contractId"):
            try:
                insaf_request(
                    "POST",
                    "/kiosk/orders/%s/cancel" % urllib.parse.quote(order["id"], safe=""),
                    {"contractId": order["contractId"], "reason": "user_cancel"},
                )
            except ApiError as exc:
                print("batal Insaf:", exc)
        order["status"] = "cancelled"
        order["error"] = "Dibatalkan"
        if meta["active"] == order["id"]:
            meta["active"] = None
        return order_json(order)

    def dispense(self, order):
        if order["status"] not in ("paid", "failed"):
            raise ApiError(409, "Air hanya bisa keluar setelah pembayaran diterima")
        left = order["ml"] - order["dispensedMl"]
        if left <= 0:
            raise ApiError(409, "Volume sudah terpenuhi")
        if meta["tankMl"] < left:
            raise ApiError(409, "Sisa air tidak cukup")
        if meta["esp"] != "usb":
            open_serial()
        if meta["esp"] != "usb":
            raise ApiError(409, "ESP belum di COM12. Tutup Serial Monitor lalu jalankan ulang pratinjau.")
        meta["runBase"] = order["dispensedMl"]
        ok = send_esp({"cmd": "dispense", "ml": left, "order": order["id"]})
        if not ok:
            close_serial()
            raise ApiError(409, "Perintah ke ESP gagal")
        order["status"] = "dispensing"
        order["simulated"] = False
        order["error"] = ""
        return order_json(order)

    def settings(self):
        return {
            "link": "usb",
            "espSsid": "",
            "espPassword": "",
            "espHost": "",
            "serverBase": meta["serverBase"] or DEFAULT_SERVER,
            "deviceToken": meta["deviceToken"],
            "userId": meta["userId"],
            "userName": meta["userName"],
            "loggedIn": bool(meta["userId"] and meta["deviceToken"]),
            "deviceId": meta["deviceId"],
            "loginEmail": meta.get("loginEmail", ""),
            "loginPassword": meta.get("loginPassword", ""),
            "products": products,
            "rateMl": meta["rateMl"],
            "ratePrice": meta["ratePrice"],
            "tankMl": meta["tankMl"],
            "uiVersion": UI_VERSION,
        }

    def save_settings(self, body):
        check_pin(self.pin_of(body))
        server = str(body.get("serverBase") or "").strip().rstrip("/")
        if server and not server.startswith("http://") and not server.startswith("https://"):
            raise ApiError(400, "Alamat server harus diawali http:// atau https://")
        new_pin = str(body.get("newPin") or "").strip()
        if new_pin and (len(new_pin) != 4 or not new_pin.isdigit()):
            raise ApiError(400, "PIN baru harus 4 angka")
        incoming = body.get("products") or []
        parsed = []
        for item in incoming:
            sku = str(item.get("sku") or "").strip()
            label = str(item.get("label") or "").strip()
            ml = int(item.get("ml") or 0)
            price = int(item.get("price") or 0)
            volume_id = int(item.get("volumeId") or item.get("id") or 0)
            if volume_id <= 0 and sku.isdigit():
                volume_id = int(sku)
            if not sku or not label or ml < 1 or ml > 20000 or price < 0:
                raise ApiError(400, "Daftar harga tidak valid")
            parsed.append({"sku": sku, "ml": ml, "price": price, "label": label, "volumeId": volume_id})
        if parsed:
            products[:] = parsed
        step = int(body.get("rateMl") or meta["rateMl"] or 50)
        unit = int(body.get("ratePrice") if body.get("ratePrice") is not None else meta["ratePrice"])
        if step < 50 or step > 1000 or step % 50 != 0 or unit < 0 or unit > 1000000:
            raise ApiError(400, "Tarif tidak valid (kelipatan ml minimal 50)")
        meta["rateMl"] = step
        meta["ratePrice"] = unit
        meta["link"] = "usb"
        meta["espSsid"] = ""
        meta["espPassword"] = ""
        meta["espHost"] = ""
        meta["serverBase"] = server or DEFAULT_SERVER
        if "deviceToken" in body:
            meta["deviceToken"] = str(body.get("deviceToken") or "").strip()
        if "deviceId" in body:
            meta["deviceId"] = str(body.get("deviceId") or "").strip()
        if "loginEmail" in body:
            meta["loginEmail"] = str(body.get("loginEmail") or "").strip()
        if "loginPassword" in body:
            password = str(body.get("loginPassword") or "")
            if password:
                meta["loginPassword"] = password
        if new_pin:
            meta["pin"] = new_pin
        persist_settings()
        return self.settings()


def main():
    load_settings()
    open_serial()
    threading.Thread(target=serial_loop, daemon=True).start()
    threading.Thread(target=payment_loop, daemon=True).start()
    try:
        try_auto_login()
    except Exception as exc:
        print("Auto-login:", exc)
    server = ThreadingHTTPServer(("127.0.0.1", PORT), Handler)
    print("Pratinjau browser http://127.0.0.1:%s/" % PORT)
    print("Acuan API: Insaf-Kiosk-Handoff-v1.0  |  ESP USB %s @ %s" % (COM_PORT, BAUD))
    print("QRIS live: kredensial tersimpan; logout hanya hapus sesi")
    server.serve_forever()


if __name__ == "__main__":
    main()
