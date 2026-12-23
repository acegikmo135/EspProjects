package com.wifisense.wifisense_app

import android.content.Context
import android.content.Intent
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.NetworkRequest
import android.net.wifi.WifiConfiguration
import android.net.wifi.WifiManager
import android.net.wifi.WifiNetworkSpecifier
import android.net.wifi.WifiNetworkSuggestion
import android.os.Build
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.engine.FlutterEngine
import io.flutter.plugin.common.MethodCall
import io.flutter.plugin.common.MethodChannel
import java.io.File

/**
 * Native side of the app: makes the process talk to the hub's Wi-Fi (which has no internet) and implements "Auto connect".
 * Android 10+ does not let an app silently switch Wi-Fi: the system shows one approval sheet, after that the request stays
 * open and keeps scanning. Android 8-9 still allows dropping the current Wi-Fi and joining the hub directly.
 */
class MainActivity : FlutterActivity() {
    private var cb: ConnectivityManager.NetworkCallback? = null
    private var pending: MethodChannel.Result? = null
    private val PICK = 4711

    private fun cm() = getSystemService(ConnectivityManager::class.java)

    private fun releaseNet() {
        cb?.let { try { cm().unregisterNetworkCallback(it) } catch (_: Exception) {} }
        cb = null
    }

    private fun callback(ch: MethodChannel) = object : ConnectivityManager.NetworkCallback() {
        override fun onAvailable(n: Network) { cm().bindProcessToNetwork(n); runOnUiThread { ch.invokeMethod("net", true) } }
        override fun onLost(n: Network) { cm().bindProcessToNetwork(null); runOnUiThread { ch.invokeMethod("net", false) } }
        override fun onUnavailable() { runOnUiThread { ch.invokeMethod("net", false) } }
    }

    override fun configureFlutterEngine(engine: FlutterEngine) {
        super.configureFlutterEngine(engine)
        val ch = MethodChannel(engine.dartExecutor.binaryMessenger, "wifisense/net")
        ch.setMethodCallHandler { call: MethodCall, res: MethodChannel.Result ->
            when (call.method) {
                "sdk" -> res.success(Build.VERSION.SDK_INT)
                "bindWifi" -> {
                    releaseNet()
                    val req = NetworkRequest.Builder().addTransportType(NetworkCapabilities.TRANSPORT_WIFI).build()
                    val c = callback(ch); cb = c
                    try { cm().requestNetwork(req, c); res.success(true) } catch (e: Exception) { res.success(false) }
                }
                "connectHub" -> {
                    val ssid = call.argument<String>("ssid") ?: ""; val pass = call.argument<String>("pass") ?: ""
                    if (Build.VERSION.SDK_INT >= 29) {
                        releaseNet()
                        val b = WifiNetworkSpecifier.Builder().setSsid(ssid)
                        if (pass.length >= 8) b.setWpa2Passphrase(pass)
                        val req = NetworkRequest.Builder().addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
                            .removeCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET).setNetworkSpecifier(b.build()).build()
                        val c = callback(ch); cb = c
                        try { cm().requestNetwork(req, c); res.success("requested") } catch (e: Exception) { res.success("error") }
                    } else res.success(legacy(ssid, pass))
                }
                "suggest" -> {
                    val ssid = call.argument<String>("ssid") ?: ""; val pass = call.argument<String>("pass") ?: ""
                    res.success(suggest(ssid, pass))
                }
                "release" -> { releaseNet(); cm().bindProcessToNetwork(null); res.success(true) }
                "pickFile" -> {
                    pending?.success(null); pending = res
                    val i = Intent(Intent.ACTION_GET_CONTENT).apply { type = "*/*"; addCategory(Intent.CATEGORY_OPENABLE) }
                    startActivityForResult(i, PICK)
                }
                else -> res.notImplemented()
            }
        }
    }

    @Suppress("DEPRECATION")
    private fun legacy(ssid: String, pass: String): String {
        val wm = applicationContext.getSystemService(WifiManager::class.java) ?: return "error"
        return try {
            if (!wm.isWifiEnabled) wm.isWifiEnabled = true
            val c = WifiConfiguration().apply {
                SSID = "\"" + ssid + "\""
                if (pass.length >= 8) preSharedKey = "\"" + pass + "\"" else allowedKeyManagement.set(WifiConfiguration.KeyMgmt.NONE)
            }
            val id = wm.addNetwork(c)
            if (id < 0) "error" else { wm.disconnect(); wm.enableNetwork(id, true); wm.reconnect(); "joined" }
        } catch (e: Exception) { "error" }
    }

    private fun suggest(ssid: String, pass: String): String {
        if (Build.VERSION.SDK_INT < 30) return "unsupported"
        val wm = applicationContext.getSystemService(WifiManager::class.java) ?: return "error"
        return try {
            val b = WifiNetworkSuggestion.Builder().setSsid(ssid).setIsAppInteractionRequired(false)
            if (pass.length >= 8) b.setWpa2Passphrase(pass)
            val l = listOf(b.build()); wm.removeNetworkSuggestions(l); wm.addNetworkSuggestions(l).toString()
        } catch (e: Exception) { "error" }
    }

    @Deprecated("Deprecated in Java")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode != PICK) return
        val res = pending; pending = null
        val uri = data?.data
        if (resultCode != RESULT_OK || uri == null) { res?.success(null); return }
        Thread {
            try {
                val f = File(cacheDir, "pick.bin")
                contentResolver.openInputStream(uri)!!.use { i -> f.outputStream().use { o -> i.copyTo(o) } }
                runOnUiThread { res?.success(f.absolutePath) }
            } catch (e: Exception) { runOnUiThread { res?.success(null) } }
        }.start()
    }
}
