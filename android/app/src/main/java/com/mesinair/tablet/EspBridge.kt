package com.mesinair.tablet

import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbDeviceConnection
import android.net.Network
import android.util.Log
import com.hoho.android.usbserial.driver.CdcAcmSerialDriver
import com.hoho.android.usbserial.driver.ProbeTable
import com.hoho.android.usbserial.driver.UsbSerialPort
import com.hoho.android.usbserial.driver.UsbSerialProber
import com.hoho.android.usbserial.util.SerialInputOutputManager
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.net.HttpURLConnection
import java.net.URL

/**
 * Jalur mesin ke ESP32-S3.
 * USB mengirim satu JSON per baris: {"cmd":"dispense","ml":100,"order":"..."}
 * Balasan: {"state":"running|done|error","ml":40,"msg":""}
 * ml pada balasan dihitung dari 0 untuk perintah yang sedang berjalan.
 * Wi-Fi satu jaringan memakai internet tablet yang sedang aktif.
 * Hotspot ESP memakai jaringan yang diminta Android, lewat GET /api/status
 * serta POST /api/dispense dan POST /api/stop.
 */
class EspBridge(private val onLine: (String) -> Unit) {
    @Volatile var usbConnected: Boolean = false
        private set

    @Volatile var wifiNetwork: Network? = null

    private val usbLock = Any()
    private var port: UsbSerialPort? = null
    private var io: SerialInputOutputManager? = null
    private val raw = ByteArrayOutputStream()

    fun attach(device: UsbDevice, connection: UsbDeviceConnection) {
        synchronized(usbLock) {
            closeUsb()
            val driver = espressif.probeDevice(device)
                ?: UsbSerialProber.getDefaultProber().probeDevice(device)
                ?: if (device.vendorId == 0x303A) CdcAcmSerialDriver(device) else null
            if (driver == null) {
                Log.w(TAG, "USB tidak dikenal vendor=${device.vendorId}")
                connection.close()
                return
            }
            val opened = driver.ports.firstOrNull()
            if (opened == null) {
                connection.close()
                return
            }
            opened.open(connection)
            // USB-Serial/JTAG ESP32-S3 menolak pengaturan baud. Data tetap jalan.
            runCatching { opened.setParameters(115200, 8, UsbSerialPort.STOPBITS_1, UsbSerialPort.PARITY_NONE) }
            // Lepas DTR/RTS agar chip tidak tertahan di reset saat tablet membuka USB.
            runCatching { opened.setDTR(false) }
            runCatching { opened.setRTS(false) }
            port = opened
            usbConnected = true
            val manager = SerialInputOutputManager(opened, object : SerialInputOutputManager.Listener {
                override fun onNewData(data: ByteArray) = ingest(data)
                override fun onRunError(e: Exception) {
                    Log.w(TAG, "USB putus: ${e.message}")
                    usbConnected = false
                }
            })
            manager.setReadTimeout(200)
            io = manager
            manager.start()
            raw.reset()
        }
        send("""{"cmd":"status"}""")
    }

    fun detach() {
        synchronized(usbLock) { closeUsb() }
    }

    fun send(line: String): Boolean {
        val current = port ?: return false
        return try {
            val bytes = (line.trim() + "\n").toByteArray(Charsets.UTF_8)
            synchronized(usbLock) { current.write(bytes, 1000) }
            true
        } catch (e: Exception) {
            Log.w(TAG, "gagal kirim USB: ${e.message}")
            usbConnected = false
            false
        }
    }

    fun probeWifi(host: String, viaHotspot: Boolean): Boolean {
        if (host.isBlank()) return false
        return try {
            val response = get(host, "/api/status", 800, viaHotspot)
            response != null
        } catch (_: Exception) {
            false
        }
    }

    fun wifiStatus(host: String, viaHotspot: Boolean): JSONObject? = get(host, "/api/status", 700, viaHotspot)

    fun wifiPost(host: String, path: String, body: JSONObject, viaHotspot: Boolean): Boolean {
        return try {
            val conn = open(host, path, 1500, viaHotspot)
            conn.requestMethod = "POST"
            conn.doOutput = true
            conn.setRequestProperty("Content-Type", "application/json; charset=utf-8")
            conn.outputStream.use { it.write(body.toString().toByteArray(Charsets.UTF_8)) }
            val code = conn.responseCode
            conn.disconnect()
            code in 200..299
        } catch (e: Exception) {
            Log.w(TAG, "Wi-Fi ESP gagal: ${e.message}")
            false
        }
    }

    private fun get(host: String, path: String, timeout: Int, viaHotspot: Boolean): JSONObject? {
        val conn = open(host, path, timeout, viaHotspot)
        conn.requestMethod = "GET"
        val code = conn.responseCode
        if (code !in 200..299) {
            conn.disconnect()
            return null
        }
        val text = conn.inputStream.bufferedReader().use { it.readText() }
        conn.disconnect()
        return JSONObject(text)
    }

    private fun open(host: String, path: String, timeout: Int, viaHotspot: Boolean): HttpURLConnection {
        val url = URL("http://${host.trim().trimEnd('/')}$path")
        val network = if (viaHotspot) wifiNetwork else null
        val conn = (if (network != null) network.openConnection(url) else url.openConnection()) as HttpURLConnection
        conn.connectTimeout = timeout
        conn.readTimeout = timeout
        conn.setRequestProperty("Accept", "application/json")
        return conn
    }

    private fun ingest(data: ByteArray) {
        raw.write(data)
        val all = raw.toByteArray()
        var start = 0
        for (i in all.indices) {
            if (all[i] == '\n'.code.toByte() || all[i] == '\r'.code.toByte()) {
                if (i > start) {
                    val line = all.copyOfRange(start, i).toString(Charsets.UTF_8).trim()
                    if (line.startsWith("{")) onLine(line)
                }
                start = i + 1
            }
        }
        raw.reset()
        if (start < all.size) raw.write(all, start, all.size - start)
    }

    private fun closeUsb() {
        usbConnected = false
        runCatching { io?.stop() }
        io = null
        runCatching { port?.close() }
        port = null
        raw.reset()
    }

    companion object {
        private const val TAG = "MesinAir"
        private val espressif = UsbSerialProber(ProbeTable().apply {
            addProduct(0x303A, 0x1001, CdcAcmSerialDriver::class.java)
            addProduct(0x303A, 0x0002, CdcAcmSerialDriver::class.java)
        })
    }
}
