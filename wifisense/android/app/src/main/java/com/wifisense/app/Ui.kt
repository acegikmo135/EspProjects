package com.wifisense.app

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.*
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.material3.Icon
import kotlin.math.roundToInt

object C {
    val bg = Color(0xFF0A0F1C); val card = Color(0xFF131B30); val card2 = Color(0xFF1A2440); val line = Color(0xFF263256)
    val txt = Color(0xFFE8EEFF); val dim = Color(0xFF8A97BA); val cyan = Color(0xFF38E8FF); val green = Color(0xFF5CF0A0)
    val red = Color(0xFFFF5C7A); val amber = Color(0xFFFFC857); val violet = Color(0xFF9B7BFF)
}

val SqS = SquircleShape(12.dp)
val SqM = SquircleShape(20.dp)
val SqL = SquircleShape(28.dp)
val SqXL = SquircleShape(36.dp)

@Composable
fun SqCard(modifier: Modifier = Modifier, shape: SquircleShape = SqM, color: Color = C.card, pad: Dp = 14.dp, content: @Composable ColumnScope.() -> Unit) {
    Column(modifier.clip(shape).background(color).border(BorderStroke(1.dp, C.line.copy(alpha = .7f)), shape).padding(pad), content = content)
}

@Composable
fun H(text: String, modifier: Modifier = Modifier) = Text(text.uppercase(), modifier, color = C.dim, fontSize = 11.sp, fontWeight = FontWeight.SemiBold, letterSpacing = 1.2.sp)

@Composable
fun Chip(label: String, on: Boolean, color: Color = C.cyan, onClick: () -> Unit) {
    Box(
        Modifier.clip(SqS).background(if (on) color.copy(alpha = .2f) else C.card2).border(BorderStroke(1.dp, if (on) color else C.line), SqS)
            .clickable(onClick = onClick).padding(horizontal = 12.dp, vertical = 7.dp), contentAlignment = Alignment.Center
    ) { Text(label, color = if (on) color else C.dim, fontSize = 12.sp, fontWeight = FontWeight.SemiBold) }
}

@Composable
fun SqButton(label: String, modifier: Modifier = Modifier, color: Color = C.cyan, filled: Boolean = true, enabled: Boolean = true, icon: ImageVector? = null, onClick: () -> Unit) {
    val bg = if (filled) color else Color.Transparent
    val fg = if (filled) Color(0xFF05101C) else color
    Row(
        modifier.clip(SqM).background(bg.copy(alpha = if (enabled) 1f else .35f)).border(BorderStroke(1.dp, color.copy(alpha = if (enabled) 1f else .3f)), SqM)
            .clickable(enabled = enabled, onClick = onClick).padding(horizontal = 16.dp, vertical = 12.dp),
        horizontalArrangement = Arrangement.Center, verticalAlignment = Alignment.CenterVertically
    ) {
        if (icon != null) { Icon(icon, null, tint = fg, modifier = Modifier.size(18.dp)); Spacer(Modifier.width(8.dp)) }
        Text(label, color = fg, fontWeight = FontWeight.Bold, fontSize = 14.sp, textAlign = TextAlign.Center)
    }
}

@Composable
fun SqSwitch(on: Boolean, onChange: (Boolean) -> Unit) {
    val sh = SquircleShape(11.dp)
    Box(Modifier.size(50.dp, 28.dp).clip(sh).background(if (on) C.cyan.copy(alpha = .3f) else C.card2).border(BorderStroke(1.dp, if (on) C.cyan else C.line), sh).clickable { onChange(!on) }) {
        Box(Modifier.padding(3.dp).offset(x = if (on) 22.dp else 0.dp).size(22.dp).clip(SquircleShape(8.dp)).background(if (on) C.cyan else C.dim))
    }
}

@Composable
fun SwitchRow(title: String, sub: String = "", on: Boolean, onChange: (Boolean) -> Unit) {
    Row(Modifier.fillMaxWidth().padding(vertical = 4.dp), verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.weight(1f)) { Text(title, color = C.txt, fontSize = 14.sp, fontWeight = FontWeight.Medium); if (sub.isNotEmpty()) Text(sub, color = C.dim, fontSize = 11.sp) }
        SqSwitch(on, onChange)
    }
}

@Composable
fun SqSlider(label: String, value: Float, range: ClosedFloatingPointRange<Float>, valueText: String, onChange: (Float) -> Unit) {
    var w by remember { mutableIntStateOf(1) }
    Column(Modifier.fillMaxWidth().padding(vertical = 6.dp)) {
        Row { Text(label, color = C.txt, fontSize = 13.sp, modifier = Modifier.weight(1f)); Text(valueText, color = C.cyan, fontSize = 13.sp, fontWeight = FontWeight.Bold) }
        Spacer(Modifier.height(6.dp))
        val frac = ((value - range.start) / (range.endInclusive - range.start)).coerceIn(0f, 1f)
        val sh = SquircleShape(8.dp)
        Box(
            Modifier.fillMaxWidth().height(30.dp).onSizeChanged { w = it.width }.pointerInput(range) {
                detectTapGestures { o -> onChange(range.start + (o.x / w).coerceIn(0f, 1f) * (range.endInclusive - range.start)) }
            }.pointerInput(range) {
                detectDragGestures { ch, _ -> ch.consume(); onChange(range.start + (ch.position.x / w).coerceIn(0f, 1f) * (range.endInclusive - range.start)) }
            }, contentAlignment = Alignment.CenterStart
        ) {
            Box(Modifier.fillMaxWidth().height(12.dp).clip(sh).background(C.card2).border(BorderStroke(1.dp, C.line), sh))
            Box(Modifier.fillMaxWidth(frac.coerceAtLeast(.02f)).height(12.dp).clip(sh).background(Brush.horizontalGradient(listOf(C.violet, C.cyan))))
            val tw = 26.dp
            Box(Modifier.offset(x = with(androidx.compose.ui.platform.LocalDensity.current) { (frac * (w - tw.toPx())).toDp() }).size(tw).clip(SquircleShape(10.dp)).background(Color.White).border(BorderStroke(2.dp, C.cyan), SquircleShape(10.dp)))
        }
    }
}

@Composable
fun Stat(label: String, value: String, color: Color = C.txt, modifier: Modifier = Modifier) {
    Column(modifier) { Text(value, color = color, fontSize = 20.sp, fontWeight = FontWeight.Bold); Text(label, color = C.dim, fontSize = 11.sp) }
}

@Composable
fun Dot(color: Color, size: Dp = 9.dp) = Box(Modifier.size(size).clip(SquircleShape(size / 2.6f)).background(color))

@Composable
fun Spark(r: Ring, color: Color, modifier: Modifier = Modifier, lo: Float? = null, hi: Float? = null, ref: Float? = null) {
    Canvas(modifier) {
        if (r.count < 2) return@Canvas
        var mn = lo ?: Float.MAX_VALUE; var mx = hi ?: -Float.MAX_VALUE
        if (lo == null || hi == null) for (i in 0 until r.count) { val v = r.get(i); if (lo == null) mn = minOf(mn, v); if (hi == null) mx = maxOf(mx, v) }
        if (hi == null) mx = maxOf(mx, (ref ?: 0f) * 1.2f, mn + 1f)
        val span = (mx - mn).coerceAtLeast(1e-3f)
        val p = Path(); val f = Path()
        for (i in 0 until r.count) {
            val x = size.width * i / (r.n - 1).toFloat() + size.width * (r.n - r.count) / (r.n - 1).toFloat()
            val y = size.height - (r.get(i) - mn) / span * size.height
            if (i == 0) { p.moveTo(x, y); f.moveTo(x, size.height); f.lineTo(x, y) } else { p.lineTo(x, y); f.lineTo(x, y) }
        }
        f.lineTo(size.width, size.height); f.close()
        drawPath(f, Brush.verticalGradient(listOf(color.copy(alpha = .28f), Color.Transparent)))
        drawPath(p, color, style = Stroke(2.2f))
        if (ref != null) { val y = size.height - (ref - mn) / span * size.height; drawLine(C.amber.copy(alpha = .7f), Offset(0f, y), Offset(size.width, y), 1.5f) }
    }
}

fun Float.f1() = (this * 10).roundToInt() / 10f
fun Float.f2() = (this * 100).roundToInt() / 100f
fun cm(m: Float) = (m * 100).roundToInt().toString() + " cm"
