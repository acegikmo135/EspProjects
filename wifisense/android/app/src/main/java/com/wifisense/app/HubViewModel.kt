package com.wifisense.app

import android.app.Application
import android.content.Context
import android.net.Uri
import android.util.Base64
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import org.json.JSONArray
import org.json.JSONObject
import java.util.Calendar

class Ring(val n: Int) {
    val a = FloatArray(n); var count = 0; private var head = 0
    fun add(v: Float) { a[head] = v; head = (head + 1) % n; if (count < n) count++ }
    /** oldest first */
    fun get(i: Int): Float = a[(head - count + i + n * 2) % n]
    fun last(): Float = if (count == 0) 0f else get(count - 1)
    fun max(): Float { var m = 0f; for (i in 0 until count) m = maxOf(m, get(i)); return m }
}

data class Ev(val t: Long, val text: String, val kind: Int)   // kind 0 info, 1 presence, 2 warning

enum class HeatMode(val label: String) { RAW("Raw"), AI("AI belief"), BLEND("Blend"), DWELL("Dwell") }

class HubViewModel(app: Application) : AndroidViewModel(app) {
    private val ctx: Context = app.applicationContext
    private val prefs = ctx.getSharedPreferences("ws", Context.MODE_PRIVATE)
    val client = HubClient()
    private val N = HeatField.N

    var host by mutableStateOf(prefs.getString("host", "192.168.4.1")!!)
    var ssid by mutableStateOf(prefs.getString("ssid", "WiFiSense")!!)
    var pass by mutableStateOf(prefs.getString("pass", "sense1234")!!)
    var keepOn by mutableStateOf(prefs.getBoolean("keepOn", true))
    var vibrate by mutableStateOf(prefs.getBoolean("vibrate", true))
    var demo by mutableStateOf(false)
    var connected by mutableStateOf(false)
    var state by mutableStateOf(HubState())
    var raw by mutableStateOf(RawInfo())
    var cfg by mutableStateOf(HubCfg())
    var cfgLoaded by mutableStateOf(false)
    var heatVer by mutableIntStateOf(0)
    var busy by mutableStateOf("")
    var toast by mutableStateOf("")

    // layers / view
    var layerRaw by mutableStateOf(true)
    var layerAi by mutableStateOf(true)
    var layerLinks by mutableStateOf(true)
    var layerTrail by mutableStateOf(true)
    var terrain by mutableStateOf(true)
    var heatMode by mutableStateOf(HeatMode.RAW)
    var viewPreset by mutableStateOf("iso")
    var viewTick by mutableIntStateOf(0)

    // data
    val heat = FloatArray(N * N)          // smoothed raw map (1.0 = trigger level)
    val aiHeat = FloatArray(N * N)
    val dwell = FloatArray(N * N)
    val scoreRing = Ring(240)
    val thrRing = Ring(240)
    val linkZ = Array(4) { Ring(240) }
    val rssiRing = Array(4) { Ring(240) }
    val events = mutableStateListOf<Ev>()
    var presentSec by mutableStateOf(prefs.getFloat("presentSec", 0f))
    var eventsCount by mutableIntStateOf(prefs.getInt("eventsCount", 0))
    private val rawTmp = FloatArray(N * N)
    private val aiTmp = FloatArray(N * N)
    private var lastPresent = false
    private var lastNearby = false
    private var lastCalib = false
    private var lastSave = 0L

    init {
        val day = Calendar.getInstance().get(Calendar.DAY_OF_YEAR)
        if (prefs.getInt("day", day) != day) { presentSec = 0f; eventsCount = 0 }
        prefs.getString("dwell", null)?.let { s -> try { val b = Base64.decode(s, Base64.NO_WRAP); for (i in 0 until minOf(b.size, N * N)) dwell[i] = (b[i].toInt() and 255) / 255f * 40f } catch (_: Exception) {} }
        Net.bindWifi(ctx)
        viewModelScope.launch { loop() }
    }

    fun saveSettings() { prefs.edit().putString("host", host).putString("ssid", ssid).putString("pass", pass).putBoolean("keepOn", keepOn).putBoolean("vibrate", vibrate).apply() }

    private fun addEv(text: String, kind: Int) {
        events.add(0, Ev(System.currentTimeMillis(), text, kind)); while (events.size > 80) events.removeAt(events.size - 1)
    }

    private suspend fun loop() {
        var fails = 0
        val t0 = System.nanoTime()
        while (true) {
            if (demo) {
                val t = (System.nanoTime() - t0) / 1e9f
                val (s, r) = Demo.step(t, cfg)
                if (!connected) connected = true
                apply(s, r)
            } else {
                try {
                    val pair = withContext(Dispatchers.IO) {
                        client.host = host
                        val s = client.get("/api/state")
                        val r = try { client.get("/api/raw") } catch (e: Exception) { "" }
                        s to r
                    }
                    val s = parseState(pair.first)
                    val r = if (pair.second.isNotEmpty()) parseRaw(pair.second) else RawInfo()
                    if (!connected) { connected = true; addEv("Connected to hub " + s.ver, 0); loadCfg() }
                    fails = 0
                    apply(s, r)
                } catch (e: Exception) {
                    fails++
                    if (fails >= 3 && connected) { connected = false; addEv("Hub not reachable", 2) }
                }
            }
            delay(if (connected) 250L else 1200L)
        }
    }

    private fun apply(s: HubState, r: RawInfo) {
        state = s; raw = r
        val z = FloatArray(4) { val l = s.links[it]; if (l.on && l.warm) l.z else 0f }
        HeatField.raw(cfg, z, s.thr, rawTmp)
        val a = 0.5f
        for (i in heat.indices) heat[i] += a * (rawTmp[i] - heat[i])
        if (r.sp.isNotEmpty() && r.spots.isNotEmpty()) {
            HeatField.ai(cfg, r.spots, r.sp, aiTmp)
            for (i in aiHeat.indices) aiHeat[i] += a * (aiTmp[i] - aiHeat[i])
        } else for (i in aiHeat.indices) aiHeat[i] *= 0.8f
        scoreRing.add(s.score); thrRing.add(s.thr)
        for (l in 0 until 4) { linkZ[l].add(z[l]); rssiRing[l].add(if (s.links[l].on) s.links[l].rssi.toFloat() else -100f) }
        if (s.present && s.pos) {
            val cx = (s.x / cfg.W * N).toInt().coerceIn(0, N - 1); val cy = (s.y / cfg.D * N).toInt().coerceIn(0, N - 1)
            for (dy in -1..1) for (dx in -1..1) {
                val x = cx + dx; val y = cy + dy
                if (x in 0 until N && y in 0 until N) dwell[y * N + x] += if (dx == 0 && dy == 0) 0.25f else 0.1f
            }
        }
        if (s.present) presentSec += 0.25f
        if (s.present != lastPresent) { addEv(if (s.present) "Person in the zone" else "Zone is empty again", 1); if (s.present) { eventsCount++; buzz() } }
        if (s.nearby != lastNearby && s.nearby) addEv("Movement near the area (outside the zone)", 1)
        if (s.calib != lastCalib) addEv(if (s.calib) "Calibration started" else "Calibration finished", 0)
        lastPresent = s.present; lastNearby = s.nearby; lastCalib = s.calib
        heatVer++
        val now = System.currentTimeMillis()
        if (now - lastSave > 20000) { lastSave = now; persist() }
    }

    private fun buzz() {
        if (!vibrate) return
        try {
            val v = if (android.os.Build.VERSION.SDK_INT >= 31) ctx.getSystemService(android.os.VibratorManager::class.java).defaultVibrator
                    else @Suppress("DEPRECATION") ctx.getSystemService(android.os.Vibrator::class.java)
            v.vibrate(android.os.VibrationEffect.createOneShot(70, android.os.VibrationEffect.DEFAULT_AMPLITUDE))
        } catch (_: Exception) {}
    }

    fun persist() {
        val b = ByteArray(N * N) { (dwell[it] / 40f * 255f).toInt().coerceIn(0, 255).toByte() }
        prefs.edit().putString("dwell", Base64.encodeToString(b, Base64.NO_WRAP)).putFloat("presentSec", presentSec).putInt("eventsCount", eventsCount)
            .putInt("day", Calendar.getInstance().get(Calendar.DAY_OF_YEAR)).apply()
    }

    fun clearDwell() { java.util.Arrays.fill(dwell, 0f); presentSec = 0f; eventsCount = 0; persist(); heatVer++ }

    override fun onCleared() { persist(); Net.release(ctx) }

    // ---------------------------------------------------------------- scene payload for the 3D view
    fun sceneJson(): String {
        val o = JSONObject()
        o.put("W", cfg.W.toDouble()); o.put("D", cfg.D.toDouble())
        o.put("x", state.x.toDouble()); o.put("y", state.y.toDouble()); o.put("pos", state.pos)
        o.put("present", state.present); o.put("nearby", state.nearby); o.put("calib", state.calib)
        o.put("score", state.score.toDouble()); o.put("thr", state.thr.toDouble()); o.put("conf", state.conf.toDouble())
        val field = when (heatMode) { HeatMode.AI -> aiHeat; HeatMode.DWELL -> dwell.let { d -> FloatArray(d.size) { (d[it] / 12f).coerceAtMost(1f) } }
            HeatMode.BLEND -> FloatArray(heat.size) { maxOf(heat[it], aiHeat[it]) }; else -> heat }
        val bytes = ByteArray(field.size); HeatField.toBytes(field, bytes)
        o.put("heat", Base64.encodeToString(bytes, Base64.NO_WRAP))
        val nodes = JSONArray()
        for (i in 0 until 4) nodes.put(JSONObject().put("n", NODE_SHORT[i]).put("x", cfg.nx[i].toDouble()).put("y", cfg.ny[i].toDouble()).put("on", state.nodes.getOrNull(i)?.on ?: connected))
        o.put("nodes", nodes)
        val links = JSONArray()
        for (l in 0 until 4) links.put(JSONObject().put("z", state.links[l].z.toDouble()).put("on", state.links[l].on && state.links[l].warm))
        o.put("links", links)
        val sp = JSONArray(); for (v in raw.sp) sp.put(Math.round(v * 1000) / 1000.0)
        val spots = JSONArray(); for (v in raw.spots) spots.put(Math.round(v * 1000) / 1000.0)
        o.put("sp", sp); o.put("spots", spots)
        o.put("layers", JSONObject().put("raw", layerRaw).put("ai", layerAi).put("links", layerLinks).put("trail", layerTrail).put("terrain", terrain))
        return o.toString()
    }

    // ---------------------------------------------------------------- actions
    private fun io(label: String, block: () -> String?) {
        viewModelScope.launch {
            busy = label
            val r = withContext(Dispatchers.IO) { try { block() } catch (e: Exception) { "Failed: " + (e.message ?: e.javaClass.simpleName) } }
            busy = ""
            if (!r.isNullOrEmpty()) toast = r
        }
    }

    fun loadCfg() {
        if (demo) { cfgLoaded = true; return }
        viewModelScope.launch {
            val js = withContext(Dispatchers.IO) { try { client.get("/api/config") } catch (e: Exception) { null } }
            if (js != null) { cfg = parseCfg(js); cfgLoaded = true }
        }
    }

    fun calibrate() = io("Calibrating") { if (demo) "Demo mode" else { client.post("/api/calibrate"); "Calibration started - leave the room for 32 s" } }
    fun cancelCalibrate() = io("") { if (!demo) client.post("/api/calibrate/cancel"); null }
    fun resetBaseline() = io("") { if (!demo) client.post("/api/baseline/reset"); "Baseline cleared - calibrate again" }
    fun setAi(on: Boolean) = io("") { if (!demo) client.post("/api/ai", "{\"on\":$on}"); null }
    fun reboot() = io("") { if (!demo) client.post("/api/reboot"); "Hub is restarting" }
    fun factoryReset() = io("") { if (!demo) client.post("/api/factory"); "Hub reset to defaults, restarting" }

    fun saveTuning(sens: Float, zone: Float, smooth: Float, hold: Int, sigma: Float, led: Int, sBr: Int, sMode: Int, sFlip: Int) {
        val body = JSONObject().put("sens", sens.toDouble()).put("zone", zone.toDouble()).put("smooth", smooth.toDouble()).put("hold", hold)
            .put("sigma", sigma.toDouble()).put("led", led).put("sBr", sBr).put("sMode", sMode).put("sFlip", sFlip).toString()
        io("Saving") { if (demo) { cfg = cfg.copy(sens = sens, zone = zone, smooth = smooth, hold = hold, sigma = sigma); "Saved (demo)" } else { client.post("/api/config", body); "Saved" } }
        viewModelScope.launch { delay(900); loadCfg() }
    }

    fun uploadFirmware(uri: Uri) {
        viewModelScope.launch {
            busy = "Uploading firmware 0%"
            val ok = withContext(Dispatchers.IO) {
                try { client.uploadFirmware(ctx, uri) { p -> busy = "Uploading firmware $p%" } } catch (e: Exception) { false }
            }
            busy = ""
            toast = if (ok) "Firmware sent - the hub restarts now. Reconnect in about 20 s." else "Upload failed"
        }
    }

    fun connectWifi() {
        val ok = Net.connectToHub(ctx, ssid, pass) { up -> if (up) toast = "Connected to the hub Wi-Fi" }
        if (!ok) { Net.bindWifi(ctx); toast = "Connect to the \"" + ssid + "\" Wi-Fi in Android settings" }
    }
}
