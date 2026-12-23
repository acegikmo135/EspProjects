package com.wifisense.app

import android.annotation.SuppressLint
import android.webkit.WebView
import android.webkit.WebViewClient
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.*
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.compose.foundation.border
import androidx.compose.foundation.BorderStroke
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

@Composable
fun Field(label: String, value: String, onChange: (String) -> Unit) {
    Column(Modifier.fillMaxWidth().padding(vertical = 4.dp)) {
        Text(label, color = C.dim, fontSize = 11.sp)
        Spacer(Modifier.height(3.dp))
        BasicTextField(value, onChange, singleLine = true, textStyle = TextStyle(color = C.txt, fontSize = 14.sp), cursorBrush = SolidColor(C.cyan),
            modifier = Modifier.fillMaxWidth().clip(SqS).background(C.card2).border(BorderStroke(1.dp, C.line), SqS).padding(horizontal = 12.dp, vertical = 10.dp))
    }
}

// ------------------------------------------------------------------------------------------------ CONTROL
@Composable
fun ControlScreen(vm: HubViewModel) {
    val cfg = vm.cfg
    var sens by remember(cfg) { mutableFloatStateOf(cfg.sens) }
    var zone by remember(cfg) { mutableFloatStateOf(cfg.zone) }
    var smooth by remember(cfg) { mutableFloatStateOf(cfg.smooth) }
    var hold by remember(cfg) { mutableFloatStateOf(cfg.hold.toFloat()) }
    var sigma by remember(cfg) { mutableFloatStateOf(cfg.sigma) }
    var led by remember(cfg) { mutableFloatStateOf(cfg.led.toFloat()) }
    var sBr by remember(cfg) { mutableFloatStateOf(cfg.sBr.toFloat()) }
    var sMode by remember(cfg) { mutableIntStateOf(cfg.sMode) }
    var sFlip by remember(cfg) { mutableIntStateOf(cfg.sFlip) }
    Column(Modifier.fillMaxSize().statusBarsPadding().verticalScroll(rememberScrollState()).padding(14.dp).padding(bottom = 96.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        StatusPill(vm)
        SqCard(Modifier.fillMaxWidth()) {
            H("Calibration")
            Spacer(Modifier.height(6.dp))
            Text("Leave the room, keep the door closed, then start. It learns the quiet signal of an empty room (about 32 s).", color = C.dim, fontSize = 12.sp)
            Spacer(Modifier.height(10.dp))
            if (vm.state.calib) {
                Text("Calibrating... " + vm.state.prog + "%", color = C.amber, fontWeight = FontWeight.Bold)
                Spacer(Modifier.height(8.dp)); SqButton("Cancel", Modifier.fillMaxWidth(), C.red, false) { vm.cancelCalibrate() }
            } else {
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    SqButton("Calibrate", Modifier.weight(1f), C.cyan, icon = Icons.Rounded.Sensors) { vm.calibrate() }
                    SqButton("Reset", Modifier.weight(1f), C.amber, false) { vm.resetBaseline() }
                }
            }
        }
        SqCard(Modifier.fillMaxWidth()) {
            H("AI model")
            Spacer(Modifier.height(4.dp))
            SwitchRow("Use the AI model", if (vm.state.aiHave) "Model loaded on the hub" else "No model on the hub - upload one in the hub page (More tab)", vm.state.aiOn) { vm.setAi(it) }
            Text("AI belief " + (vm.state.ps * 100).toInt() + "% in zone  |  empty " + (vm.state.pe * 100).toInt() + "%  |  outside " + (vm.state.po * 100).toInt() + "%", color = C.dim, fontSize = 12.sp)
        }
        SqCard(Modifier.fillMaxWidth()) {
            H("Detection tuning")
            SqSlider("Sensitivity", sens, 0.4f..2.5f, sens.f2().toString()) { sens = it }
            SqSlider("Zone size (outside it = ignore)", zone, 0.2f..1.2f, zone.f2().toString()) { zone = it }
            SqSlider("Position smoothing", smooth, 0.05f..0.9f, smooth.f2().toString()) { smooth = it }
            SqSlider("Hold time (windows)", hold, 1f..12f, hold.toInt().toString()) { hold = it }
            SqSlider("Link width (sigma, m)", sigma, 0.15f..0.9f, sigma.f2().toString()) { sigma = it }
        }
        SqCard(Modifier.fillMaxWidth()) {
            H("Lights")
            SqSlider("Status LED brightness", led, 0f..255f, led.toInt().toString()) { led = it }
            SqSlider("LED strip brightness", sBr, 0f..255f, sBr.toInt().toString()) { sBr = it }
            Spacer(Modifier.height(4.dp))
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                Chip("Strip: presence", sMode == 0) { sMode = 0 }; Chip("Strip: RSSI", sMode == 1) { sMode = 1 }; Chip("Flip", sFlip == 1, C.amber) { sFlip = 1 - sFlip }
            }
        }
        SqButton("Save to hub", Modifier.fillMaxWidth(), C.green, icon = Icons.Rounded.Check) { vm.saveTuning(sens, zone, smooth, hold.toInt(), sigma, led.toInt(), sBr.toInt(), sMode, sFlip) }
        SqCard(Modifier.fillMaxWidth()) {
            H("Hub")
            Spacer(Modifier.height(8.dp))
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                SqButton("Restart", Modifier.weight(1f), C.amber, false) { vm.reboot() }
                SqButton("Factory reset", Modifier.weight(1f), C.red, false) { vm.factoryReset() }
            }
        }
    }
}

// ------------------------------------------------------------------------------------------------ MORE
@SuppressLint("SetJavaScriptEnabled")
@Composable
fun MoreScreen(vm: HubViewModel) {
    var page by remember { mutableIntStateOf(0) }   // 0 menu, 1 hub web
    val pick = rememberLauncherForActivityResult(ActivityResultContracts.GetContent()) { u -> if (u != null) vm.uploadFirmware(u) }
    if (page == 1) {
        Column(Modifier.fillMaxSize().statusBarsPadding()) {
            Row(Modifier.padding(12.dp), verticalAlignment = Alignment.CenterVertically) {
                SqButton("Back", color = C.cyan, filled = false, icon = Icons.Rounded.ArrowBack) { page = 0 }
                Spacer(Modifier.width(10.dp)); Text("Hub page: recorder, dataset, AI model upload", color = C.dim, fontSize = 12.sp)
            }
            AndroidView(factory = { c -> WebView(c).apply {
                settings.javaScriptEnabled = true; settings.domStorageEnabled = true; setBackgroundColor(0xFF0A0F1C.toInt())
                webViewClient = WebViewClient(); loadUrl("http://" + vm.host + "/")
            } }, modifier = Modifier.fillMaxSize().padding(bottom = 90.dp))
        }
        return
    }
    Column(Modifier.fillMaxSize().statusBarsPadding().verticalScroll(rememberScrollState()).padding(14.dp).padding(bottom = 96.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        StatusPill(vm)
        SqCard(Modifier.fillMaxWidth()) {
            H("Connection")
            Spacer(Modifier.height(6.dp))
            Text(if (vm.demo) "Demo mode (simulated data)" else if (vm.connected) "Connected to hub " + vm.state.ver else "Not connected", color = if (vm.connected) C.green else C.red, fontWeight = FontWeight.Bold)
            Field("Hub address", vm.host) { vm.host = it; vm.saveSettings() }
            Field("Hub Wi-Fi name", vm.ssid) { vm.ssid = it; vm.saveSettings() }
            Field("Hub Wi-Fi password", vm.pass) { vm.pass = it; vm.saveSettings() }
            Spacer(Modifier.height(8.dp))
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                SqButton("Join hub Wi-Fi", Modifier.weight(1f), C.cyan, icon = Icons.Rounded.Wifi) { vm.connectWifi() }
                SqButton(if (vm.demo) "Stop demo" else "Demo", Modifier.weight(1f), C.violet, false) { vm.demo = !vm.demo; vm.connected = vm.demo; if (vm.demo) vm.cfgLoaded = true }
            }
            Spacer(Modifier.height(6.dp))
            Text("The hub Wi-Fi has no internet. Android may offer to stay connected anyway - choose yes. The app talks to the hub even while mobile data is on.", color = C.dim, fontSize = 11.sp)
        }
        SqCard(Modifier.fillMaxWidth()) {
            H("Today")
            Spacer(Modifier.height(8.dp))
            Row(Modifier.fillMaxWidth()) {
                Stat("time present", (vm.presentSec / 60f).f1().toString() + " min", C.txt, Modifier.weight(1f))
                Stat("detections", vm.eventsCount.toString(), C.txt, Modifier.weight(1f))
                Stat("hub memory", if (vm.state.heap > 0) (vm.state.heap / 1024).toString() + " kB" else "-", C.txt, Modifier.weight(1f))
            }
        }
        SqCard(Modifier.fillMaxWidth()) {
            H("Hub tools")
            Spacer(Modifier.height(8.dp))
            SqButton("Open hub page (recorder, AI training data, model upload)", Modifier.fillMaxWidth(), C.cyan, false, icon = Icons.Rounded.Language) { page = 1 }
            Spacer(Modifier.height(8.dp))
            SqButton("Update hub firmware (.bin)", Modifier.fillMaxWidth(), C.amber, false, icon = Icons.Rounded.SystemUpdate) { pick.launch("*/*") }
            Spacer(Modifier.height(4.dp))
            Text("Pick wifisense-hub-s3-...-ota.bin. The hub restarts afterwards.", color = C.dim, fontSize = 11.sp)
        }
        SqCard(Modifier.fillMaxWidth()) {
            H("Phone")
            SwitchRow("Keep screen on", "While the app is open", vm.keepOn) { vm.keepOn = it; vm.saveSettings() }
            SwitchRow("Vibrate on detection", "Short buzz when someone enters the zone", vm.vibrate) { vm.vibrate = it; vm.saveSettings() }
        }
        SqCard(Modifier.fillMaxWidth()) {
            H("Timeline")
            Spacer(Modifier.height(6.dp))
            if (vm.events.isEmpty()) Text("No events yet.", color = C.dim, fontSize = 12.sp)
            val fmt = remember { SimpleDateFormat("HH:mm:ss", Locale.getDefault()) }
            vm.events.take(30).forEach { e ->
                Row(Modifier.padding(vertical = 3.dp), verticalAlignment = Alignment.CenterVertically) {
                    Dot(when (e.kind) { 1 -> C.red; 2 -> C.amber; else -> C.cyan }, 8.dp); Spacer(Modifier.width(8.dp))
                    Text(fmt.format(Date(e.t)), color = C.dim, fontSize = 11.sp); Spacer(Modifier.width(8.dp))
                    Text(e.text, color = C.txt, fontSize = 12.sp)
                }
            }
        }
        Text("WiFi Sense app v1.0.0 - use only in your own space and with the consent of the people in it.", color = C.dim, fontSize = 10.sp)
    }
}
