package com.wifisense.app

import android.graphics.Color as AColor
import android.os.Bundle
import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.activity.SystemBarStyle
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.viewModels
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.*
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.delay

class MainActivity : ComponentActivity() {
    private val vm: HubViewModel by viewModels()
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge(SystemBarStyle.dark(AColor.TRANSPARENT), SystemBarStyle.dark(AColor.TRANSPARENT))
        setContent { App(vm) }
    }
    override fun onResume() {
        super.onResume()
        if (vm.keepOn) window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
    }
    override fun onPause() { super.onPause(); vm.persist() }
}

@Composable
fun App(vm: HubViewModel) {
    var tab by remember { mutableIntStateOf(0) }
    val activity = androidx.compose.ui.platform.LocalContext.current as ComponentActivity
    LaunchedEffect(vm.keepOn) {
        if (vm.keepOn) activity.window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON) else activity.window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
    }
    LaunchedEffect(vm.toast) { if (vm.toast.isNotEmpty()) { delay(3500); vm.toast = "" } }
    Box(Modifier.fillMaxSize().background(C.bg)) {
        when (tab) {
            0 -> LiveScreen(vm)
            1 -> MapScreen(vm)
            2 -> SignalsScreen(vm)
            3 -> ControlScreen(vm)
            else -> MoreScreen(vm)
        }
        if (vm.busy.isNotEmpty() || vm.toast.isNotEmpty()) {
            Box(Modifier.align(Alignment.TopCenter).statusBarsPadding().padding(top = 70.dp, start = 20.dp, end = 20.dp).clip(SqM).background(C.card2).border(BorderStroke(1.dp, C.cyan), SqM).padding(horizontal = 16.dp, vertical = 10.dp)) {
                Text(vm.busy.ifEmpty { vm.toast }, color = C.txt, fontSize = 13.sp, fontWeight = FontWeight.Medium)
            }
        }
        NavBar(tab, { tab = it }, Modifier.align(Alignment.BottomCenter))
    }
}

@Composable
fun NavBar(sel: Int, onSel: (Int) -> Unit, modifier: Modifier) {
    val items = listOf<Pair<String, ImageVector>>("Live" to Icons.Rounded.ViewInAr, "Map" to Icons.Rounded.Map, "Signals" to Icons.Rounded.ShowChart, "Control" to Icons.Rounded.Tune, "More" to Icons.Rounded.Apps)
    Row(
        modifier.navigationBarsPadding().padding(12.dp).clip(SqL).background(Color(0xE6131B30)).border(BorderStroke(1.dp, C.line), SqL).padding(6.dp),
        horizontalArrangement = Arrangement.spacedBy(4.dp)
    ) {
        items.forEachIndexed { i, (n, ic) ->
            val on = i == sel
            Column(
                Modifier.weight(1f).clip(SqM).background(if (on) C.cyan.copy(alpha = .18f) else Color.Transparent).clickable { onSel(i) }.padding(vertical = 8.dp),
                horizontalAlignment = Alignment.CenterHorizontally
            ) {
                Icon(ic, n, tint = if (on) C.cyan else C.dim, modifier = Modifier.size(22.dp))
                Text(n, color = if (on) C.cyan else C.dim, fontSize = 10.sp, fontWeight = FontWeight.SemiBold)
            }
        }
    }
}
