"""Situs laporan Mesin Air dan API untuk tablet."""

import hashlib
import json
import sqlite3
import threading
import time
import uuid
import zipfile
from datetime import datetime, timedelta, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlparse

ROOT = Path(__file__).resolve().parent
STATIC = ROOT / "static"
DATA = ROOT / "data"
UI_SRC = ROOT.parent / "android" / "app" / "src" / "main" / "assets" / "www"
ZIP_PATH = DATA / "mesin-air-ui.zip"
DB_PATH = DATA / "mesin.db"
JKT = timezone(timedelta(hours=7))

with (ROOT / "config.json").open(encoding="utf-8") as handle:
    CONFIG = json.load(handle)

PORT = int(CONFIG.get("port") or 8080)
LOCK = threading.Lock()
SESSIONS = {}
PIN_FAILS = {"count": 0, "until": 0}


def now_ms():
    return int(time.time() * 1000)


def connect():
    DATA.mkdir(parents=True, exist_ok=True)
    db = sqlite3.connect(DB_PATH, check_same_thread=False)
    db.row_factory = sqlite3.Row
    db.execute("PRAGMA journal_mode=WAL")
    db.executescript(
        """
        CREATE TABLE IF NOT EXISTS products (
          sku TEXT PRIMARY KEY,
          ml INTEGER NOT NULL,
          price INTEGER NOT NULL,
          label TEXT NOT NULL
        );
        CREATE TABLE IF NOT EXISTS settings (
          key TEXT PRIMARY KEY,
          value TEXT NOT NULL
        );
        CREATE TABLE IF NOT EXISTS devices (
          id TEXT PRIMARY KEY,
          tank_ml INTEGER,
          out_today_ml INTEGER,
          money_today INTEGER,
          seen_at INTEGER
        );
        CREATE TABLE IF NOT EXISTS orders (
          id TEXT PRIMARY KEY,
          device_id TEXT,
          sku TEXT,
          ml INTEGER,
          amount INTEGER,
          status TEXT,
          dispensed_ml INTEGER,
          simulated INTEGER,
          pay_demo INTEGER,
          created_at INTEGER,
          paid_at INTEGER,
          done_at INTEGER
        );
        CREATE TABLE IF NOT EXISTS payments (
          id TEXT PRIMARY KEY,
          device_id TEXT,
          sku TEXT,
          ml INTEGER,
          amount INTEGER,
          qr TEXT,
          status TEXT,
          expires_at INTEGER,
          created_at INTEGER
        );
        """
    )
    count = db.execute("SELECT COUNT(*) FROM products").fetchone()[0]
    if count == 0:
        db.executemany(
            "INSERT INTO products (sku, ml, price, label) VALUES (?, ?, ?, ?)",
            [
                ("100", 100, 1000, "100 ml"),
                ("250", 250, 2000, "250 ml"),
                ("500", 500, 3500, "500 ml"),
                ("1000", 1000, 6000, "1 liter"),
            ],
        )
        db.commit()
    db.executemany(
        "INSERT INTO settings (key, value) VALUES (?, ?) ON CONFLICT(key) DO NOTHING",
        [("rate_ml", "10"), ("rate_price", "100")],
    )
    db.commit()
    return db


DB = connect()


def build_ui_zip():
    if not UI_SRC.is_dir():
        return ""
    DATA.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(ZIP_PATH, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        for path in UI_SRC.rglob("*"):
            if not path.is_file() or path.name == "mock.json":
                continue
            archive.write(path, path.relative_to(UI_SRC).as_posix())
    digest = hashlib.sha256(ZIP_PATH.read_bytes()).hexdigest()
    return digest


UI_SHA = build_ui_zip()


def ui_version():
    file = UI_SRC / "version.txt"
    if not file.is_file():
        return "1.0.1"
    return file.read_text(encoding="utf-8").strip() or "1.0.1"


def rows(query, args=()):
    with LOCK:
        return [dict(row) for row in DB.execute(query, args).fetchall()]


def one(query, args=()):
    found = rows(query, args)
    return found[0] if found else None


def write(query, args=()):
    with LOCK:
        DB.execute(query, args)
        DB.commit()


def products():
    return rows("SELECT sku, ml, price, label FROM products ORDER BY ml")


def rate():
    found = {item["key"]: item["value"] for item in rows("SELECT key, value FROM settings")}
    step = int(found.get("rate_ml") or 10)
    unit = int(found.get("rate_price") or 100)
    return max(1, min(step, 1000)), max(0, min(unit, 1000000))


def price_for(ml, step, unit):
    blocks = (ml + step - 1) // step
    return blocks * unit


class ApiError(Exception):
    def __init__(self, status, message):
        super().__init__(message)
        self.status = status


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        print("%s %s" % (self.command, urlparse(self.path).path))

    def do_GET(self):
        self.route("GET")

    def do_POST(self):
        self.route("POST")

    def route(self, method):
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
        try:
            if path.startswith("/v1/") or path.startswith("/admin/") or path == "/ui/mesin-air.zip":
                payload, status, extra = self.api(method, path, body)
                if extra == "file":
                    self.send_file(payload, "application/zip")
                    return
                self.send_json(status, payload)
                return
            if method != "GET":
                self.send_json(405, {"error": "Metode tidak didukung"})
                return
            rel = "index.html" if path == "/" else path.lstrip("/")
            target = (STATIC / rel).resolve()
            if STATIC.resolve() not in target.parents and target != STATIC.resolve():
                self.send_json(403, {"error": "Dilarang"})
                return
            if not target.is_file():
                self.send_json(404, {"error": "Tidak ditemukan"})
                return
            mime = {
                ".html": "text/html; charset=utf-8",
                ".css": "text/css; charset=utf-8",
                ".js": "text/javascript; charset=utf-8",
                ".json": "application/json; charset=utf-8",
            }.get(target.suffix.lower(), "application/octet-stream")
            self.send_file(target.read_bytes(), mime)
        except ApiError as exc:
            self.send_json(exc.status, {"error": str(exc)})
        except Exception as exc:
            self.send_json(500, {"error": str(exc)})

    def send_file(self, data, mime):
        self.send_response(200)
        self.send_header("Content-Type", mime)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def session_id(self):
        cookie = self.headers.get("Cookie") or ""
        for part in cookie.split(";"):
            name, _, value = part.strip().partition("=")
            if name == "mesin_session":
                return value
        return ""

    def logged_in(self):
        token = self.session_id()
        expiry = SESSIONS.get(token)
        if not expiry or expiry < time.time():
            SESSIONS.pop(token, None)
            return False
        return True

    def require_admin(self):
        if not self.logged_in():
            raise ApiError(401, "Masuk dulu")

    def require_device(self):
        expected = str(CONFIG.get("device_token") or "")
        if not expected:
            return
        header = self.headers.get("Authorization") or ""
        if header != "Bearer " + expected:
            raise ApiError(401, "Token perangkat salah")

    def api(self, method, path, body):
        parts = [part for part in path.split("/") if part]
        if parts == ["v1", "catalog"] and method == "GET":
            self.require_device()
            return {"products": products()}, 200, None
        if parts == ["v1", "payments"] and method == "POST":
            self.require_device()
            return self.create_payment(body), 200, None
        if len(parts) == 3 and parts[:2] == ["v1", "payments"] and method == "GET":
            self.require_device()
            return self.payment_status(parts[2]), 200, None
        if parts == ["v1", "sync"] and method == "POST":
            self.require_device()
            return self.sync(body), 200, None
        if parts == ["v1", "ui", "version"] and method == "GET":
            self.require_device()
            return self.ui_info(), 200, None
        if parts == ["ui", "mesin-air.zip"] and method == "GET":
            if not ZIP_PATH.is_file():
                raise ApiError(404, "Paket UI belum ada")
            return ZIP_PATH.read_bytes(), 200, "file"
        if parts == ["admin", "login"] and method == "POST":
            return self.login(body), 200, None
        if parts == ["admin", "logout"] and method == "POST":
            SESSIONS.pop(self.session_id(), None)
            return {"ok": True}, 200, None
        if parts == ["admin", "overview"] and method == "GET":
            self.require_admin()
            return self.overview(), 200, None
        if parts == ["admin", "payments", parts[2] if len(parts) == 4 else "", "paid"] and method == "POST":
            self.require_admin()
            return self.mark_paid(parts[2]), 200, None
        if parts == ["admin", "catalog"] and method == "POST":
            self.require_admin()
            return self.save_catalog(body), 200, None
        if parts == ["admin", "rate"] and method == "POST":
            self.require_admin()
            return self.save_rate(body), 200, None
        raise ApiError(404, "Tidak ditemukan")

    def login(self, body):
        now = time.time()
        if now < PIN_FAILS["until"]:
            raise ApiError(403, "Terlalu banyak percobaan. Tunggu sebentar.")
        pin = str(body.get("pin") or "")
        if pin != str(CONFIG.get("admin_pin") or ""):
            PIN_FAILS["count"] += 1
            if PIN_FAILS["count"] >= 5:
                PIN_FAILS["until"] = now + 30
                PIN_FAILS["count"] = 0
            raise ApiError(401, "PIN salah")
        PIN_FAILS["count"] = 0
        token = uuid.uuid4().hex
        SESSIONS[token] = now + 12 * 3600
        self._set_cookie = token
        return {"ok": True}

    def send_json(self, status, payload):
        data = json.dumps(payload, ensure_ascii=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        token = getattr(self, "_set_cookie", None)
        if token:
            self.send_header(
                "Set-Cookie",
                "mesin_session=%s; Path=/; HttpOnly; SameSite=Lax; Max-Age=43200" % token,
            )
            self._set_cookie = None
        self.end_headers()
        self.wfile.write(data)

    def create_payment(self, body):
        sku = str(body.get("sku") or "").strip()
        if sku == "custom":
            ml = int(body.get("ml") or 0)
            step, unit = rate()
            if ml < step or ml > 5000:
                raise ApiError(400, "Ukuran manual antara %s dan 5000 ml" % step)
            amount = price_for(ml, step, unit)
        else:
            product = one("SELECT * FROM products WHERE sku=?", (sku,))
            if not product:
                raise ApiError(404, "Ukuran tidak dikenal")
            ml = int(product["ml"])
            amount = int(product["price"])
        payment_id = str(uuid.uuid4())
        created = now_ms()
        expires = created + 5 * 60 * 1000
        qr = "MESIN-AIR|%s|%s|%s" % (payment_id, sku, amount)
        write(
            """
            INSERT INTO payments (id, device_id, sku, ml, amount, qr, status, expires_at, created_at)
            VALUES (?, ?, ?, ?, ?, ?, 'pending', ?, ?)
            """,
            (
                payment_id,
                str(body.get("device_id") or ""),
                sku,
                ml,
                amount,
                qr,
                expires,
                created,
            ),
        )
        return {
            "id": payment_id,
            "amount": amount,
            "qr_string": qr,
            "expires_at": expires,
        }

    def payment_status(self, payment_id):
        payment = one("SELECT * FROM payments WHERE id=?", (payment_id,))
        if not payment:
            raise ApiError(404, "Tagihan tidak ditemukan")
        status = payment["status"]
        if status == "pending" and now_ms() > int(payment["expires_at"]):
            status = "expired"
            write("UPDATE payments SET status='expired' WHERE id=? AND status='pending'", (payment_id,))
        return {"id": payment_id, "status": status}

    def mark_paid(self, payment_id):
        payment = one("SELECT * FROM payments WHERE id=?", (payment_id,))
        if not payment:
            raise ApiError(404, "Tagihan tidak ditemukan")
        if payment["status"] != "pending":
            raise ApiError(409, "Tagihan ini sudah %s" % payment["status"])
        if now_ms() > int(payment["expires_at"]):
            write("UPDATE payments SET status='expired' WHERE id=?", (payment_id,))
            raise ApiError(409, "Waktu bayar habis")
        write("UPDATE payments SET status='paid' WHERE id=?", (payment_id,))
        return {"ok": True, "status": "paid"}

    def sync(self, body):
        device_id = str(body.get("device_id") or "").strip()
        if not device_id:
            raise ApiError(400, "device_id kosong")
        write(
            """
            INSERT INTO devices (id, tank_ml, out_today_ml, money_today, seen_at)
            VALUES (?, ?, ?, ?, ?)
            ON CONFLICT(id) DO UPDATE SET
              tank_ml=excluded.tank_ml,
              out_today_ml=excluded.out_today_ml,
              money_today=excluded.money_today,
              seen_at=excluded.seen_at
            """,
            (
                device_id,
                int(body.get("tank_ml") or 0),
                int(body.get("out_today_ml") or 0),
                int(body.get("money_today") or 0),
                int(body.get("at") or now_ms()),
            ),
        )
        for order in body.get("orders") or []:
            if not isinstance(order, dict) or not order.get("id"):
                continue
            write(
                """
                INSERT INTO orders (
                  id, device_id, sku, ml, amount, status, dispensed_ml, simulated, pay_demo,
                  created_at, paid_at, done_at
                ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
                ON CONFLICT(id) DO UPDATE SET
                  status=excluded.status,
                  dispensed_ml=excluded.dispensed_ml,
                  simulated=excluded.simulated,
                  pay_demo=excluded.pay_demo,
                  paid_at=excluded.paid_at,
                  done_at=excluded.done_at
                """,
                (
                    str(order.get("id")),
                    device_id,
                    str(order.get("sku") or ""),
                    int(order.get("ml") or 0),
                    int(order.get("amount") or 0),
                    str(order.get("status") or ""),
                    int(order.get("dispensed_ml") or 0),
                    1 if order.get("simulated") else 0,
                    1 if order.get("pay_demo") else 0,
                    int(order.get("created_at") or 0),
                    int(order.get("paid_at") or 0),
                    int(order.get("done_at") or 0),
                ),
            )
        return {"ok": True}

    def ui_info(self):
        if not ZIP_PATH.is_file() or not UI_SHA:
            return {"version": ui_version(), "message": "Paket UI belum tersedia"}
        host = self.headers.get("Host") or ("127.0.0.1:%s" % PORT)
        return {
            "version": ui_version(),
            "url": "http://%s/ui/mesin-air.zip" % host,
            "sha256": UI_SHA,
            "notes": "Halaman tablet " + ui_version(),
        }

    def save_catalog(self, body):
        incoming = body.get("products") or []
        parsed = []
        for item in incoming:
            if not isinstance(item, dict):
                raise ApiError(400, "Daftar harga tidak valid")
            sku = str(item.get("sku") or "").strip()
            label = str(item.get("label") or "").strip()
            ml = int(item.get("ml") or 0)
            price = int(item.get("price") or 0)
            if not sku or not label or not 1 <= ml <= 20000 or not 0 <= price <= 10000000:
                raise ApiError(400, "Daftar harga tidak valid")
            parsed.append((sku, ml, price, label))
        if not parsed:
            raise ApiError(400, "Daftar harga kosong")
        with LOCK:
            DB.execute("DELETE FROM products")
            DB.executemany(
                "INSERT INTO products (sku, ml, price, label) VALUES (?, ?, ?, ?)",
                parsed,
            )
            DB.commit()
        return {"products": products()}

    def save_rate(self, body):
        step = int(body.get("rateMl") or 0)
        unit = int(body.get("ratePrice") if body.get("ratePrice") is not None else -1)
        if not 1 <= step <= 1000 or not 0 <= unit <= 1000000:
            raise ApiError(400, "Tarif tidak valid")
        write(
            "INSERT INTO settings (key, value) VALUES ('rate_ml', ?) ON CONFLICT(key) DO UPDATE SET value=excluded.value",
            (str(step),),
        )
        write(
            "INSERT INTO settings (key, value) VALUES ('rate_price', ?) ON CONFLICT(key) DO UPDATE SET value=excluded.value",
            (str(unit),),
        )
        return {"rateMl": step, "ratePrice": unit}

    def overview(self):
        start = datetime.now(JKT).replace(hour=0, minute=0, second=0, microsecond=0)
        start_ms = int(start.timestamp() * 1000)
        paid = rows(
            """
            SELECT * FROM payments
            WHERE status='paid' AND created_at>=?
            ORDER BY created_at DESC
            """,
            (start_ms,),
        )
        pending = rows(
            "SELECT * FROM payments WHERE status='pending' ORDER BY created_at DESC LIMIT 30"
        )
        for payment in pending:
            if now_ms() > int(payment["expires_at"]):
                payment["status"] = "expired"
                write(
                    "UPDATE payments SET status='expired' WHERE id=? AND status='pending'",
                    (payment["id"],),
                )
        pending = [item for item in pending if item["status"] == "pending"]
        return {
            "products": products(),
            "rateMl": rate()[0],
            "ratePrice": rate()[1],
            "devices": rows("SELECT * FROM devices ORDER BY seen_at DESC"),
            "orders": rows("SELECT * FROM orders ORDER BY created_at DESC LIMIT 40"),
            "pending": pending,
            "paid_today": paid,
            "money_today": sum(int(item["amount"]) for item in paid),
            "ui": {
                "version": ui_version(),
                "sha256": UI_SHA,
                "ready": bool(ZIP_PATH.is_file()),
            },
        }


def main():
    server = ThreadingHTTPServer(("0.0.0.0", PORT), Handler)
    print("Situs laporan http://127.0.0.1:%s/" % PORT, flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
