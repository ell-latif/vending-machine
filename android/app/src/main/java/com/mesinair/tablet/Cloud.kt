package com.mesinair.tablet

import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.io.FileOutputStream
import java.net.HttpURLConnection
import java.net.URL
import java.net.URLEncoder
import java.security.MessageDigest
import java.text.SimpleDateFormat
import java.util.Locale
import java.util.TimeZone

data class PayQuote(
    val id: String,
    val amount: Int,
    val qr: String,
    val expiresAt: Long,
    val contractId: String = "",
    val qrUrl: String = "",
)

data class LoginResult(
    val token: String,
    val userId: Int,
    val userName: String,
    val allowAll: Boolean,
    val devices: List<DeviceAccess>,
)

data class DeviceAccess(val id: String, val status: String, val note: String)

data class MachineConfig(
    val products: List<Product>,
    val rinse1Sec: Int,
    val rinse2Sec: Int,
    val rinseGapSec: Int,
    val rinseEnabled: Boolean,
    val serviceLimit: Int,
)

/**
 * Klien app.insaf.id mengikuti Insaf-Kiosk-Handoff-v1.0/api/api-contract.md
 * Base: https://app.insaf.id/api
 */
class Cloud(private val store: Store) {
    fun login(email: String, password: String): LoginResult {
        val body = JSONObject().put("email", email).put("password", password)
        val response = request("POST", "/login", body, 12_000, auth = false)
        val token = response.optString("access_token")
        if (token.isBlank()) throw IllegalStateException(response.optString("message").ifBlank { "Login gagal" })
        val user = response.optJSONObject("user") ?: JSONObject()
        val allow = response.opt("allowDevice")
        var allowAll = false
        val devices = mutableListOf<DeviceAccess>()
        when (allow) {
            is JSONObject -> {
                val id = allow.optString("id_device")
                if (id.equals("All", true)) allowAll = true
                else if (id.isNotBlank()) {
                    devices += DeviceAccess(id, allow.optString("status", "allow"), allow.optString("keterangan"))
                }
            }
            is JSONArray -> {
                for (i in 0 until allow.length()) {
                    val item = allow.optJSONObject(i) ?: continue
                    val id = item.optString("id_device")
                    if (id.isBlank()) continue
                    if (id.equals("All", true)) allowAll = true
                    devices += DeviceAccess(id, item.optString("status", "allow"), item.optString("keterangan"))
                }
            }
        }
        return LoginResult(
            token = token,
            userId = user.optInt("id"),
            userName = user.optString("name"),
            allowAll = allowAll,
            devices = devices,
        )
    }

    fun logout(): Boolean = try {
        request("POST", "/logout", JSONObject(), 6_000)
        true
    } catch (_: Exception) {
        false
    }

    fun profile(): JSONObject = request("GET", "/profile", null, 8_000)

    fun cekInternet(): Boolean = try {
        val response = request("GET", "/CekInternet", null, 5_000)
        response.optString("status").equals("sukses", true)
    } catch (_: Exception) {
        false
    }

    fun getLastValue(deviceId: String): MachineConfig {
        val response = request("GET", "/GetLastValue?id_device=${enc(deviceId)}", null, 10_000)
        if (!response.optString("status").equals("sukses", true)) {
            throw IllegalStateException(response.optString("message").ifBlank { "Gagal ambil konfigurasi" })
        }
        val value = response.optJSONObject("value") ?: JSONObject()
        val list = response.optJSONArray("ListVolume") ?: JSONArray()
        val products = mutableListOf<Product>()
        for (i in 0 until list.length()) {
            val item = list.optJSONObject(i) ?: continue
            val id = item.optInt("id")
            val litter = parseNumber(item.opt("litter"))
            val price = parseNumber(item.opt("price")).toInt()
            val label = item.optString("keterangan").ifBlank { "${litter.toInt()} L" }
            val ml = (litter * 1000).toInt().coerceIn(1, 20_000)
            if (id <= 0 || price < 0) continue
            products += Product(sku = id.toString(), ml = ml, price = price, label = label, volumeId = id)
        }
        val rinse1 = parseNumber(value.opt("firtsTimeAktif")).toInt()
        val rinse2 = parseNumber(value.opt("secondTimeAktif")).toInt()
        val gap = parseNumber(value.opt("timeNonaktif")).toInt()
        val rinseEnabled = when (val raw = value.opt("bilasAktif")) {
            is Boolean -> raw
            is Number -> raw.toInt() != 0
            else -> rinse1 > 0
        } && rinse1 > 0
        return MachineConfig(
            products = products,
            rinse1Sec = rinse1,
            rinse2Sec = rinse2,
            rinseGapSec = gap,
            rinseEnabled = rinseEnabled,
            serviceLimit = parseNumber(value.opt("BatasVolume")).toInt(),
        )
    }

    fun createPayment(product: Product): PayQuote {
        if (store.userId <= 0) throw IllegalStateException("Petugas belum login")
        if (store.deviceId.isBlank()) throw IllegalStateException("ID perangkat kosong")
        val qty = 1
        val q = buildString {
            append("/generate-qris?")
            append("totalPrice=").append(product.price)
            append("&id_device=").append(enc(store.deviceId))
            append("&user_id=").append(store.userId)
            if (product.volumeId > 0) {
                append("&id_volume=").append(product.volumeId)
                append("&qty=").append(qty)
            }
        }
        val response = request("GET", q, null, 15_000)
        if (!response.optString("status").equals("sukses", true)) {
            throw IllegalStateException(response.optString("message").ifBlank { "Gagal membuat QRIS" })
        }
        val data = response.optJSONObject("data") ?: JSONObject()
        val order = response.optJSONObject("order") ?: JSONObject()
        // Winpay sering mengirim qrUrl (gambar) tanpa qrContent teks.
        // Jangan pakai order.qr_content: bisa QR statis hardcode merchant lain.
        val qr = data.optString("qrContent").trim()
        val qrUrl = data.optString("qrUrl").ifBlank { data.optString("qr_url") }.trim()
        if (qr.isBlank() && qrUrl.isBlank()) {
            throw IllegalStateException("Server tidak mengirim QR (qrContent/qrUrl kosong)")
        }
        val id = order.optString("order_number").ifBlank {
            throw IllegalStateException("order_number kosong")
        }
        val contract = order.optString("contractId").ifBlank {
            data.optJSONObject("additionalInfo")?.optString("contractId").orEmpty()
        }
        val amount = order.optString("amount").substringBefore('.').toIntOrNull() ?: product.price
        return PayQuote(id, amount, qr, System.currentTimeMillis() + 7 * 60 * 1000, contract, qrUrl)
    }

    fun paymentStatus(orderNumber: String): String {
        val response = request("GET", "/CekPymentLokal?order_number=${enc(orderNumber)}", null, 5_000)
        val data = response.optJSONObject("data") ?: return "pending"
        return when (data.optString("payment_status").lowercase(Locale.US)) {
            "success", "paid", "settlement" -> "paid"
            "failed", "cancelled", "canceled", "expired", "expire" -> "expired"
            else -> "pending"
        }
    }

    fun cancelOrder(orderNumber: String, contractId: String, reason: String): Boolean {
        if (orderNumber.isBlank() || contractId.isBlank()) return false
        return try {
            val body = JSONObject().put("contractId", contractId).put("reason", reason)
            request("POST", "/kiosk/orders/${encPath(orderNumber)}/cancel", body, 8_000)
            true
        } catch (_: Exception) {
            false
        }
    }

    fun pushLog2(order: Order): Boolean {
        if (store.userId <= 0) return false
        val liters = order.dispensedMl / 1000.0
        val galon = if (order.ml >= 19_000) 1 else maxOf(1, order.ml / 19_000)
        val method = order.paymentMethod.ifBlank { if (order.demo) "OFFLINE" else "QRIS|ONLINE" }
        val body = JSONObject()
            .put("client_txn_id", order.clientTxnId.ifBlank { order.id })
            .put("id_device", store.deviceId)
            .put("user_id", store.userId)
            .put("totalLitter", liters)
            .put("totalGalon", galon)
            .put("totalHarga", order.amount)
            .put("orderID", if (method == "OFFLINE") JSONObject.NULL else order.id)
            .put("contractID", order.contractId.ifBlank { JSONObject.NULL })
            .put("paymentMethod", method)
        val response = request("POST", "/PushLog2", body, 10_000)
        val status = response.optString("status").lowercase(Locale.US)
        return status == "sukses" || status == "duplicate"
    }

    fun pushLogHistory(batch: List<Order>): Boolean {
        if (batch.isEmpty() || store.userId <= 0) return false
        val arr = JSONArray()
        val fmt = SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.US).apply {
            timeZone = TimeZone.getTimeZone("Asia/Jakarta")
        }
        for (order in batch) {
            val liters = order.dispensedMl / 1000.0
            val galon = if (order.ml >= 19_000) 1 else maxOf(1, order.ml / 19_000)
            val method = order.paymentMethod.ifBlank { if (order.demo) "OFFLINE" else "QRIS|ONLINE" }
            val whenMs = order.doneAt.takeIf { it > 0 } ?: order.paidAt.takeIf { it > 0 } ?: order.createdAt
            arr.put(
                JSONObject()
                    .put("client_txn_id", order.clientTxnId.ifBlank { order.id })
                    .put("id_device", store.deviceId)
                    .put("id_user", store.userId)
                    .put("totalLitter", liters)
                    .put("totalGalon", galon)
                    .put("totalHarga", order.amount)
                    .put("waktu", fmt.format(whenMs))
                    .put("paymentMethod", method)
                    .put("orderID", if (method == "OFFLINE") JSONObject.NULL else order.id)
                    .put("contractID", order.contractId.ifBlank { JSONObject.NULL }),
            )
        }
        val response = requestRaw("POST", "/PushLogHistory", arr.toString(), 12_000)
        val status = response.optString("status").lowercase(Locale.US)
        return status == "sukses" || status == "duplicate"
    }

    fun uiVersion(): JSONObject = request("GET", "/v1/ui/version", null, 8_000)

    fun download(url: String, sha256: String, dest: File): File {
        val target = URL(url)
        if (target.protocol != "https" && target.protocol != "http") {
            throw IllegalStateException("Alamat paket UI tidak dikenal")
        }
        val conn = target.openConnection() as HttpURLConnection
        conn.connectTimeout = 15_000
        conn.readTimeout = 30_000
        conn.instanceFollowRedirects = true
        conn.setRequestProperty("User-Agent", "MesinAir-Insaf/1.3")
        val token = store.deviceToken
        if (token.isNotBlank()) conn.setRequestProperty("Authorization", "Bearer $token")
        val code = conn.responseCode
        if (code !in 200..299) throw IllegalStateException("Unduhan UI gagal ($code)")
        val digest = MessageDigest.getInstance("SHA-256")
        var total = 0
        conn.inputStream.use { input ->
            FileOutputStream(dest).use { output ->
                val buf = ByteArray(8192)
                while (true) {
                    val n = input.read(buf)
                    if (n < 0) break
                    total += n
                    if (total > MAX_UI_BYTES) throw IllegalStateException("Paket UI terlalu besar")
                    digest.update(buf, 0, n)
                    output.write(buf, 0, n)
                }
            }
        }
        val hex = digest.digest().joinToString("") { "%02x".format(it) }
        if (!hex.equals(sha256.trim(), ignoreCase = true)) {
            dest.delete()
            throw IllegalStateException("Checksum UI tidak cocok")
        }
        return dest
    }

    fun heartbeat(appVersion: String, pending: Int): Boolean = try {
        val fmt = SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ssXXX", Locale.US).apply {
            timeZone = TimeZone.getTimeZone("Asia/Jakarta")
        }
        val body = JSONObject()
            .put("id_device", store.deviceId)
            .put("app_version", appVersion)
            .put("operator_user_id", if (store.userId > 0) store.userId else JSONObject.NULL)
            .put("printer_status", "unknown")
            .put("queue_pending", pending)
            .put("sent_at", fmt.format(System.currentTimeMillis()))
        request("POST", "/kiosk/heartbeat", body, 6_000)
        true
    } catch (_: Exception) {
        false
    }

    private fun parseNumber(raw: Any?): Double = when (raw) {
        null -> 0.0
        is Number -> raw.toDouble()
        else -> raw.toString().trim().replace("-", "0").toDoubleOrNull() ?: 0.0
    }

    private fun request(method: String, path: String, body: JSONObject?, timeout: Int, auth: Boolean = true): JSONObject {
        return requestRaw(method, path, body?.toString(), timeout, auth)
    }

    private fun requestRaw(
        method: String,
        path: String,
        body: String?,
        timeout: Int,
        auth: Boolean = true,
    ): JSONObject {
        val base = store.serverBase.trim().trimEnd('/').ifBlank { Store.DEFAULT_SERVER }
        if (!base.startsWith("http://") && !base.startsWith("https://")) {
            throw IllegalStateException("Alamat server harus diawali http:// atau https://")
        }
        val conn = URL(base + path).openConnection() as HttpURLConnection
        conn.requestMethod = method
        conn.connectTimeout = timeout
        conn.readTimeout = timeout
        conn.setRequestProperty("Accept", "application/json")
        conn.setRequestProperty("User-Agent", "MesinAir-Insaf/1.3")
        if (auth) {
            val token = store.deviceToken
            if (token.isBlank()) throw IllegalStateException("Token kosong — login dulu")
            conn.setRequestProperty("Authorization", "Bearer $token")
        }
        if (body != null) {
            conn.doOutput = true
            conn.setRequestProperty("Content-Type", "application/json; charset=utf-8")
            conn.outputStream.use { it.write(body.toByteArray(Charsets.UTF_8)) }
        }
        val code = conn.responseCode
        val stream = if (code in 200..299) conn.inputStream else conn.errorStream
        val text = stream?.bufferedReader()?.use { it.readText() }.orEmpty()
        if (code !in 200..299) {
            val err = runCatching { JSONObject(text).optString("message") }.getOrDefault("")
                .ifBlank { runCatching { JSONObject(text).optString("error") }.getOrDefault("") }
            throw IllegalStateException(if (err.isNotBlank()) err else "Server menjawab $code")
        }
        if (text.isBlank()) return JSONObject()
        return if (text.trimStart().startsWith("[")) {
            JSONObject().put("status", "sukses").put("_array", JSONArray(text))
        } else {
            JSONObject(text)
        }
    }

    private fun enc(value: String): String = URLEncoder.encode(value, Charsets.UTF_8.name())

    private fun encPath(value: String): String =
        URLEncoder.encode(value, Charsets.UTF_8.name()).replace("+", "%20")

    companion object {
        const val MAX_UI_BYTES = 8 * 1024 * 1024
    }
}
