package com.mesinair.tablet

import android.content.ContentValues
import android.content.Context
import android.database.sqlite.SQLiteDatabase
import android.database.sqlite.SQLiteOpenHelper
import org.json.JSONArray
import org.json.JSONObject
import java.util.Calendar
import java.util.TimeZone
import java.util.UUID

data class Product(
    val sku: String,
    val ml: Int,
    val price: Int,
    val label: String,
    val volumeId: Int = 0,
)

data class Order(
    val id: String,
    val sku: String,
    val label: String,
    val ml: Int,
    var amount: Int,
    var status: String,
    var qrText: String,
    var qrUrl: String = "",
    val demo: Boolean,
    var simulated: Boolean,
    val createdAt: Long,
    var paidAt: Long,
    var doneAt: Long,
    var expiresAt: Long,
    var dispensedMl: Int,
    var synced: Boolean,
    var error: String,
    var contractId: String = "",
    var paymentMethod: String = "QRIS|ONLINE",
    var clientTxnId: String = "",
)

class Store(context: Context) {
    private val prefs = context.getSharedPreferences("mesinair", Context.MODE_PRIVATE)
    private val db = Db(context.applicationContext).writableDatabase

    var link: String
        get() = normalizeLink(prefs.getString(KEY_LINK, "usb"))
        set(value) = prefs.edit().putString(KEY_LINK, normalizeLink(value)).commit().let {}

    val talksOverWifi: Boolean
        get() = link == "lan" || link == "ap"

    var espSsid: String
        get() = prefs.getString(KEY_SSID, "") ?: ""
        set(value) = prefs.edit().putString(KEY_SSID, value).commit().let {}

    var espPassword: String
        get() = prefs.getString(KEY_PASS, "") ?: ""
        set(value) = prefs.edit().putString(KEY_PASS, value).commit().let {}

    var espHost: String
        get() = prefs.getString(KEY_HOST, "192.168.4.1") ?: "192.168.4.1"
        set(value) = prefs.edit().putString(KEY_HOST, value).commit().let {}

    var serverBase: String
        get() {
            val raw = prefs.getString(KEY_SERVER, null)
            return if (raw == null) DEFAULT_SERVER else raw
        }
        set(value) = prefs.edit().putString(KEY_SERVER, value).commit().let {}

    var deviceToken: String
        get() = prefs.getString(KEY_TOKEN, "") ?: ""
        set(value) = prefs.edit().putString(KEY_TOKEN, value).commit().let {}

    var userId: Int
        get() = prefs.getInt(KEY_USER_ID, 0)
        set(value) = prefs.edit().putInt(KEY_USER_ID, value.coerceAtLeast(0)).commit().let {}

    var userName: String
        get() = prefs.getString(KEY_USER_NAME, "") ?: ""
        set(value) = prefs.edit().putString(KEY_USER_NAME, value).commit().let {}

    var pin: String
        get() = prefs.getString(KEY_PIN, DEFAULT_PIN) ?: DEFAULT_PIN
        set(value) = prefs.edit().putString(KEY_PIN, value).commit().let {}

    var deviceId: String
        get() = prefs.getString(KEY_ID, "") ?: ""
        set(value) = prefs.edit().putString(KEY_ID, value.trim()).commit().let {}

    var loginEmail: String
        get() = prefs.getString(KEY_LOGIN_EMAIL, "") ?: ""
        set(value) = prefs.edit().putString(KEY_LOGIN_EMAIL, value.trim()).commit().let {}

    var loginPassword: String
        get() = prefs.getString(KEY_LOGIN_PASSWORD, "") ?: ""
        set(value) = prefs.edit().putString(KEY_LOGIN_PASSWORD, value).commit().let {}

    var rinse1Sec: Int
        get() = prefs.getInt(KEY_RINSE1, 0)
        set(value) = prefs.edit().putInt(KEY_RINSE1, value.coerceAtLeast(0)).commit().let {}

    var rinse2Sec: Int
        get() = prefs.getInt(KEY_RINSE2, 0)
        set(value) = prefs.edit().putInt(KEY_RINSE2, value.coerceAtLeast(0)).commit().let {}

    var rinseGapSec: Int
        get() = prefs.getInt(KEY_RINSE_GAP, 0)
        set(value) = prefs.edit().putInt(KEY_RINSE_GAP, value.coerceAtLeast(0)).commit().let {}

    var rinseEnabled: Boolean
        get() = prefs.getBoolean(KEY_RINSE_ON, false)
        set(value) = prefs.edit().putBoolean(KEY_RINSE_ON, value).commit().let {}

    var tankMl: Int
        get() = prefs.getInt(KEY_TANK, DEFAULT_TANK_ML)
        set(value) = prefs.edit().putInt(KEY_TANK, value.coerceIn(0, 500_000)).commit().let {}

    var rateMl: Int
        get() = prefs.getInt(KEY_RATE_ML, DEFAULT_RATE_ML).coerceIn(50, 1_000).let { if (it % 50 == 0) it else DEFAULT_RATE_ML }
        set(value) = prefs.edit().putInt(KEY_RATE_ML, value.coerceIn(50, 1_000).let { if (it % 50 == 0) it else DEFAULT_RATE_ML }).commit().let {}

    var ratePrice: Int
        get() = prefs.getInt(KEY_RATE_PRICE, DEFAULT_RATE_PRICE).coerceIn(0, 1_000_000)
        set(value) = prefs.edit().putInt(KEY_RATE_PRICE, value.coerceIn(0, 1_000_000)).commit().let {}

    fun priceFor(ml: Int): Int {
        val step = rateMl.coerceAtLeast(1)
        val blocks = (ml + step - 1) / step
        val amount = blocks.toLong() * ratePrice
        if (amount > 10_000_000L) throw IllegalArgumentException("Harga terlalu besar")
        return amount.toInt()
    }

    var activeOrderId: String?
        get() = prefs.getString(KEY_ACTIVE, "")?.ifBlank { null }
        set(value) = prefs.edit().putString(KEY_ACTIVE, value ?: "").commit().let {}

    var products: List<Product>
        get() = parseProducts(prefs.getString(KEY_PRODUCTS, null) ?: DEFAULT_PRODUCTS)
        set(value) {
            val arr = JSONArray()
            for (p in value) {
                arr.put(
                    JSONObject()
                        .put("sku", p.sku)
                        .put("ml", p.ml)
                        .put("price", p.price)
                        .put("label", p.label)
                        .put("volumeId", p.volumeId),
                )
            }
            prefs.edit().putString(KEY_PRODUCTS, arr.toString()).commit()
        }

    val demo: Boolean
        get() = deviceToken.isBlank()

    fun product(sku: String): Product? = products.firstOrNull { it.sku == sku }

    @Synchronized
    fun save(order: Order) {
        val values = ContentValues().apply {
            put("id", order.id)
            put("sku", order.sku)
            put("label", order.label)
            put("ml", order.ml)
            put("amount", order.amount)
            put("status", order.status)
            put("qr", order.qrText)
            put("pay_demo", if (order.demo) 1 else 0)
            put("simulated", if (order.simulated) 1 else 0)
            put("created_at", order.createdAt)
            put("paid_at", order.paidAt)
            put("done_at", order.doneAt)
            put("expires_at", order.expiresAt)
            put("dispensed_ml", order.dispensedMl)
            put("synced", if (order.synced) 1 else 0)
            put("error", order.error)
            put("contract_id", order.contractId)
            put("payment_method", order.paymentMethod)
            put("client_txn_id", order.clientTxnId.ifBlank { order.id })
        }
        db.insertWithOnConflict("orders", null, values, SQLiteDatabase.CONFLICT_REPLACE)
    }

    @Synchronized
    fun order(id: String): Order? {
        db.query("orders", null, "id=?", arrayOf(id), null, null, null).use { cursor ->
            if (!cursor.moveToFirst()) return null
            return readOrder(cursor)
        }
    }

    @Synchronized
    fun pendingPayments(): List<Order> = query("status=?", arrayOf("pending"))

    @Synchronized
    fun unsynced(): List<Order> = query("synced=0 AND status!='pending'", null).take(50)

    @Synchronized
    fun today(): JSONObject {
        val start = startOfToday()
        var ml = 0
        var money = 0
        var count = 0
        db.rawQuery(
            """
            SELECT
              COALESCE(SUM(CASE WHEN dispensed_ml>0 AND created_at>=? THEN dispensed_ml ELSE 0 END),0),
              COALESCE(SUM(CASE WHEN paid_at>=? AND status IN ('paid','dispensing','done','failed') THEN amount ELSE 0 END),0),
              COALESCE(SUM(CASE WHEN status='done' AND done_at>=? THEN 1 ELSE 0 END),0)
            FROM orders
            """.trimIndent(),
            arrayOf(start.toString(), start.toString(), start.toString()),
        ).use { cursor ->
            if (cursor.moveToFirst()) {
                ml = cursor.getInt(0)
                money = cursor.getInt(1)
                count = cursor.getInt(2)
            }
        }
        return JSONObject().put("ml", ml).put("money", money).put("count", count)
    }

    @Synchronized
    fun markSynced(ids: List<Pair<String, String>>) {
        for ((id, status) in ids) {
            val current = order(id) ?: continue
            if (current.status == status) {
                current.synced = true
                save(current)
            }
        }
    }

    @Synchronized
    fun purgeOld() {
        val cutoff = System.currentTimeMillis() - 90L * 24 * 60 * 60 * 1000
        db.delete("orders", "synced=1 AND created_at<?", arrayOf(cutoff.toString()))
    }

    @Synchronized
    fun pendingSyncCount(): Int {
        db.rawQuery("SELECT COUNT(*) FROM orders WHERE synced=0 AND status!='pending'", null).use { cursor ->
            if (!cursor.moveToFirst()) return 0
            return cursor.getInt(0)
        }
    }

    private fun query(where: String, args: Array<String>?): List<Order> {
        val out = mutableListOf<Order>()
        db.query("orders", null, where, args, null, null, "created_at ASC").use { cursor ->
            while (cursor.moveToNext()) out.add(readOrder(cursor))
        }
        return out
    }

    private fun readOrder(cursor: android.database.Cursor): Order {
        fun s(name: String) = cursor.getString(cursor.getColumnIndexOrThrow(name)) ?: ""
        fun i(name: String) = cursor.getInt(cursor.getColumnIndexOrThrow(name))
        fun l(name: String) = cursor.getLong(cursor.getColumnIndexOrThrow(name))
        return Order(
            id = s("id"),
            sku = s("sku"),
            label = s("label"),
            ml = i("ml"),
            amount = i("amount"),
            status = s("status"),
            qrText = s("qr"),
            demo = i("pay_demo") == 1,
            simulated = i("simulated") == 1,
            createdAt = l("created_at"),
            paidAt = l("paid_at"),
            doneAt = l("done_at"),
            expiresAt = l("expires_at"),
            dispensedMl = i("dispensed_ml"),
            synced = i("synced") == 1,
            error = s("error"),
            contractId = runCatching { s("contract_id") }.getOrDefault(""),
            paymentMethod = runCatching { s("payment_method") }.getOrDefault("QRIS|ONLINE"),
            clientTxnId = runCatching { s("client_txn_id") }.getOrDefault(""),
        )
    }

    private class Db(context: Context) : SQLiteOpenHelper(context, "mesin.db", null, 3) {
        override fun onCreate(db: SQLiteDatabase) {
            db.execSQL(
                """
                CREATE TABLE orders (
                  id TEXT PRIMARY KEY,
                  sku TEXT,
                  label TEXT,
                  ml INTEGER,
                  amount INTEGER,
                  status TEXT,
                  qr TEXT,
                  pay_demo INTEGER,
                  simulated INTEGER,
                  created_at INTEGER,
                  paid_at INTEGER,
                  done_at INTEGER,
                  expires_at INTEGER,
                  dispensed_ml INTEGER,
                  synced INTEGER,
                  error TEXT,
                  contract_id TEXT,
                  payment_method TEXT,
                  client_txn_id TEXT
                )
                """.trimIndent(),
            )
        }

        override fun onUpgrade(db: SQLiteDatabase, oldVersion: Int, newVersion: Int) {
            if (oldVersion < 2) {
                db.execSQL("ALTER TABLE orders ADD COLUMN contract_id TEXT DEFAULT ''")
            }
            if (oldVersion < 3) {
                db.execSQL("ALTER TABLE orders ADD COLUMN payment_method TEXT DEFAULT 'QRIS|ONLINE'")
                db.execSQL("ALTER TABLE orders ADD COLUMN client_txn_id TEXT DEFAULT ''")
            }
        }
    }

    companion object {
        const val DEFAULT_PIN = "2580"
        const val DEFAULT_SERVER = "https://app.insaf.id/api"
        const val DEFAULT_TANK_ML = 20_000
        const val DEFAULT_RATE_ML = 50
        const val DEFAULT_RATE_PRICE = 100
        const val MAX_CUSTOM_ML = 20_000
        const val DEFAULT_PRODUCTS = """[
          {"sku":"19L","ml":19000,"price":9500,"label":"Galon penuh 19 L","volumeId":0},
          {"sku":"10L","ml":10000,"price":5000,"label":"10 liter","volumeId":0},
          {"sku":"5L","ml":5000,"price":2500,"label":"5 liter","volumeId":0}
        ]"""

        private const val KEY_LINK = "link"
        private const val KEY_SSID = "ssid"
        private const val KEY_PASS = "pass"
        private const val KEY_HOST = "host"
        private const val KEY_SERVER = "server"
        private const val KEY_TOKEN = "token"
        private const val KEY_USER_ID = "user_id"
        private const val KEY_USER_NAME = "user_name"
        private const val KEY_PIN = "pin"
        private const val KEY_ID = "device_id"
        private const val KEY_LOGIN_EMAIL = "login_email"
        private const val KEY_LOGIN_PASSWORD = "login_password"
        private const val KEY_TANK = "tank_ml"
        private const val KEY_RATE_ML = "rate_ml"
        private const val KEY_RATE_PRICE = "rate_price"
        private const val KEY_ACTIVE = "active_id"
        private const val KEY_PRODUCTS = "products"
        private const val KEY_RINSE1 = "rinse1"
        private const val KEY_RINSE2 = "rinse2"
        private const val KEY_RINSE_GAP = "rinse_gap"
        private const val KEY_RINSE_ON = "rinse_on"

        fun normalizeLink(raw: String?): String = when (raw) {
            "lan" -> "lan"
            "ap", "wifi" -> "ap"
            else -> "usb"
        }

        fun startOfToday(): Long {
            val calendar = Calendar.getInstance(TimeZone.getTimeZone("Asia/Jakarta"))
            calendar.set(Calendar.HOUR_OF_DAY, 0)
            calendar.set(Calendar.MINUTE, 0)
            calendar.set(Calendar.SECOND, 0)
            calendar.set(Calendar.MILLISECOND, 0)
            return calendar.timeInMillis
        }

        fun parseProducts(raw: String, fallback: Boolean = true): List<Product> {
            val out = mutableListOf<Product>()
            val arr = JSONArray(raw)
            for (i in 0 until arr.length()) {
                val item = arr.getJSONObject(i)
                val sku = item.optString("sku").trim()
                val ml = item.optInt("ml")
                val price = item.optInt("price")
                val label = item.optString("label").trim()
                val volumeId = item.optInt("volumeId", item.optInt("id", 0))
                if (sku.isBlank() || ml !in 1..20_000 || price !in 0..10_000_000 || label.isBlank()) continue
                out.add(Product(sku, ml, price, label, volumeId))
            }
            if (out.isNotEmpty()) return out
            if (!fallback || raw == DEFAULT_PRODUCTS) return emptyList()
            return parseProducts(DEFAULT_PRODUCTS, fallback = false)
        }
    }
}
