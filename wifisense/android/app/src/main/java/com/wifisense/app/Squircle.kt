package com.wifisense.app

import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Outline
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.Shape
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.LayoutDirection
import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.min
import kotlin.math.pow
import kotlin.math.sign
import kotlin.math.sin

/**
 * Squircle (superellipse) corners instead of plain rounded corners: the curve eases into the straight edge,
 * like iOS app icons. Every card, button, chip, switch, slider and bar in the app uses this shape.
 */
class SquircleShape(private val radius: Dp, private val n: Float = 4.6f) : Shape {
    override fun createOutline(size: Size, layoutDirection: LayoutDirection, density: Density): Outline {
        val r = min(with(density) { radius.toPx() }, min(size.width, size.height) / 2f)
        return Outline.Generic(squirclePath(size.width, size.height, r, n))
    }
}

private fun sp(v: Float, e: Float): Float = sign(v) * abs(v).pow(e)

fun squirclePath(w: Float, h: Float, r: Float, n: Float): Path {
    val p = Path()
    val e = 2f / n
    val steps = 20
    p.moveTo(r, 0f)
    // corners clockwise: top-right, bottom-right, bottom-left, top-left
    val cx = floatArrayOf(w - r, w - r, r, r)
    val cy = floatArrayOf(r, h - r, h - r, r)
    val t0 = floatArrayOf((-PI / 2).toFloat(), 0f, (PI / 2).toFloat(), PI.toFloat())
    for (c in 0 until 4) {
        for (i in 0..steps) {
            val t = t0[c] + (PI / 2).toFloat() * i / steps
            p.lineTo(cx[c] + r * sp(cos(t), e), cy[c] + r * sp(sin(t), e))
        }
    }
    p.close()
    return p
}
