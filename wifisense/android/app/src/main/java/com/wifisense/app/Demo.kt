package com.wifisense.app

import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.exp
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.sin
import kotlin.math.sqrt
import kotlin.random.Random

/** Demo data so the app can be tried without a hub: a person walks around, then leaves; a "ghost" disturbance shows in the raw map. */
object Demo {
    private val rnd = Random(7)

    fun step(t: Float, cfg: HubCfg): Pair<HubState, RawInfo> {
        val phase = t % 70f
        val inRoom = phase < 46f
        val outside = phase in 46f..56f
        val px = cfg.W / 2 + 0.75f * cos(t * 0.33f) * (cfg.W / 2.33f)
        val py = cfg.D / 2 + 0.62f * sin(t * 0.27f + 0.8f) * (cfg.D / 2.33f)
        val z = FloatArray(4)
        for (l in 0 until 4) {
            val tx = cfg.nx[LINK_TX[l]]; val ty = cfg.ny[LINK_TX[l]]; val rx = cfg.nx[LINK_RX[l]]; val ry = cfg.ny[LINK_RX[l]]
            val d = hypot(tx - rx, ty - ry)
            var v = 0.25f + 0.2f * abs(rnd.nextFloat())
            if (inRoom) {
                val e = hypot(px - tx, py - ty) + hypot(px - rx, py - ry) - d
                v += 7.5f * exp(-(e / 0.4f) * (e / 0.4f))
            } else if (outside && l == 1) v += 1.8f + 0.6f * sin(t * 2f)
            else v += max(0f, 1.1f * sin(t * 0.5f + l * 1.7f)) * 0.8f         // a fan / pet / door: visible in the raw map only
            z[l] = v
        }
        val sorted = z.sortedDescending()
        val score = sqrt((sorted[0] * sorted[0] + sorted[1] * sorted[1]) / 2f)
        val thr = 3.2f
        val present = inRoom && score > thr
        val links = List(4) { l ->
            LinkInfo(LINK_TX[l], LINK_RX[l], true, true, true, z[l], -48 - l * 6 - rnd.nextInt(3), 38 + rnd.nextInt(3), z[l] * 0.012f, z[l] * 0.4f, 0, 0)
        }
        val st = HubState(
            ver = "demo", present = present, nearby = outside && score > 1.5f, baseline = true, x = px, y = py, pos = present, conf = 0.85f,
            score = score, thr = thr, mode = "ai", aiHave = true, aiOn = true, aiUse = true, pe = if (present) 0.05f else 0.93f,
            ps = if (present) 0.93f else 0.04f, links = links,
            nodes = List(4) { NodeInfo(it, NODE_SHORT[it], true) }
        )
        val feat = FloatArray(116)
        for (l in 0 until 4) {
            val b = l * 29
            for (g in 0 until 13) {
                val s = z[l] * 0.045f * (0.6f + 0.4f * sin(g * 0.7f + t * 1.3f + l))
                feat[b + g] = abs(s) + 0.01f * rnd.nextFloat()
                feat[b + 13 + g] = s * (if ((g + l) % 2 == 0) 1f else -1f)
            }
            feat[b + 26] = z[l] * 0.012f; feat[b + 27] = z[l] * 0.4f; feat[b + 28] = -48f - l * 6
        }
        val m = max(0.3f, 0.15f * minOf(cfg.W, cfg.D))
        val spots = FloatArray(50)
        for (j in 0 until 5) for (i in 0 until 5) { spots[(j * 5 + i) * 2] = m + (cfg.W - 2 * m) * i / 4; spots[(j * 5 + i) * 2 + 1] = m + (cfg.D - 2 * m) * j / 4 }
        val sp = FloatArray(25)
        var tot = 0f
        for (k in 0 until 25) { val dx = spots[2 * k] - px; val dy = spots[2 * k + 1] - py; sp[k] = if (inRoom) exp(-(dx * dx + dy * dy) / (2 * 0.3f * 0.3f)) else 0.004f; tot += sp[k] }
        if (tot > 0) for (k in 0 until 25) sp[k] = sp[k] / tot * (if (inRoom) 0.95f else 0.05f)
        return st to RawInfo(feat, BooleanArray(4) { true }, spots, sp, true)
    }
}
