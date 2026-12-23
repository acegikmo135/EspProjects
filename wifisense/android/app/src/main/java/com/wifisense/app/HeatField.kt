package com.wifisense.app

import kotlin.math.exp
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.pow
import kotlin.math.sqrt

/**
 * Raw heat map: every link's disturbance (z) is spread over its sensing ellipse (points whose path via TX and RX is only a little
 * longer than the straight link). Where several links disturb the same area the value adds up (root-sum-square), exactly like the hub's
 * detection score. 1.0 = the hub's trigger level. It is drawn ALWAYS, also when nobody is detected - you see noise, fans, doors, pets.
 */
object HeatField {
    const val N = 40

    private val stops = arrayOf(
        floatArrayOf(0.00f, 10f, 16f, 40f), floatArrayOf(0.15f, 22f, 58f, 150f), floatArrayOf(0.35f, 0f, 185f, 225f),
        floatArrayOf(0.52f, 70f, 225f, 125f), floatArrayOf(0.70f, 250f, 228f, 60f), floatArrayOf(0.86f, 255f, 138f, 30f),
        floatArrayOf(1.00f, 255f, 52f, 70f)
    )

    fun colorAt(v: Float): Int {
        val x = v.coerceIn(0f, 1f)
        var i = 0
        while (i < stops.size - 2 && x > stops[i + 1][0]) i++
        val a = stops[i]; val b = stops[i + 1]
        val t = ((x - a[0]) / (b[0] - a[0])).coerceIn(0f, 1f)
        val r = (a[1] + (b[1] - a[1]) * t).toInt(); val g = (a[2] + (b[2] - a[2]) * t).toInt(); val bl = (a[3] + (b[3] - a[3]) * t).toInt()
        return (0xFF shl 24) or (r shl 16) or (g shl 8) or bl
    }

    val LUT = IntArray(256) { colorAt(it / 255f) }

    /** z = per-link disturbance (0 when the link is offline), thr = the hub's detection threshold. */
    fun raw(cfg: HubCfg, z: FloatArray, thr: Float, out: FloatArray) {
        val sig = max(0.15f, cfg.sigma)
        val t = max(0.5f, thr)
        val d = FloatArray(4) { hypot(cfg.nx[LINK_TX[it]] - cfg.nx[LINK_RX[it]], cfg.ny[LINK_TX[it]] - cfg.ny[LINK_RX[it]]) }
        for (j in 0 until N) {
            val py = (j + 0.5f) / N * cfg.D
            for (i in 0 until N) {
                val px = (i + 0.5f) / N * cfg.W
                var s = 0f
                for (l in 0 until 4) {
                    val zn = z[l] / t
                    if (zn < 0.02f) continue
                    val e = hypot(px - cfg.nx[LINK_TX[l]], py - cfg.ny[LINK_TX[l]]) + hypot(px - cfg.nx[LINK_RX[l]], py - cfg.ny[LINK_RX[l]]) - d[l]
                    val k = exp(-(e / sig) * (e / sig))
                    s += (zn * k) * (zn * k)
                }
                out[j * N + i] = sqrt(s)
            }
        }
    }

    /** AI belief: the model's spot probabilities drawn as soft blobs around the learned spots (even below the detection level). */
    fun ai(cfg: HubCfg, spots: FloatArray, sp: FloatArray, out: FloatArray) {
        java.util.Arrays.fill(out, 0f)
        val n = min(spots.size / 2, sp.size)
        if (n == 0) return
        var md = 9f
        for (a in 0 until n) for (b in a + 1 until n) md = min(md, hypot(spots[2 * a] - spots[2 * b], spots[2 * a + 1] - spots[2 * b + 1]))
        val r = max(0.2f, 0.55f * md)
        val inv = 1f / (2 * r * r)
        for (j in 0 until N) {
            val py = (j + 0.5f) / N * cfg.D
            for (i in 0 until N) {
                val px = (i + 0.5f) / N * cfg.W
                var s = 0f
                for (k in 0 until n) { val dx = px - spots[2 * k]; val dy = py - spots[2 * k + 1]; s += sp[k] * exp(-(dx * dx + dy * dy) * inv) }
                out[j * N + i] = min(1f, s * 1.15f)
            }
        }
    }

    fun shade(v: Float): Float = v.coerceIn(0f, 1.2f).let { (it.coerceAtMost(1f)).pow(0.85f) }

    fun toArgb(field: FloatArray, out: IntArray) { for (i in field.indices) out[i] = LUT[(shade(field[i]) * 255f).toInt().coerceIn(0, 255)] }
    fun toBytes(field: FloatArray, out: ByteArray) { for (i in field.indices) out[i] = (shade(field[i]) * 255f).toInt().coerceIn(0, 255).toByte() }
}
