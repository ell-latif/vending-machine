package com.mesinair.tablet

import android.Manifest
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageManager
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbManager
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.NetworkRequest
import android.net.wifi.WifiConfiguration
import android.net.wifi.WifiManager
import android.net.wifi.WifiNetworkSpecifier
import android.os.Build
import android.os.Bundle
import android.util.Log
import android.view.View
import android.view.WindowInsets
import android.view.WindowInsetsController
import android.view.WindowManager
import android.webkit.WebResourceRequest
import android.webkit.WebSettings
import android.webkit.WebView
import android.webkit.WebViewClient
import android.widget.TextView
import androidx.activity.OnBackPressedCallback
import androidx.appcompat.app.AppCompatActivity
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

class MainActivity : AppCompatActivity() {
    private lateinit var machine: Machine
    private var webView: WebView? = null
    private var wifiCallback: ConnectivityManager.NetworkCallback? = null
    private var askingUsb = false

    private val usbReceiver = object : BroadcastReceiver() {
        override fun onReceive(context: Context, intent: Intent) {
            when (intent.action) {
                ACTION_USB_PERMISSION -> {
                    askingUsb = false
                    if (intent.getBooleanExtra(UsbManager.EXTRA_PERMISSION_GRANTED, false)) {
                        scanUsb()
                    }
                }
                UsbManager.ACTION_USB_DEVICE_ATTACHED -> scanUsb()
                UsbManager.ACTION_USB_DEVICE_DETACHED -> {
                    val device = usbDevice(intent) ?: return
                    if (VENDORS.contains(device.vendorId)) machine.detachUsb()
                }
            }
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        try {
            openTablet()
        } catch (e: Throwable) {
            Log.e(TAG, "buka", e)
            showMessage(e.message ?: "Aplikasi gagal dibuka")
        }
    }

    private fun openTablet() {
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        machine = (application as MesinApp).machine
        machine.wifiStarter = { ssid, password -> connectEspWifi(ssid, password) }
        machine.wifiReleaser = { runOnUiThread { releaseEspWifi() } }
        if (!machine.ready) {
            showMessage(machine.failReason.ifBlank { "Aplikasi lokal gagal dijalankan" })
            return
        }
        val web = try {
            WebView(this)
        } catch (e: Throwable) {
            Log.e(TAG, "WebView", e)
            showMessage("Tablet ini tidak bisa membuka halaman. Aktifkan Android System WebView, lalu buka lagi.")
            return
        }
        web.settings.javaScriptEnabled = true
        web.settings.domStorageEnabled = true
        web.settings.cacheMode = WebSettings.LOAD_NO_CACHE
        web.settings.useWideViewPort = true
        web.settings.loadWithOverviewMode = true
        web.settings.setSupportZoom(false)
        web.settings.builtInZoomControls = false
        web.settings.displayZoomControls = false
        web.settings.allowFileAccess = false
        web.webViewClient = object : WebViewClient() {
            override fun shouldOverrideUrlLoading(view: WebView, request: WebResourceRequest): Boolean {
                return leaveLocal(request.url.host)
            }

            @Deprecated("Deprecated in Java")
            override fun shouldOverrideUrlLoading(view: WebView, url: String): Boolean {
                return leaveLocal(android.net.Uri.parse(url).host)
            }
        }
        if ((applicationInfo.flags and android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE) != 0) {
            WebView.setWebContentsDebuggingEnabled(true)
        }
        web.loadUrl(machine.homeUrl)
        webView = web
        setContentView(web)
        web.post { hideSystemBars() }
        onBackPressedDispatcher.addCallback(this, object : OnBackPressedCallback(true) {
            override fun handleOnBackPressed() {
                web.evaluateJavascript("window.mesinBack&&window.mesinBack()") { }
            }
        })
        val filter = IntentFilter().apply {
            addAction(ACTION_USB_PERMISSION)
            addAction(UsbManager.ACTION_USB_DEVICE_ATTACHED)
            addAction(UsbManager.ACTION_USB_DEVICE_DETACHED)
        }
        try {
            if (Build.VERSION.SDK_INT >= 33) {
                registerReceiver(usbReceiver, filter, RECEIVER_NOT_EXPORTED)
            } else {
                @Suppress("UnspecifiedRegisterReceiverFlag")
                registerReceiver(usbReceiver, filter)
            }
        } catch (e: Exception) {
            Log.e(TAG, "penerima USB", e)
        }
    }

    override fun onResume() {
        super.onResume()
        scanUsb()
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        setIntent(intent)
        if (intent.action == UsbManager.ACTION_USB_DEVICE_ATTACHED) scanUsb()
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) hideSystemBars()
    }

    override fun onDestroy() {
        if (::machine.isInitialized) {
            machine.wifiStarter = null
            machine.wifiReleaser = null
        }
        releaseEspWifi()
        runCatching { unregisterReceiver(usbReceiver) }
        super.onDestroy()
    }

    private fun leaveLocal(host: String?): Boolean {
        return host != "127.0.0.1" && host != "localhost"
    }

    private fun showMessage(text: String) {
        val message = TextView(this)
        message.text = text
        message.textSize = 22f
        message.setPadding(48, 48, 48, 48)
        setContentView(message)
    }

    private fun scanUsb() {
        if (!::machine.isInitialized || isFinishing) return
        try {
            val manager = getSystemService(USB_SERVICE) as UsbManager
            var found = false
            for (device in manager.deviceList.values) {
                if (!VENDORS.contains(device.vendorId)) continue
                found = true
                if (manager.hasPermission(device)) {
                    askingUsb = false
                    if (!machine.esp.usbConnected) machine.attachUsb(device, manager)
                } else if (!askingUsb) {
                    askingUsb = true
                    manager.requestPermission(device, usbPermissionIntent())
                }
            }
            if (!found) askingUsb = false
        } catch (e: Exception) {
            askingUsb = false
            Log.e(TAG, "USB", e)
        }
    }

    private fun usbPermissionIntent(): PendingIntent {
        val intent = Intent(ACTION_USB_PERMISSION).setPackage(packageName)
        var flags = PendingIntent.FLAG_UPDATE_CURRENT
        if (Build.VERSION.SDK_INT >= 31) flags = flags or PendingIntent.FLAG_MUTABLE
        if (Build.VERSION.SDK_INT >= 34) flags = flags or PendingIntent.FLAG_ALLOW_UNSAFE_IMPLICIT_INTENT
        return PendingIntent.getBroadcast(this, 0, intent, flags)
    }

    private fun releaseEspWifi() {
        wifiCallback?.let { callback ->
            val cm = getSystemService(CONNECTIVITY_SERVICE) as ConnectivityManager
            runCatching { cm.unregisterNetworkCallback(callback) }
        }
        wifiCallback = null
        if (::machine.isInitialized) machine.esp.wifiNetwork = null
    }

    private fun connectEspWifi(ssid: String, password: String): String {
        if (ssid.isBlank()) return "Isi SSID terlebih dahulu"
        if (password.isBlank()) return "Isi kata sandi Wi-Fi ESP"
        if (missingWifiPermission()) {
            runOnUiThread { askWifiPermissions() }
            return "Izinkan lokasi di dialog Android, lalu tekan sambungkan lagi"
        }
        val box = arrayOf("")
        val latch = CountDownLatch(1)
        runOnUiThread {
            box[0] = if (Build.VERSION.SDK_INT >= 29) connectQ(ssid, password) else connectLegacy(ssid, password)
            latch.countDown()
        }
        latch.await(4, TimeUnit.SECONDS)
        return box[0].ifBlank { "Permintaan sambungan dikirim" }
    }

    private fun connectQ(ssid: String, password: String): String {
        return try {
            val cm = getSystemService(CONNECTIVITY_SERVICE) as ConnectivityManager
            wifiCallback?.let { runCatching { cm.unregisterNetworkCallback(it) } }
            val spec = WifiNetworkSpecifier.Builder()
                .setSsid(ssid)
                .setWpa2Passphrase(password)
                .build()
            val request = NetworkRequest.Builder()
                .addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
                .removeCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
                .setNetworkSpecifier(spec)
                .build()
            val callback = object : ConnectivityManager.NetworkCallback() {
                override fun onAvailable(network: Network) {
                    machine.esp.wifiNetwork = network
                    machine.wifiNote = "Wi-Fi ESP tersambung"
                }

                override fun onUnavailable() {
                    machine.esp.wifiNetwork = null
                    machine.wifiNote = "Wi-Fi ESP tidak ditemukan"
                }

                override fun onLost(network: Network) {
                    machine.esp.wifiNetwork = null
                    machine.wifiNote = "Wi-Fi ESP terputus"
                }
            }
            wifiCallback = callback
            cm.requestNetwork(request, callback)
            "Terima permintaan sambungan di dialog Android"
        } catch (e: SecurityException) {
            e.message ?: "Izin Wi-Fi ditolak"
        }
    }

    @Suppress("DEPRECATION")
    private fun connectLegacy(ssid: String, password: String): String {
        val wm = applicationContext.getSystemService(WIFI_SERVICE) as WifiManager
        val conf = WifiConfiguration()
        conf.SSID = "\"$ssid\""
        conf.preSharedKey = "\"$password\""
        val netId = wm.addNetwork(conf)
        if (netId == -1) return "Gagal menambahkan jaringan"
        wm.disconnect()
        wm.enableNetwork(netId, true)
        wm.reconnect()
        return "Mencoba menyambung ke $ssid"
    }

    private fun missingWifiPermission(): Boolean {
        if (checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) != PackageManager.PERMISSION_GRANTED) {
            return true
        }
        return Build.VERSION.SDK_INT >= 33 &&
            checkSelfPermission(Manifest.permission.NEARBY_WIFI_DEVICES) != PackageManager.PERMISSION_GRANTED
    }

    private fun askWifiPermissions() {
        val needs = mutableListOf<String>()
        if (checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) != PackageManager.PERMISSION_GRANTED) {
            needs.add(Manifest.permission.ACCESS_FINE_LOCATION)
        }
        if (Build.VERSION.SDK_INT >= 33 &&
            checkSelfPermission(Manifest.permission.NEARBY_WIFI_DEVICES) != PackageManager.PERMISSION_GRANTED
        ) {
            needs.add(Manifest.permission.NEARBY_WIFI_DEVICES)
        }
        if (needs.isNotEmpty()) requestPermissions(needs.toTypedArray(), 21)
    }

    private fun hideSystemBars() {
        try {
            if (Build.VERSION.SDK_INT >= 30) {
                val controller = window.decorView.windowInsetsController ?: return
                controller.hide(WindowInsets.Type.systemBars())
                controller.systemBarsBehavior = WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            } else {
                @Suppress("DEPRECATION")
                window.decorView.systemUiVisibility = (
                    View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                        or View.SYSTEM_UI_FLAG_FULLSCREEN
                        or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                        or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                        or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                        or View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    )
            }
        } catch (e: Throwable) {
            Log.w(TAG, "bilah sistem", e)
        }
    }

    private fun usbDevice(intent: Intent): UsbDevice? {
        return if (Build.VERSION.SDK_INT >= 33) {
            intent.getParcelableExtra(UsbManager.EXTRA_DEVICE, UsbDevice::class.java)
        } else {
            @Suppress("DEPRECATION")
            intent.getParcelableExtra(UsbManager.EXTRA_DEVICE)
        }
    }

    companion object {
        private const val TAG = "MesinAir"
        private const val ACTION_USB_PERMISSION = "com.mesinair.tablet.USB_PERMISSION"
        private val VENDORS = setOf(0x303A, 0x10C4, 0x1A86, 0x0403)
    }
}
