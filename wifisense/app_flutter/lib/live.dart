
import 'package:flutter/material.dart';
import 'package:webview_flutter/webview_flutter.dart';

import 'common.dart';
import 'hub.dart';
import 'ui.dart';

class LiveScreen extends StatefulWidget {
  final HubController h;
  final bool active;
  const LiveScreen(this.h, {super.key, required this.active});
  @override
  State<LiveScreen> createState() => _LiveScreenState();
}

class _LiveScreenState extends State<LiveScreen> {
  late final WebViewController wc;
  bool ready = false;
  int _last = 0, _tick = 0;

  @override
  void initState() {
    super.initState();
    wc = WebViewController()
      ..setJavaScriptMode(JavaScriptMode.unrestricted)
      ..setBackgroundColor(const Color(0xFF000000))
      ..setNavigationDelegate(NavigationDelegate(onPageFinished: (_) { ready = true; _push(force: true); }))
      ..loadFlutterAsset('assets/scene/scene3d.html');
    widget.h.addListener(_push);
  }

  void _push({bool force = false}) {
    if (!ready || !widget.active) return;
    final now = DateTime.now().millisecondsSinceEpoch;
    if (!force && now - _last < 160) return;
    _last = now;
    wc.runJavaScript('WS.update(${widget.h.sceneJson()})');
    if (widget.h.viewTick != _tick) { _tick = widget.h.viewTick; wc.runJavaScript("WS.view('${widget.h.viewPreset}')"); }
  }

  @override
  void didUpdateWidget(LiveScreen o) {
    super.didUpdateWidget(o);
    if (o.active != widget.active && ready) { wc.runJavaScript('WS.pause(${!widget.active})'); if (widget.active) _push(force: true); }
  }

  @override
  void dispose() { widget.h.removeListener(_push); super.dispose(); }

  @override
  Widget build(BuildContext context) {
    final h = widget.h;
    final top = MediaQuery.paddingOf(context).top;
    return Stack(children: [
      Positioned.fill(child: WebViewWidget(controller: wc)),
      // top: status + material mode
      Positioned(left: 14, right: 14, top: top + 10, child: ActiveBuilder(listenable: h, active: widget.active, builder: (_) => Column(children: [
        StatusCapsule(h),
        const SizedBox(height: 10),
        Seg(items: [for (final m in HeatMode.values) m.label], index: h.mode.index, onChanged: (i) { h.mode = HeatMode.values[i]; h.touch(); }),
      ]))),
      // bottom: layers + view
      Positioned(left: 14, right: 14, bottom: 16, child: ActiveBuilder(listenable: h, active: widget.active, builder: (_) => Glass(
        radius: 26, padding: const EdgeInsets.fromLTRB(12, 12, 12, 12),
        child: Column(mainAxisSize: MainAxisSize.min, children: [
          SingleChildScrollView(scrollDirection: Axis.horizontal, physics: const BouncingScrollPhysics(), child: Row(children: [
            ChipBtn('Heat', h.layerRaw, () { h.layerRaw = !h.layerRaw; h.touch(); }),
            const SizedBox(width: 6), ChipBtn('Terrain', h.terrain, () { h.terrain = !h.terrain; h.touch(); }),
            const SizedBox(width: 6), ChipBtn('Links', h.layerLinks, () { h.layerLinks = !h.layerLinks; h.touch(); }),
            const SizedBox(width: 6), ChipBtn('AI spots', h.layerAi, () { h.layerAi = !h.layerAi; h.touch(); }, color: P.purple),
            const SizedBox(width: 6), ChipBtn('Trail', h.layerTrail, () { h.layerTrail = !h.layerTrail; h.touch(); }, color: P.orange),
          ])),
          const SizedBox(height: 10),
          Seg(items: const ['Iso', 'Top', 'Front', 'Corner', 'Low'], index: const ['iso', 'top', 'front', 'corner', 'low'].indexOf(h.viewPreset),
              onChanged: (i) { h.viewPreset = const ['iso', 'top', 'front', 'corner', 'low'][i]; h.viewTick++; h.touch(); }),
        ]),
      ))),
    ]);
  }
}
