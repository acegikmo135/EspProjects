package com.wifisense.app

import android.content.Context
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.NetworkRequest
import android.net.Uri
import android.net.wifi.WifiNetworkSpecifier
import android.os.Build
import android.provider.OpenableColumns
import java.io.ByteArrayOutputStream
import java.net.HttpURLConnection
import java.net.URL

/** Makes the app talk to the hub's Wi-Fi even though that network has no internet (Android would otherwise use mobile data). */
object Net {
    @Volatile var net: Network? = null
    private var cb: ConnectivityManager.NetworkCallback? = null

    private fun callback(cm: ConnectivityManager, onChange: (Boolean) -> Unit) = object : ConnectivityManager.NetworkCallback() {
        override fun onAvailable(n: Network) { net = n; cm.bindProcessToNetwork(n); onChange(true) }
        override fun onLost(n: Network) { if (net == n) { net = null; cm.bindProcessToNetwork(null); onChange(false) } }
        override fun onUnavailable() { onChange(false) }
    }

    /** Use whatever Wi-Fi the phone is connected to (the hub's "WiFiSense" network). */
    fun bindWifi(ctx: Context, onChange: (Boolean) -> Unit = {}) {
        val cm = ctx.getSystemService(ConnectivityManager::class.java) ?: return
        release(ctx)
        val req = NetworkRequest.Builder().addTransportType(NetworkCapabilities.TRANSPORT_WIFI).build()
        val c = callback(cm, onChange); cb = c
        try { cm.requestNetwork(req, c) } catch (_: Exception) {}
    }

    /** Android 10+: ask the system to connect to the hub's Wi-Fi (the user approves one dialog). */
    fun connectToHub(ctx: Context, ssid: String, pass: String, onChange: (Boolean) -> Unit): Boolean {
        if (Build.VERSION.SDK_INT < 29) return false
        val cm = ctx.getSystemService(ConnectivityManager::class.java) ?: return false
        release(ctx)
        val b = WifiNetworkSpecifier.Builder().setSsid(ssid)
        if (pass.length >= 8) b.setWpa2Passphrase(pass)
        val req = NetworkRequest.Builder().addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
            .removeCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET).setNetworkSpecifier(b.build()).build()
        val c = callback(cm, onChange); cb = c
        return try { cm.requestNetwork(req, c); true } catch (_: Exception) { false }
    }

    fun release(ctx: Context) {
        val cm = ctx.getSystemService(ConnectivityManager::class.java) ?: return
        cb?.let { try { cm.unregisterNetworkCallback(it) } catch (_: Exception) {} }
        cb = null
    }
}

class HubClient {
    @Volatile var host: String = "192.168.4.1"

    private fun open(path: String, timeout: Int): HttpURLConnection {
        val url = URL("http://$host$path")
        val c = (Net.net?.openConnection(url) ?: url.openConnection()) as HttpURLConnection
        c.connectTimeout = timeout; c.readTimeout = timeout; c.useCaches = false
        return c
    }

    fun get(path: String, timeout: Int = 1500): String {
        val c = open(path, timeout)
        try { return c.inputStream.bufferedReader().use { it.readText() } } finally { c.disconnect() }
    }

    fun post(path: String, body: String? = null, timeout: Int = 4000): String {
        val c = open(path, timeout)
        try {
            c.requestMethod = "POST"; c.doOutput = true
            c.setRequestProperty("Content-Type", "application/json")
            c.outputStream.use { it.write((body ?: "").toByteArray()) }
            return c.inputStream.bufferedReader().use { it.readText() }
        } finally { c.disconnect() }
    }

    /** Upload a firmware image (the hub's wifisense-hub-...-ota.bin) to the hub's /update page. */
    fun uploadFirmware(ctx: Context, uri: Uri, onProgress: (Int) -> Unit): Boolean {
        var size = -1L
        ctx.contentResolver.query(uri, arrayOf(OpenableColumns.SIZE), null, null, null)?.use { if (it.moveToFirst()) size = it.getLong(0) }
        val boundary = "----wifisense" + System.currentTimeMillis()
        val head = ("--$boundary\r\nContent-Disposition: form-data; name=\"update\"; filename=\"firmware.bin\"\r\nContent-Type: application/octet-stream\r\n\r\n").toByteArray()
        val tail = ("\r\n--$boundary--\r\n").toByteArray()
        val data: ByteArray = ctx.contentResolver.openInputStream(uri)?.use { ins ->
            val bo = ByteArrayOutputStream(if (size > 0) size.toInt() else 1 shl 20); ins.copyTo(bo); bo.toByteArray()
        } ?: return false
        val c = open("/update", 60000)
        try {
            c.requestMethod = "POST"; c.doOutput = true
            c.setRequestProperty("Content-Type", "multipart/form-data; boundary=$boundary")
            c.setFixedLengthStreamingMode(head.size + data.size + tail.size)
            c.outputStream.use { os ->
                os.write(head)
                var off = 0
                while (off < data.size) { val n = minOf(8192, data.size - off); os.write(data, off, n); off += n; onProgress(off * 100 / data.size) }
                os.write(tail)
            }
            val r = c.inputStream.bufferedReader().use { it.readText() }
            return r.contains("true")
        } finally { c.disconnect() }
    }
}
