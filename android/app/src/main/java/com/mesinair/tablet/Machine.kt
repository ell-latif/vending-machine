package com.mesinair.tablet

import android.content.Context
import android.os.BatteryManager
import android.util.Log
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.io.FileOutputStream
import java.util.UUID
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit
import java.util.zip.ZipFile

class ApiException(val status: Int, message: String) : Exception(message)

class Machine(private val context: Context) {
    val store = Store(context)
    private val cloud = Cloud(store)
    val esp = EspBridge { line -> onEspLine(line) }
    val wwwDir = File(context.filesDir, "www")

    @Volatile var ready: Boolean = false
        private set

    @Volatile var failReason: String = ""
        private set

    @Volatile var homeUrl: String = "http://127.0.0.1:8765/"
        private set

    @Volatile var wifiNote: String = ""

    @Volatile var espKind: String = "sim"
        private set

    var wifiStarter: ((String, String) -> String)? = null
    var wifiReleaser: (() -> Unit)? = null

    private val gate = Any()
    private val scheduler = Executors.newSingleThreadScheduledExecutor { runnable ->
        Thread(runnable, "mesin-tick").apply { isDaemon = true }
    }
    private var started = false
    private var creating = false
    private var runPath: String? = null
    private var runBase = 0
    private var runStarted = 0L
    private var lastMlChange = 0L
    private var lastContact = 0L
    private var lastProbe = 0L
    private var lastPay = 0L
    private var lastSync = 0L
    private var lastHeartbeat = 0L
    private var lastCatalog = 0L
    private var lastBattery = 0L
    private var pinFails = 0
    private var pinLockUntil = 0L
    private var wifiMiss = 0
    private var pendingUi: PendingUi? = null

    fun start() {
        if (started) return
        started = true
        try {
            seed()
            recover()
            store.link = "usb"
            startServer()
            scheduler.execute {
                try {
                    tryAutoLogin()
                } catch (e: Exception) {
                    Log.w(TAG, "auto-login awal: ${e.message}")
                }
            }
            scheduler.scheduleWithFixedDelay({
                try {
                    tick()
                } catch (e: Exception) {
                    Log.e(TAG, "tick", e)
                }
            }, 200, 200, TimeUnit.MILLISECONDS)
            ready = true
            Log.i(TAG, "siap $homeUrl")
        } catch (e: Exception) {
            ready = false
            failReason = e.message ?: "Gagal menyiapkan aplikasi"
            Log.e(TAG, "start", e)
        }
    }

    fun attachUsb(device: android.hardware.usb.UsbDevice, manager: android.hardware.usb.UsbManager) {
        val connection = manager.openDevice(device) ?: return
        try {
            esp.attach(device, connection)
            espKind = "usb"
            wifiNote = ""
            Log.i(TAG, "USB tersambung ${device.deviceName}")
        } catch (e: Exception) {
            Log.w(TAG, "USB gagal dibuka: ${e.message}")
            espKind = "sim"
        }
    }

    fun detachUsb() {
        esp.detach()
        if (!store.talksOverWifi) espKind = "sim"
    }

    fun state(): JSONObject {
        val products = JSONArray()
        for (product in store.products) products.put(productJson(product))
        val active = store.activeOrderId
        return JSONObject()
            .put("esp", espKind)
            .put("link", store.link)
            .put("demo", store.demo)
            .put("live", true)
            .put("uiVersion", uiVersion())
            .put("tankMl", store.tankMl)
            .put("today", store.today())
            .put("pendingSync", if (store.demo) 0 else store.pendingSyncCount())
            .put("products", products)
            .put("rateMl", store.rateMl)
            .put("ratePrice", store.ratePrice)
            .put("activeOrderId", active ?: JSONObject.NULL)
            .put("wifiNote", wifiNote)
            .put("loggedIn", store.userId > 0 && store.deviceToken.isNotBlank())
            .put("userName", store.userName)
            .put("deviceId", store.deviceId)
            .put("rinseEnabled", store.rinseEnabled)
    }

    fun order(id: String): JSONObject = synchronized(gate) {
        orderJson(store.order(id) ?: throw ApiException(404, "Transaksi tidak ditemukan"))
    }

    fun login(email: String, password: String): JSONObject {
        if (email.isBlank() || password.isBlank()) throw ApiException(400, "Email dan kata sandi wajib")
        if (store.deviceId.isBlank()) throw ApiException(400, "Isi ID perangkat Insaf dulu di pengaturan")
        store.loginEmail = email.trim()
        store.loginPassword = password
        val result = try {
            cloud.login(email.trim(), password)
        } catch (e: Exception) {
            throw ApiException(401, e.message ?: "Login gagal")
        }
        if (!result.allowAll) {
            val match = result.devices.firstOrNull { it.id == store.deviceId }
                ?: throw ApiException(403, "Akun tidak terdaftar di mesin ini")
            if (!match.status.equals("allow", true)) {
                throw ApiException(403, match.note.ifBlank { "Mesin tidak tersedia" })
            }
        }
        store.deviceToken = result.token
        store.userId = result.userId
        store.userName = result.userName
        // Jangan timpa daftar ukuran lokal yang sudah diedit petugas.
        runCatching { refreshConfig(replaceProducts = false) }
        return JSONObject()
            .put("ok", true)
            .put("userId", store.userId)
            .put("userName", store.userName)
            .put("deviceId", store.deviceId)
    }

    fun logout(): JSONObject {
        runCatching { cloud.logout() }
        store.deviceToken = ""
        store.userId = 0
        store.userName = ""
        // id_device, email, password tetap disimpan untuk login ulang.
        return JSONObject().put("ok", true)
    }

    fun tryAutoLogin(): Boolean {
        if (store.userId > 0 && store.deviceToken.isNotBlank()) return true
        val email = store.loginEmail
        val password = store.loginPassword
        if (email.isBlank() || password.isBlank() || store.deviceId.isBlank()) return false
        return try {
            login(email, password)
            true
        } catch (e: Exception) {
            Log.w(TAG, "auto-login: ${e.message}")
            false
        }
    }

    fun refreshConfig(replaceProducts: Boolean = true): JSONObject {
        if (store.demo) {
            return JSONObject().put("ok", true).put("demo", true).put("products", JSONArray().also { arr ->
                for (p in store.products) arr.put(productJson(p))
            })
        }
        val cfg = try {
            cloud.getLastValue(store.deviceId)
        } catch (e: Exception) {
            throw ApiException(409, e.message ?: "Gagal ambil GetLastValue")
        }
        if (replaceProducts && cfg.products.isNotEmpty()) store.products = cfg.products
        store.rinse1Sec = cfg.rinse1Sec
        store.rinse2Sec = cfg.rinse2Sec
        store.rinseGapSec = cfg.rinseGapSec
        store.rinseEnabled = cfg.rinseEnabled
        return JSONObject()
            .put("ok", true)
            .put("demo", false)
            .put("rinseEnabled", store.rinseEnabled)
            .put("products", JSONArray().also { arr -> for (p in store.products) arr.put(productJson(p)) })
    }

    fun createOrder(sku: String, requestedMl: Int, pay: String = "qris"): JSONObject {
        val method = if (pay.equals("cash", true) || pay.equals("tunai", true) || pay.equals("offline", true)) {
            "OFFLINE"
        } else {
            "QRIS|ONLINE"
        }
        if (method == "QRIS|ONLINE" && store.demo) {
            // Mode uji lokal tanpa token: QR demo.
        } else if (method == "QRIS|ONLINE" && store.userId <= 0) {
            throw ApiException(401, "Login petugas dulu untuk QRIS")
        } else if (method == "OFFLINE" && !store.demo && store.userId <= 0) {
            throw ApiException(401, "Login petugas dulu untuk tunai")
        }
        val product = synchronized(gate) {
            if (creating) throw ApiException(409, "Mesin sedang memproses")
            val currentId = store.activeOrderId
            val current = currentId?.let { store.order(it) }
            if (currentId != null && current == null) store.activeOrderId = null
            if (current != null) throw ApiException(409, "Selesaikan transaksi yang masih tampil")
            val found = if (sku == "custom") customProduct(requestedMl) else {
                store.product(sku) ?: throw ApiException(404, "Ukuran tidak dikenal")
            }
            if (store.tankMl < found.ml) throw ApiException(409, "Sisa air tidak cukup")
            creating = true
            found
        }
        try {
            val localId = UUID.randomUUID().toString()
            val now = System.currentTimeMillis()
            if (method == "OFFLINE") {
                return synchronized(gate) {
                    val created = Order(
                        id = localId,
                        sku = product.sku,
                        label = product.label,
                        ml = product.ml,
                        amount = product.price,
                        status = "pending",
                        qrText = "",
                        qrUrl = "",
                        demo = store.demo,
                        simulated = false,
                        createdAt = now,
                        paidAt = 0,
                        doneAt = 0,
                        expiresAt = now + 30 * 60 * 1000,
                        dispensedMl = 0,
                        synced = false,
                        error = "",
                        contractId = "",
                        paymentMethod = "OFFLINE",
                        clientTxnId = localId,
                    )
                    store.save(created)
                    store.activeOrderId = created.id
                    creating = false
                    orderJson(created)
                }
            }
            val quote = if (store.demo) {
                PayQuote(localId, product.price, "DEMO-QRIS|$localId|${product.price}", now + 5 * 60 * 1000, "")
            } else {
                cloud.createPayment(product)
            }
            return synchronized(gate) {
                val created = Order(
                    id = quote.id,
                    sku = product.sku,
                    label = product.label,
                    ml = product.ml,
                    amount = quote.amount,
                    status = "pending",
                    qrText = quote.qr,
                    qrUrl = quote.qrUrl,
                    demo = store.demo,
                    simulated = false,
                    createdAt = now,
                    paidAt = 0,
                    doneAt = 0,
                    expiresAt = quote.expiresAt,
                    dispensedMl = 0,
                    synced = false,
                    error = "",
                    contractId = quote.contractId,
                    paymentMethod = "QRIS|ONLINE",
                    clientTxnId = localId,
                )
                store.save(created)
                store.activeOrderId = created.id
                creating = false
                Log.i(TAG, "order ${created.id} ${created.ml} ml")
                orderJson(created)
            }
        } catch (e: ApiException) {
            synchronized(gate) { creating = false }
            throw e
        } catch (e: Exception) {
            synchronized(gate) { creating = false }
            throw ApiException(409, e.message ?: "Server pembayaran tidak terjangkau")
        }
    }

    fun confirmCash(id: String, accepted: Boolean): JSONObject = synchronized(gate) {
        val order = store.order(id) ?: throw ApiException(404, "Transaksi tidak ditemukan")
        if (order.paymentMethod != "OFFLINE") throw ApiException(409, "Bukan order tunai")
        if (order.status != "pending") return@synchronized orderJson(order)
        if (!accepted) {
            order.status = "cancelled"
            order.error = "Tunai dibatalkan"
            store.save(order)
            return@synchronized orderJson(order)
        }
        markPaid(order)
        orderJson(order)
    }

    private fun customProduct(ml: Int): Product {
        val step = store.rateMl.coerceAtLeast(50)
        if (ml !in step..Store.MAX_CUSTOM_ML) {
            throw ApiException(400, "Ukuran manual antara $step dan ${Store.MAX_CUSTOM_ML} ml")
        }
        if (ml % step != 0) {
            throw ApiException(400, "Ukuran manual harus kelipatan $step ml")
        }
        val price = try {
            store.priceFor(ml)
        } catch (e: IllegalArgumentException) {
            throw ApiException(400, e.message ?: "Harga terlalu besar")
        }
        return Product("custom", ml, price, "$ml ml")
    }

    fun simulatePay(id: String): JSONObject = synchronized(gate) {
        val order = store.order(id) ?: throw ApiException(404, "Transaksi tidak ditemukan")
        if (!order.demo) throw ApiException(403, "Simulasi hanya untuk mode uji")
        if (order.status != "pending") return@synchronized orderJson(order)
        if (System.currentTimeMillis() > order.expiresAt) {
            markExpired(order, "Waktu pembayaran habis")
            return@synchronized orderJson(order)
        }
        markPaid(order)
        orderJson(order)
    }

    fun cancel(id: String): JSONObject {
        val snapshot = synchronized(gate) {
            val order = store.order(id) ?: throw ApiException(404, "Transaksi tidak ditemukan")
            if (order.status != "pending") throw ApiException(409, "Transaksi ini tidak bisa dibatalkan")
            order.status = "cancelled"
            order.error = "Dibatalkan"
            order.synced = false
            store.save(order)
            Triple(order.demo, order.id, order.contractId)
        }
        if (!snapshot.first && snapshot.third.isNotBlank()) {
            runCatching { cloud.cancelOrder(snapshot.second, snapshot.third, "user_cancel") }
        }
        return synchronized(gate) {
            orderJson(store.order(id) ?: throw ApiException(404, "Transaksi tidak ditemukan"))
        }
    }

    fun dispense(id: String): JSONObject {
        if (store.talksOverWifi && esp.probeWifi(store.espHost, store.link == "ap")) espKind = "wifi"
        val plan = synchronized(gate) { planDispense(id) }
        try {
            when (plan.path) {
                "usb" -> {
                    val ok = esp.send("""{"cmd":"dispense","ml":${plan.left},"order":"$id"}""")
                    if (!ok) throw IllegalStateException("Perintah ke ESP gagal")
                }
                "wifi" -> {
                    val body = JSONObject().put("ml", plan.left).put("order", id)
                    if (!esp.wifiPost(store.espHost, "/api/dispense", body, store.link == "ap")) {
                        throw IllegalStateException("ESP tidak menjawab")
                    }
                }
            }
        } catch (e: Exception) {
            synchronized(gate) {
                val order = store.order(id)
                if (order != null && order.status == "dispensing" && order.dispensedMl == plan.base) {
                    order.status = "paid"
                    order.synced = false
                    runPath = null
                    store.save(order)
                }
            }
            throw ApiException(409, e.message ?: "ESP tidak menjawab")
        }
        Log.i(TAG, "dispense $id via ${plan.path} ${plan.left} ml")
        return synchronized(gate) {
            orderJson(store.order(id) ?: throw ApiException(404, "Transaksi tidak ditemukan"))
        }
    }

    fun ack(): JSONObject = synchronized(gate) {
        val order = active()
        if (order == null || order.status == "pending" || order.status == "paid" || order.status == "dispensing") {
            return@synchronized JSONObject().put("ok", true)
        }
        store.activeOrderId = null
        JSONObject().put("ok", true)
    }

    fun checkPin(pin: String) = synchronized(gate) {
        val now = System.currentTimeMillis()
        if (now < pinLockUntil) throw ApiException(403, "Terlalu banyak percobaan. Tunggu sebentar.")
        if (pin != store.pin) {
            pinFails += 1
            if (pinFails >= 5) {
                pinLockUntil = now + 30_000
                pinFails = 0
            }
            throw ApiException(401, "PIN salah")
        }
        pinFails = 0
    }

    fun settings(): JSONObject {
        val products = JSONArray()
        for (product in store.products) products.put(productJson(product))
        return JSONObject()
            .put("link", store.link)
            .put("espSsid", store.espSsid)
            .put("espPassword", store.espPassword)
            .put("espHost", store.espHost)
            .put("serverBase", store.serverBase)
            .put("deviceToken", store.deviceToken)
            .put("deviceId", store.deviceId)
            .put("loginEmail", store.loginEmail)
            .put("loginPassword", store.loginPassword)
            .put("userId", store.userId)
            .put("userName", store.userName)
            .put("loggedIn", store.userId > 0 && store.deviceToken.isNotBlank())
            .put("products", products)
            .put("rateMl", store.rateMl)
            .put("ratePrice", store.ratePrice)
            .put("tankMl", store.tankMl)
            .put("uiVersion", uiVersion())
    }

    fun saveSettings(body: JSONObject): JSONObject {
        checkPin(body.optString("pin"))
        val server = body.optString("serverBase").trim().trimEnd('/')
        if (server.isNotEmpty() && !server.startsWith("http://") && !server.startsWith("https://")) {
            throw ApiException(400, "Alamat server harus diawali http:// atau https://")
        }
        val newPin = body.optString("newPin").trim()
        if (newPin.isNotEmpty() && !newPin.matches(Regex("\\d{4}"))) {
            throw ApiException(400, "PIN baru harus 4 angka")
        }
        if (body.has("products")) {
            val parsed = try {
                Store.parseProducts(body.getJSONArray("products").toString(), fallback = false)
            } catch (_: Exception) {
                emptyList()
            }
            if (parsed.isEmpty()) throw ApiException(400, "Daftar harga tidak valid")
            store.products = parsed
        }
        val step = body.optInt("rateMl", store.rateMl)
        val unit = body.optInt("ratePrice", store.ratePrice)
        if (step !in 50..1_000 || step % 50 != 0 || unit !in 0..1_000_000) {
            throw ApiException(400, "Tarif tidak valid (kelipatan ml minimal 50)")
        }
        store.rateMl = step
        store.ratePrice = unit
        // ESP sekarang hanya USB; jalur Wi-Fi/AP ke ESP dimatikan.
        store.link = "usb"
        store.espSsid = ""
        store.espPassword = ""
        store.espHost = ""
        store.serverBase = if (server.isBlank()) Store.DEFAULT_SERVER else server
        if (body.has("deviceToken")) store.deviceToken = body.optString("deviceToken").trim()
        if (body.has("deviceId")) {
            val id = body.optString("deviceId").trim()
            if (id.isNotBlank()) store.deviceId = id
        }
        if (body.has("loginEmail")) store.loginEmail = body.optString("loginEmail").trim()
        if (body.has("loginPassword")) {
            val password = body.optString("loginPassword")
            if (password.isNotEmpty()) store.loginPassword = password
        }
        if (newPin.isNotEmpty()) store.pin = newPin
        wifiNote = ""
        wifiReleaser?.invoke()
        return settings()
    }

    fun refill(ml: Int, pin: String): JSONObject {
        checkPin(pin)
        if (ml !in 0..500_000) throw ApiException(400, "Sisa air di luar batas")
        store.tankMl = ml
        return JSONObject().put("ok", true).put("tankMl", store.tankMl)
    }

    fun connectWifi(pin: String): JSONObject {
        checkPin(pin)
        if (store.link != "ap") throw ApiException(400, "Tombol ini hanya untuk hotspot ESP")
        if (store.espSsid.isBlank()) throw ApiException(400, "Isi SSID terlebih dahulu")
        if (store.espPassword.isBlank()) throw ApiException(400, "Isi kata sandi Wi-Fi ESP")
        val starter = wifiStarter ?: throw ApiException(409, "Buka ulang aplikasi, lalu coba lagi")
        val message = starter.invoke(store.espSsid, store.espPassword)
        wifiNote = message
        return JSONObject().put("ok", true).put("message", message)
    }

    fun checkUi(pin: String): JSONObject {
        checkPin(pin)
        val current = uiVersion()
        val base = JSONObject().put("current", current).put("available", JSONObject.NULL)
        if (store.serverBase.isBlank()) {
            return base.put("message", "Isi alamat server untuk memeriksa pembaruan.")
        }
        val remote = try {
            cloud.uiVersion()
        } catch (e: Exception) {
            return base.put("message", e.message ?: "Gagal menghubungi server")
        }
        val version = remote.optString("version")
        val url = remote.optString("url").ifBlank { remote.optString("zip") }
        val sha = remote.optString("sha256").ifBlank { remote.optString("checksum") }
        val notes = remote.optString("notes")
        if (version.isBlank() || url.isBlank() || sha.isBlank()) {
            pendingUi = null
            return base.put("message", "Server belum menyediakan paket UI.")
        }
        if (version == current) {
            pendingUi = null
            return base.put("message", "UI sudah yang terbaru.")
        }
        pendingUi = PendingUi(version, url, sha, notes)
        return base.put("available", version).put("notes", notes).put("message", "Versi $version siap dipasang.")
    }

    fun installUi(pin: String): JSONObject {
        checkPin(pin)
        val pending = pendingUi ?: throw ApiException(409, "Periksa pembaruan terlebih dahulu")
        val zip = File(context.cacheDir, "ui-update.zip")
        val next = File(context.filesDir, "www-next")
        try {
            cloud.download(pending.url, pending.sha256, zip)
            if (next.exists()) next.deleteRecursively()
            next.mkdirs()
            unzip(zip, next)
            hoist(next)
            if (!File(next, "index.html").isFile) throw IllegalStateException("Paket tidak berisi index.html")
            val clean = pending.version.trim().replace(Regex("[^0-9A-Za-z._-]"), "").take(40).ifBlank { "server" }
            File(next, "version.txt").writeText(clean)
            swapWww(next)
        } catch (e: ApiException) {
            throw e
        } catch (e: Exception) {
            throw ApiException(409, e.message ?: "Gagal memasang UI")
        } finally {
            zip.delete()
            if (next.exists()) next.deleteRecursively()
        }
        pendingUi = null
        context.getSharedPreferences("mesinair", Context.MODE_PRIVATE)
            .edit()
            .putBoolean("ui_from_server", true)
            .commit()
        return JSONObject().put("ok", true).put("version", uiVersion()).put("reload", true)
    }

    private fun tick() {
        val stop = synchronized(gate) { advanceSimLocked() ?: watchLocked() }
        if (stop != null) hardwareStop(stop)
        val now = System.currentTimeMillis()
        if (now - lastProbe > 2_000) {
            lastProbe = now
            probe()
        }
        if (runPath == "wifi") pollWifi()
        if (now - lastPay > 3_000) {
            lastPay = now
            refreshPayments()
        }
        if (now - lastCatalog > 10 * 60_000) {
            lastCatalog = now
            pullCatalog()
        }
        if (now - lastSync > 30_000) {
            lastSync = now
            pushSync()
        }
        if (now - lastHeartbeat > 60_000) {
            lastHeartbeat = now
            pushHeartbeat()
        }
        pushBattery(now)
    }

    private fun pushBattery(now: Long) {
        if (now - lastBattery < 10_000) return
        val manager = context.getSystemService(Context.BATTERY_SERVICE) as BatteryManager
        val pct = manager.getIntProperty(BatteryManager.BATTERY_PROPERTY_CAPACITY)
        if (pct !in 0..100) return
        lastBattery = now
        if (esp.usbConnected) {
            esp.send("""{"cmd":"battery","pct":$pct}""")
            return
        }
        if (store.talksOverWifi && espKind == "wifi") {
            esp.wifiPost(store.espHost, "/api/battery", JSONObject().put("pct", pct), store.link == "ap")
        }
    }

    private fun probe() {
        espKind = if (store.talksOverWifi) {
            if (esp.probeWifi(store.espHost, store.link == "ap")) "wifi" else "sim"
        } else if (esp.usbConnected) {
            "usb"
        } else {
            "sim"
        }
    }

    private fun pollWifi() {
        val status = esp.wifiStatus(store.espHost, store.link == "ap")
        val stop = synchronized(gate) {
            if (runPath != "wifi") return@synchronized null
            if (status == null) {
                wifiMiss += 1
                val order = active()
                if (wifiMiss >= 5 && order != null) failLocked(order, "ESP tidak menjawab") else null
            } else {
                wifiMiss = 0
                applyEspLocked(status)
            }
        }
        if (stop != null) hardwareStop(stop)
    }

    private fun refreshPayments() {
        data class Pending(val id: String, val demo: Boolean, val expiresAt: Long)
        val pending = synchronized(gate) {
            store.pendingPayments().map { Pending(it.id, it.demo, it.expiresAt) }
        }
        val now = System.currentTimeMillis()
        for (item in pending) {
            if (item.demo) {
                if (now > item.expiresAt) {
                    synchronized(gate) {
                        val order = store.order(item.id) ?: return@synchronized
                        markExpired(order, "Waktu pembayaran habis")
                    }
                }
                continue
            }
            if (now > item.expiresAt) {
                val contract = synchronized(gate) { store.order(item.id)?.contractId.orEmpty() }
                runCatching { cloud.cancelOrder(item.id, contract, "timeout") }
                synchronized(gate) {
                    val order = store.order(item.id) ?: return@synchronized
                    if (order.status == "pending") markExpired(order, "Waktu pembayaran habis")
                }
                continue
            }
            val status = try {
                cloud.paymentStatus(item.id)
            } catch (e: Exception) {
                Log.w(TAG, "status bayar: ${e.message}")
                continue
            }
            synchronized(gate) {
                val order = store.order(item.id) ?: return@synchronized
                when (status) {
                    "paid" -> markPaid(order)
                    "expired" -> markExpired(order, "Pembayaran tidak berhasil atau waktu habis")
                }
            }
        }
    }

    private fun pullCatalog() {
        if (store.demo) return
        try {
            refreshConfig()
        } catch (e: Exception) {
            Log.w(TAG, "GetLastValue: ${e.message}")
        }
    }

    private fun pushHeartbeat() {
        if (store.demo) return
        val pending = store.pendingSyncCount()
        val version = try {
            @Suppress("DEPRECATION")
            val info = context.packageManager.getPackageInfo(context.packageName, 0)
            "${info.versionName}+${info.versionCode}"
        } catch (_: Exception) {
            "1.2.0+8"
        }
        runCatching { cloud.heartbeat(version, pending) }
    }

    private fun pushSync() {
        if (store.demo) return
        val batch = synchronized(gate) { store.unsynced().filter { it.status == "done" } }
        if (batch.isEmpty()) return
        val done = mutableListOf<Pair<String, String>>()
        for (order in batch) {
            val ok = try {
                cloud.pushLog2(order)
            } catch (e: Exception) {
                Log.w(TAG, "PushLog2: ${e.message}")
                false
            }
            if (ok) {
                done += order.id to order.status
            }
        }
        val leftover = synchronized(gate) {
            store.unsynced().filter { it.status == "done" && done.none { d -> d.first == it.id } }
        }
        if (leftover.isNotEmpty()) {
            val ok = try {
                cloud.pushLogHistory(leftover)
            } catch (e: Exception) {
                Log.w(TAG, "PushLogHistory: ${e.message}")
                false
            }
            if (ok) {
                for (order in leftover) done += order.id to order.status
            }
        }
        if (done.isNotEmpty()) synchronized(gate) { store.markSynced(done) }
    }

    private fun onEspLine(line: String) {
        val stop = synchronized(gate) {
            val obj = try {
                JSONObject(line)
            } catch (_: Exception) {
                return@synchronized null
            }
            applyEspLocked(obj)
        }
        if (stop != null) scheduler.execute { hardwareStop(stop) }
    }

    private fun applyEspLocked(obj: JSONObject): String? {
        val order = active() ?: return null
        if (order.status != "dispensing" || runPath == "sim" || runPath == null) return null
        lastContact = System.currentTimeMillis()
        val total = runBase + obj.optInt("ml")
        noteMlLocked(order, total)
        if (store.tankMl <= 0 && order.dispensedMl < order.ml) {
            return failLocked(order, "Air di tangki habis")
        }
        return when (obj.optString("state")) {
            "done" -> finishLocked(order)
            "error" -> failLocked(order, obj.optString("msg").ifBlank { "ESP melaporkan gangguan" })
            else -> if (order.dispensedMl >= order.ml) finishLocked(order) else null
        }
    }

    private fun advanceSimLocked(): String? {
        val order = active() ?: return null
        if (order.status != "dispensing" || runPath != "sim") return null
        noteMlLocked(order, (order.dispensedMl + SIM_STEP_ML).coerceAtMost(order.ml))
        if (store.tankMl <= 0 && order.dispensedMl < order.ml) return failLocked(order, "Air di tangki habis")
        if (order.dispensedMl >= order.ml) return finishLocked(order)
        return null
    }

    private fun watchLocked(): String? {
        val order = active() ?: return null
        if (order.status != "dispensing" || runPath == null || runPath == "sim") return null
        val now = System.currentTimeMillis()
        if (now - lastContact > 20_000) return failLocked(order, "ESP tidak menjawab")
        if (now - lastMlChange > 20_000 && order.dispensedMl < order.ml) {
            return failLocked(order, "Aliran air tidak terdeteksi")
        }
        if (now - runStarted > 180_000 && order.dispensedMl < order.ml) {
            return failLocked(order, "Waktu pengeluaran habis")
        }
        return null
    }

    private fun planDispense(id: String): Plan {
        val order = store.order(id) ?: throw ApiException(404, "Transaksi tidak ditemukan")
        if (order.status != "paid" && !(order.status == "failed" && order.paidAt > 0L)) {
            throw ApiException(409, "Air hanya bisa keluar setelah pembayaran diterima")
        }
        val left = order.ml - order.dispensedMl
        if (left <= 0) {
            finishLocked(order)
            throw ApiException(409, "Volume sudah terpenuhi")
        }
        if (store.tankMl < left) throw ApiException(409, "Sisa air tidak cukup")
        val path = choosePath() ?: throw ApiException(409, "ESP belum tersambung. Air tidak dikeluarkan.")
        order.status = "dispensing"
        order.error = ""
        order.synced = false
        if (path == "sim") order.simulated = true
        store.save(order)
        runPath = path
        runBase = order.dispensedMl
        val now = System.currentTimeMillis()
        runStarted = now
        lastMlChange = now
        lastContact = now
        wifiMiss = 0
        return Plan(path, left, order.dispensedMl)
    }

    private fun choosePath(): String? {
        if (store.talksOverWifi) {
            if (espKind == "wifi") return "wifi"
            return null
        }
        if (esp.usbConnected) return "usb"
        return null
    }

    private fun noteMlLocked(order: Order, total: Int) {
        val delta = total - order.dispensedMl
        if (delta <= 0) return
        val room = store.tankMl
        val take = delta.coerceAtMost(room)
        if (take <= 0) return
        order.dispensedMl += take
        store.tankMl = room - take
        lastMlChange = System.currentTimeMillis()
        store.save(order)
    }

    private fun finishLocked(order: Order): String? {
        val path = runPath
        if (order.status != "done") {
            order.status = "done"
            order.doneAt = System.currentTimeMillis()
            order.error = ""
            order.synced = false
            store.save(order)
        }
        runPath = null
        return if (path == "usb" || path == "wifi") path else null
    }

    private fun failLocked(order: Order, message: String): String? {
        val path = runPath
        runPath = null
        if (order.status != "failed") {
            order.status = "failed"
            order.error = message
            order.synced = false
            store.save(order)
        }
        return if (path == "usb" || path == "wifi") path else null
    }

    private fun markPaid(order: Order) {
        if (order.status != "pending") return
        order.status = "paid"
        order.paidAt = System.currentTimeMillis()
        order.synced = false
        store.save(order)
    }

    private fun markExpired(order: Order, message: String) {
        if (order.status != "pending") return
        order.status = "expired"
        order.error = message
        order.synced = false
        store.save(order)
    }

    private fun hardwareStop(path: String) {
        when (path) {
            "usb" -> esp.send("""{"cmd":"stop"}""")
            "wifi" -> esp.wifiPost(store.espHost, "/api/stop", JSONObject(), store.link == "ap")
        }
    }

    private fun active(): Order? {
        val id = store.activeOrderId ?: return null
        return store.order(id)
    }

    private fun recover() {
        store.purgeOld()
        val id = store.activeOrderId ?: return
        val order = store.order(id)
        if (order == null) {
            store.activeOrderId = null
            return
        }
        if (order.status == "dispensing") {
            order.status = "failed"
            order.error = "Aplikasi berhenti saat air mengalir. Periksa katup, lalu coba lagi."
            order.synced = false
            store.save(order)
            esp.send("""{"cmd":"stop"}""")
        }
    }

    private fun seed() {
        val prefs = context.getSharedPreferences("mesinair", Context.MODE_PRIVATE)
        val bundled = bundledVersion()
        val fromServer = prefs.getBoolean("ui_from_server", false)
        val applied = prefs.getString("bundled_ui", "")
        val hasPage = File(wwwDir, "index.html").isFile
        if (hasPage && (fromServer || applied == bundled)) return
        if (wwwDir.exists()) wwwDir.deleteRecursively()
        copyAssets("www", wwwDir)
        prefs.edit().putString("bundled_ui", bundled).putBoolean("ui_from_server", false).commit()
    }

    private fun bundledVersion(): String {
        return try {
            context.assets.open("www/version.txt").bufferedReader().use { it.readText() }.trim().ifBlank { "1.0.0" }
        } catch (_: Exception) {
            "1.0.0"
        }
    }

    private fun copyAssets(path: String, dest: File) {
        val children = context.assets.list(path) ?: return
        if (children.isEmpty()) {
            dest.parentFile?.mkdirs()
            context.assets.open(path).use { input ->
                FileOutputStream(dest).use { output -> input.copyTo(output) }
            }
            return
        }
        dest.mkdirs()
        for (name in children) copyAssets("$path/$name", File(dest, name))
    }

    private fun startServer() {
        for (port in 8765..8775) {
            try {
                val created = LocalServer(this, port)
                created.start(8_000, false)
                homeUrl = "http://127.0.0.1:$port/"
                return
            } catch (_: java.io.IOException) {
                Log.w(TAG, "port $port terpakai")
            }
        }
        throw IllegalStateException("Port lokal penuh")
    }

    private fun uiVersion(): String {
        val file = File(wwwDir, "version.txt")
        if (!file.isFile) return "1.0.0"
        return file.readText().trim().ifBlank { "1.0.0" }
    }

    private fun unzip(zipFile: File, dest: File) {
        var count = 0
        var total = 0L
        ZipFile(zipFile).use { zip ->
            val entries = zip.entries()
            while (entries.hasMoreElements()) {
                val entry = entries.nextElement()
                val name = safeName(entry.name) ?: continue
                if (entry.isDirectory) continue
                count += 1
                if (count > 40) throw IllegalStateException("Paket UI tidak wajar")
                val out = File(dest, name)
                out.parentFile?.mkdirs()
                val root = dest.canonicalFile.path + File.separator
                if (!out.canonicalFile.path.startsWith(root)) throw IllegalStateException("Paket UI ditolak")
                zip.getInputStream(entry).use { input ->
                    FileOutputStream(out).use { output ->
                        val buf = ByteArray(8192)
                        while (true) {
                            val n = input.read(buf)
                            if (n < 0) break
                            total += n
                            if (total > Cloud.MAX_UI_BYTES) throw IllegalStateException("Paket UI terlalu besar")
                            output.write(buf, 0, n)
                        }
                    }
                }
            }
        }
    }

    private fun hoist(dir: File) {
        if (File(dir, "index.html").isFile) return
        val children = dir.listFiles()?.filter { !it.name.startsWith(".") } ?: return
        if (children.size == 1 && children[0].isDirectory && File(children[0], "index.html").isFile) {
            children[0].listFiles()?.forEach { file -> file.renameTo(File(dir, file.name)) }
            children[0].delete()
        }
    }

    private fun swapWww(next: File) {
        val old = File(context.filesDir, "www-old")
        if (old.exists()) old.deleteRecursively()
        if (wwwDir.exists()) {
            if (!wwwDir.renameTo(old)) {
                copyTree(next, wwwDir)
                next.deleteRecursively()
                return
            }
        }
        if (!next.renameTo(wwwDir)) {
            if (old.exists()) old.renameTo(wwwDir)
            throw IllegalStateException("Gagal memasang UI")
        }
        old.deleteRecursively()
    }

    private fun copyTree(from: File, to: File) {
        from.walkTopDown().filter { it.isFile }.forEach { file ->
            val target = File(to, file.relativeTo(from).path)
            target.parentFile?.mkdirs()
            file.copyTo(target, overwrite = true)
        }
    }

    private fun safeName(name: String): String? {
        val normalized = name.replace('\\', '/').trim().trimStart('/')
        if (normalized.isBlank() || normalized.endsWith("/")) return null
        if (normalized.contains("..") || normalized.startsWith("__MACOSX/") || normalized.contains(":")) return null
        return normalized
    }

    private fun cleanHost(raw: String, mode: String): String {
        var host = raw.trim().removePrefix("http://").removePrefix("https://").substringBefore("/")
        if (host.isBlank() && mode == "ap") host = "192.168.4.1"
        return host
    }

    private fun productJson(product: Product): JSONObject {
        return JSONObject()
            .put("sku", product.sku)
            .put("ml", product.ml)
            .put("price", product.price)
            .put("label", product.label)
            .put("volumeId", product.volumeId)
    }

    private fun orderJson(order: Order): JSONObject {
        return JSONObject()
            .put("id", order.id)
            .put("sku", order.sku)
            .put("label", order.label)
            .put("ml", order.ml)
            .put("amount", order.amount)
            .put("status", order.status)
            .put("qrText", order.qrText)
            .put("qrUrl", order.qrUrl)
            .put("demo", order.demo)
            .put("simulated", order.simulated)
            .put("expiresAt", order.expiresAt)
            .put("dispensedMl", order.dispensedMl)
            .put("error", order.error)
            .put("paymentMethod", order.paymentMethod)
            .put("contractId", order.contractId)
    }

    private data class Plan(val path: String, val left: Int, val base: Int)

    private data class PendingUi(val version: String, val url: String, val sha256: String, val notes: String)

    companion object {
        private const val TAG = "MesinAir"
        private const val SIM_STEP_ML = 5
    }
}
