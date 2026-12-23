package com.wifisense.app

import org.json.JSONArray
import org.json.JSONObject

data class LinkInfo(
    val a: Int = 0, val b: Int = 0, val on: Boolean = false, val warm: Boolean = false, val csi: Boolean = false,
    val z: Float = 0f, val rssi: Int = 0, val pps: Int = 0, val ca: Float = 0f, val ra: Float = 0f, val why: Int = 1, val q: Int = 3
)

data class NodeInfo(val id: Int, val name: String, val on: Boolean)

data class HubState(
    val ver: String = "", val present: Boolean = false, val nearby: Boolean = false, val calib: Boolean = false,
    val warming: Boolean = false, val prog: Int = 0, val baseline: Boolean = false,
    val x: Float = 0f, val y: Float = 0f, val pos: Boolean = false, val conf: Float = 0f,
    val score: Float = 0f, val thr: Float = 3f, val mode: String = "model",
    val aiHave: Boolean = false, val aiOn: Boolean = false, val aiUse: Boolean = false,
    val pe: Float = 1f, val po: Float = 0f, val ps: Float = 0f,
    val learnOn: Boolean = false, val recOn: Boolean = false, val recRows: Int = 0,
    val links: List<LinkInfo> = List(4) { LinkInfo() }, val nodes: List<NodeInfo> = emptyList(), val heap: Int = 0
)

class RawInfo(
    val feat: FloatArray = FloatArray(116), val valid: BooleanArray = BooleanArray(4),
    val spots: FloatArray = FloatArray(0), val sp: FloatArray = FloatArray(0), val ai: Boolean = false
)

data class HubCfg(
    val W: Float = 2.33f, val D: Float = 2.33f, val sigma: Float = 0.4f, val sens: Float = 1f, val zone: Float = 0.6f,
    val smooth: Float = 0.35f, val hold: Int = 3, val led: Int = 40, val sBr: Int = 25, val sMode: Int = 0,
    val sFlip: Int = 0, val sPin: Int = 4,
    val nx: FloatArray = floatArrayOf(0f, 2.33f, 2.33f, 0f), val ny: FloatArray = floatArrayOf(2.33f, 2.33f, 0f, 0f)
)

val NODE_SHORT = arrayOf("TX1", "TX2", "RX", "HUB")
val LINK_TX = intArrayOf(0, 1, 0, 1)
val LINK_RX = intArrayOf(2, 3, 3, 2)
fun linkName(i: Int) = NODE_SHORT[LINK_TX[i]] + " \u2192 " + NODE_SHORT[LINK_RX[i]]

private fun JSONObject.f(k: String, d: Float = 0f): Float = if (has(k) && !isNull(k)) optDouble(k, d.toDouble()).toFloat() else d

fun parseState(js: String): HubState {
    val o = JSONObject(js)
    val ls = o.optJSONArray("links") ?: JSONArray()
    val links = List(4) { i ->
        if (i < ls.length()) ls.getJSONObject(i).let { l ->
            LinkInfo(l.optInt("a"), l.optInt("b"), l.optBoolean("on"), l.optBoolean("warm"), l.optBoolean("csi"), l.f("z"),
                l.optInt("rssi"), l.optInt("pps"), l.f("ca"), l.f("ra"), l.optInt("why"), l.optInt("q"))
        } else LinkInfo()
    }
    val ns = o.optJSONArray("nodes") ?: JSONArray()
    val nodes = (0 until ns.length()).map { ns.getJSONObject(it).let { n -> NodeInfo(n.optInt("id"), n.optString("name"), n.optBoolean("on")) } }
    val ai = o.optJSONObject("ai")
    val rec = o.optJSONObject("rec")
    val learn = o.optJSONObject("learn")
    return HubState(
        ver = o.optString("ver"), present = o.optBoolean("present"), nearby = o.optBoolean("nearby"), calib = o.optBoolean("calib"),
        warming = o.optBoolean("warming"), prog = o.optInt("prog"), baseline = o.optBoolean("baseline"),
        x = o.f("x"), y = o.f("y"), pos = o.optBoolean("pos"), conf = o.f("conf"), score = o.f("score"), thr = o.f("thr", 3f),
        mode = o.optString("mode", "model"),
        aiHave = ai?.optBoolean("have") ?: false, aiOn = ai?.optBoolean("on") ?: false, aiUse = ai?.optBoolean("use") ?: false,
        pe = ai?.f("pe", 1f) ?: 1f, po = ai?.f("po") ?: 0f, ps = ai?.f("ps") ?: 0f,
        learnOn = learn?.optBoolean("on") ?: false, recOn = rec?.optBoolean("on") ?: false, recRows = rec?.optInt("rows") ?: 0,
        links = links, nodes = nodes, heap = o.optInt("heap")
    )
}

fun parseRaw(js: String): RawInfo {
    val o = JSONObject(js)
    val fa = o.optJSONArray("f")
    val feat = FloatArray(116) { if (fa != null && it < fa.length()) fa.optDouble(it).toFloat() else 0f }
    val va = o.optJSONArray("v")
    val valid = BooleanArray(4) { va != null && it < va.length() && va.optInt(it) != 0 }
    val sa = o.optJSONArray("spots")
    val spots = FloatArray(sa?.length() ?: 0) { sa!!.optDouble(it).toFloat() / 100f }
    val pa = o.optJSONArray("sp")
    val sp = FloatArray(pa?.length() ?: 0) { pa!!.optDouble(it).toFloat() / 1000f }
    return RawInfo(feat, valid, spots, sp, o.optInt("ai") != 0)
}

fun parseCfg(js: String): HubCfg {
    val o = JSONObject(js)
    val d = HubCfg()
    val nx = d.nx.copyOf(); val ny = d.ny.copyOf()
    o.optJSONArray("nodes")?.let { a -> for (i in 0 until minOf(4, a.length())) { nx[i] = a.getJSONObject(i).f("x", nx[i]); ny[i] = a.getJSONObject(i).f("y", ny[i]) } }
    return HubCfg(
        W = o.f("W", d.W), D = o.f("D", d.D), sigma = o.f("sigma", d.sigma), sens = o.f("sens", d.sens), zone = o.f("zone", d.zone),
        smooth = o.f("smooth", d.smooth), hold = o.optInt("hold", d.hold), led = o.optInt("led", d.led), sBr = o.optInt("sBr", d.sBr),
        sMode = o.optInt("sMode", d.sMode), sFlip = o.optInt("sFlip", d.sFlip), sPin = o.optInt("sPin", d.sPin), nx = nx, ny = ny
    )
}
