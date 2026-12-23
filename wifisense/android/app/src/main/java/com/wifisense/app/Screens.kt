package com.wifisense.app

import android.annotation.SuppressLint
import android.graphics.Bitmap
import android.webkit.WebView
import android.webkit.WebViewClient
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.FilterQuality
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.coerceIn
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import kotlin.math.max
import kotlin.math.min

// ------------------------------------------------------------------------------------------------ status helpers
fun statusOf(vm: HubViewModel): Triple<String, Color, String> {
    val s = vm.state
    return when {
        !vm.connected -> Triple("NOT CONNECTED", C.red, "Join the hub Wi-Fi, or try the demo")
        s.calib -> Triple("CALIBRATING", C.amber, "Keep the room empty - learning the quiet baseline")
        s.warming -> Triple("WARMING UP", C.amber, "Collecting the first seconds of data")
        !s.baseline -> Triple("NO BASELINE", C.amber, "Calibrate with an empty room")
        s.present -> Triple("PRESENT", C.red, if (s.pos) "Position " + cm(s.x) + " , " + cm(s.y) else "Someone is in the zone")
        s.nearby -> Triple("MOVEMENT NEARBY", C.amber, "Activity outside the zone")
        else -> Triple("EMPTY", C.green, "Nothing in the zone")
    }
}

@Composable
fun StatusPill(vm: HubViewModel, modifier: Modifier = Modifier) {
    val (t, c, sub) = statusOf(vm)
    SqCard(modifier, SqL, C.card.copy(alpha = .86f), 12.dp) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Dot(c, 14.dp); Spacer(Modifier.width(10.dp))
            Column(Modifier.weight(1f)) { Text(t, color = c, fontWeight = FontWeight.Bold, fontSize = 15.sp); Text(sub, color = C.dim, fontSize = 11.sp, maxLines = 1) }
            Column(horizontalAlignment = Alignment.End) {
                Text("score " + vm.state.score.f1() + " / " + vm.state.thr.f1(), color = C.txt, fontSize = 12.sp, fontWeight = FontWeight.SemiBold)
                Text(if (vm.state.aiUse) "AI " + (vm.state.ps * 100).toInt() + "%" else "geometry", color = C.cyan, fontSize = 11.sp)
            }
        }
    }
}

// ------------------------------------------------------------------------------------------------ LIVE (3D)
@SuppressLint("SetJavaScriptEnabled")
@Composable
fun LiveScreen(vm: HubViewModel) {
    var web by remember { mutableStateOf<WebView?>(null) }
    var ready by remember { mutableStateOf(false) }
    DisposableEffect(Unit) { onDispose { web?.destroy() } }
    LaunchedEffect(vm.heatVer, ready, vm.layerRaw, vm.layerAi, vm.layerLinks, vm.layerTrail, vm.terrain, vm.heatMode) {
        if (ready && vm.heatVer % 2 == 0 || ready && vm.heatVer < 2) web?.evaluateJavascript("WS.update(" + vm.sceneJson() + ")", null)
    }
    LaunchedEffect(vm.viewTick) { if (ready && vm.viewTick > 0) web?.evaluateJavascript("WS.view('" + vm.viewPreset + "')", null) }
    Box(Modifier.fillMaxSize()) {
        AndroidView(factory = { c ->
            WebView(c).apply {
                setBackgroundColor(0xFF0A0F1C.toInt())
                settings.javaScriptEnabled = true; settings.allowFileAccess = true; settings.domStorageEnabled = true
                isVerticalScrollBarEnabled = false; isHorizontalScrollBarEnabled = false; overScrollMode = android.view.View.OVER_SCROLL_NEVER
                webViewClient = object : WebViewClient() { override fun onPageFinished(v: WebView?, url: String?) { ready = true } }
                loadUrl("file:///android_asset/scene3d.html"); web = this
            }
        }, modifier = Modifier.fillMaxSize())
        Column(Modifier.fillMaxSize().statusBarsPadding().padding(12.dp)) {
            StatusPill(vm)
            Spacer(Modifier.height(8.dp))
            Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                HeatMode.values().forEach { m -> Chip(m.label, vm.heatMode == m, C.amber) { vm.heatMode = m } }
            }
            Spacer(Modifier.weight(1f))
            Row(Modifier.horizontalScroll(rememberScrollState()).padding(bottom = 4.dp), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                Chip("Raw heat", vm.layerRaw) { vm.layerRaw = !vm.layerRaw }
                Chip("Terrain", vm.terrain) { vm.terrain = !vm.terrain }
                Chip("Links", vm.layerLinks) { vm.layerLinks = !vm.layerLinks }
                Chip("AI spots", vm.layerAi, C.violet) { vm.layerAi = !vm.layerAi }
                Chip("Trail", vm.layerTrail, C.amber) { vm.layerTrail = !vm.layerTrail }
            }
            Row(Modifier.horizontalScroll(rememberScrollState()).padding(bottom = 84.dp), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                listOf("iso" to "Isometric", "top" to "Top", "front" to "Front", "corner" to "Corner", "low" to "Low").forEach { (k, n) ->
                    Chip(n, vm.viewPreset == k, C.green) { vm.viewPreset = k; vm.viewTick++ }
                }
            }
        }
    }
}

// ------------------------------------------------------------------------------------------------ MAP (2D raw heat)
@Composable
fun MapScreen(vm: HubViewModel) {
    val N = HeatField.N
    val bmp = remember { Bitmap.createBitmap(N, N, Bitmap.Config.ARGB_8888) }
    val px = remember { IntArray(N * N) }
    var ver by remember { mutableIntStateOf(0) }
    LaunchedEffect(vm.heatVer, vm.heatMode) {
        val field = when (vm.heatMode) { HeatMode.AI -> vm.aiHeat; HeatMode.DWELL -> FloatArray(N * N) { (vm.dwell[it] / 12f).coerceAtMost(1f) }
            HeatMode.BLEND -> FloatArray(N * N) { max(vm.heat[it], vm.aiHeat[it]) }; else -> vm.heat }
        HeatField.toArgb(field, px); bmp.setPixels(px, 0, N, 0, 0, N, N); ver++
    }
    Column(Modifier.fillMaxSize().statusBarsPadding().verticalScroll(rememberScrollState()).padding(14.dp).padding(bottom = 96.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        StatusPill(vm)
        Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            HeatMode.values().forEach { m -> Chip(m.label, vm.heatMode == m, C.amber) { vm.heatMode = m } }
        }
        val cfg = vm.cfg
        SqCard(Modifier.fillMaxWidth(), SqXL, pad = 10.dp) {
            Box(Modifier.fillMaxWidth().aspectRatio(cfg.W / cfg.D).clip(SquircleShape(26.dp))) {
                Canvas(Modifier.fillMaxSize()) {
                    ver.let { }
                    drawImage(bmp.asImageBitmap(), dstOffset = IntOffset.Zero, dstSize = IntSize(size.width.toInt(), size.height.toInt()), filterQuality = FilterQuality.High)
                    val sx = size.width / cfg.W; val sy = size.height / cfg.D
                    // grid
                    for (i in 1 until 5) { val gx = size.width * i / 5f; val gy = size.height * i / 5f
                        drawLine(Color.White.copy(alpha = .06f), Offset(gx, 0f), Offset(gx, size.height), 1f); drawLine(Color.White.copy(alpha = .06f), Offset(0f, gy), Offset(size.width, gy), 1f) }
                    // links
                    for (l in 0 until 4) {
                        val a = LINK_TX[l]; val b = LINK_RX[l]; val lk = vm.state.links[l]
                        val t = (lk.z / max(.5f, vm.state.thr)).coerceIn(0f, 1f)
                        drawLine(if (lk.on) Color(HeatField.colorAt(t)).copy(alpha = .25f + .6f * t) else Color.Gray.copy(alpha = .2f), Offset(cfg.nx[a] * sx, cfg.ny[a] * sy), Offset(cfg.nx[b] * sx, cfg.ny[b] * sy), 2.5f)
                    }
                    // AI spots
                    val sp = vm.raw.spots
                    for (k in 0 until sp.size / 2) {
                        val pr = vm.raw.sp.getOrElse(k) { 0f }
                        drawCircle(Color.White.copy(alpha = .18f + pr * .7f), 2.5f + pr * 10f, Offset(sp[2 * k] * sx, sp[2 * k + 1] * sy))
                    }
                    // nodes
                    for (i in 0 until 4) {
                        val c = Offset(cfg.nx[i] * sx, cfg.ny[i] * sy)
                        drawCircle(Color(0xFF0A0F1C), 14f, c); drawCircle(C.cyan, 14f, c, style = Stroke(3f))
                    }
                    // person
                    if (vm.state.present && vm.state.pos) {
                        val c = Offset(vm.state.x * sx, vm.state.y * sy)
                        drawCircle(C.red.copy(alpha = .25f), 34f, c); drawCircle(Color.White, 13f, c); drawCircle(C.red, 9f, c)
                    }
                }
                // node labels
                BoxWithConstraints(Modifier.fillMaxSize()) {
                    for (i in 0 until 4) {
                        val ox = (maxWidth * (cfg.nx[i] / cfg.W)); val oy = (maxHeight * (cfg.ny[i] / cfg.D))
                        Text(NODE_SHORT[i], color = C.txt, fontSize = 10.sp, fontWeight = FontWeight.Bold,
                            modifier = Modifier.offset(x = (ox - 12.dp).coerceIn(2.dp, maxWidth - 30.dp), y = (oy + 14.dp).coerceIn(2.dp, maxHeight - 16.dp)))
                    }
                }
            }
            Spacer(Modifier.height(10.dp))
            // legend
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text("quiet", color = C.dim, fontSize = 11.sp)
                Spacer(Modifier.width(8.dp))
                Canvas(Modifier.weight(1f).height(10.dp).clip(SquircleShape(5.dp))) {
                    for (i in 0 until 64) drawRect(Color(HeatField.colorAt(i / 63f)), Offset(size.width * i / 64f, 0f), Size(size.width / 64f + 1f, size.height))
                }
                Spacer(Modifier.width(8.dp))
                Text("trigger", color = C.dim, fontSize = 11.sp)
            }
        }
        SqCard(Modifier.fillMaxWidth()) {
            H("What am I looking at?")
            Spacer(Modifier.height(6.dp))
            val txt = when (vm.heatMode) {
                HeatMode.RAW -> "Raw disturbance of every link, spread over its sensing ellipse. It is shown all the time - also when nobody is detected - so you can see fans, doors, pets or a slow drift. Red = the level at which the hub triggers."
                HeatMode.AI -> "What the trained AI model believes: a soft blob around each learned spot, brighter for higher probability. Needs a model on the hub."
                HeatMode.BLEND -> "Raw field and AI belief combined (the stronger of the two at every point)."
                HeatMode.DWELL -> "Where people stayed since you last cleared it (kept on this phone). Handy to see habits and dead corners."
            }
            Text(txt, color = C.txt, fontSize = 13.sp)
            if (vm.heatMode == HeatMode.DWELL) { Spacer(Modifier.height(8.dp)); SqButton("Clear dwell map", color = C.amber, filled = false) { vm.clearDwell() } }
        }
    }
}

// ------------------------------------------------------------------------------------------------ SIGNALS
@Composable
fun SignalsScreen(vm: HubViewModel) {
    Column(Modifier.fillMaxSize().statusBarsPadding().verticalScroll(rememberScrollState()).padding(14.dp).padding(bottom = 96.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        StatusPill(vm)
        SqCard(Modifier.fillMaxWidth()) {
            H("Detection score")
            Spacer(Modifier.height(6.dp))
            Spark(vm.scoreRing, C.cyan, Modifier.fillMaxWidth().height(80.dp), lo = 0f, ref = vm.state.thr)
            Text("Yellow line = trigger level (" + vm.state.thr.f1() + "). Score above it for a moment = presence.", color = C.dim, fontSize = 11.sp)
        }
        for (l in 0 until 4) {
            val lk = vm.state.links[l]
            val col = when { !lk.on -> C.red; lk.z / max(.5f, vm.state.thr) > .8f -> C.red; lk.z / max(.5f, vm.state.thr) > .4f -> C.amber; else -> C.green }
            SqCard(Modifier.fillMaxWidth()) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Dot(col); Spacer(Modifier.width(8.dp))
                    Text(linkName(l), color = C.txt, fontWeight = FontWeight.Bold, fontSize = 15.sp, modifier = Modifier.weight(1f))
                    Text(if (!lk.on) "offline" else if (lk.warm) "z " + lk.z.f1() else "warming", color = col, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                }
                Spacer(Modifier.height(8.dp))
                Row(Modifier.fillMaxWidth()) {
                    Stat("RSSI dBm", if (lk.on) lk.rssi.toString() else "-", C.txt, Modifier.weight(1f))
                    Stat("packets/s", lk.pps.toString(), C.txt, Modifier.weight(1f))
                    Stat("CSI activity", lk.ca.f2().toString(), C.txt, Modifier.weight(1f))
                    Stat("RSSI activity", lk.ra.f1().toString(), C.txt, Modifier.weight(1f))
                }
                Spacer(Modifier.height(8.dp))
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Column(Modifier.weight(1f)) { Text("disturbance z", color = C.dim, fontSize = 10.sp); Spark(vm.linkZ[l], col, Modifier.fillMaxWidth().height(46.dp), lo = 0f, ref = vm.state.thr) }
                    Column(Modifier.weight(1f)) { Text("signal strength", color = C.dim, fontSize = 10.sp); Spark(vm.rssiRing[l], C.violet, Modifier.fillMaxWidth().height(46.dp), lo = -90f, hi = -30f) }
                }
                if (vm.raw.valid[l]) {
                    Spacer(Modifier.height(8.dp))
                    Text("CSI sub-carrier groups (deviation)", color = C.dim, fontSize = 10.sp)
                    Canvas(Modifier.fillMaxWidth().height(52.dp)) {
                        val bw = size.width / 13f
                        for (g in 0 until 13) {
                            val v = (vm.raw.feat[l * 29 + g] / .12f).coerceIn(0f, 1f)
                            val h = max(3f, v * size.height)
                            drawRoundRect(Color(HeatField.colorAt(v)), Offset(g * bw + 2f, size.height - h), Size(bw - 4f, h), androidx.compose.ui.geometry.CornerRadius(7f, 7f))
                        }
                    }
                }
            }
        }
    }
}
