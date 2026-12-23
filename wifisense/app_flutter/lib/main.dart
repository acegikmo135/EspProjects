import 'package:flutter/cupertino.dart';
import 'package:flutter/services.dart';

import 'control.dart';
import 'hub.dart';
import 'live.dart';
import 'map.dart';
import 'more.dart';
import 'signals.dart';
import 'ui.dart';

void main() {
  WidgetsFlutterBinding.ensureInitialized();
  SystemChrome.setEnabledSystemUIMode(SystemUiMode.edgeToEdge);
  SystemChrome.setSystemUIOverlayStyle(const SystemUiOverlayStyle(statusBarColor: Color(0x00000000), systemNavigationBarColor: Color(0x00000000), statusBarIconBrightness: Brightness.light, systemNavigationBarIconBrightness: Brightness.light));
  runApp(const WiFiSenseApp());
}

class WiFiSenseApp extends StatelessWidget {
  const WiFiSenseApp({super.key});
  @override
  Widget build(BuildContext context) => const CupertinoApp(
        debugShowCheckedModeBanner: false,
        title: 'WiFi Sense',
        theme: CupertinoThemeData(brightness: Brightness.dark, primaryColor: P.blue, scaffoldBackgroundColor: P.bg, textTheme: CupertinoTextThemeData(textStyle: T.body)),
        home: Shell(),
      );
}

class Shell extends StatefulWidget {
  const Shell({super.key});
  @override
  State<Shell> createState() => _ShellState();
}

class _ShellState extends State<Shell> with WidgetsBindingObserver {
  final h = HubController();
  int tab = 0;
  @override
  void initState() { super.initState(); WidgetsBinding.instance.addObserver(this); }
  @override
  void dispose() { WidgetsBinding.instance.removeObserver(this); h.dispose(); super.dispose(); }
  @override
  void didChangeAppLifecycleState(AppLifecycleState s) { if (s == AppLifecycleState.paused) h.persist(); }

  @override
  Widget build(BuildContext context) {
    final pages = <Widget>[LiveScreen(h, active: tab == 0), MapScreen(h, active: tab == 1), SignalsScreen(h), ControlScreen(h), MoreScreen(h)];
    return CupertinoPageScaffold(
      backgroundColor: P.bg,
      child: Stack(children: [
        for (var i = 0; i < pages.length; i++)
          Positioned.fill(child: Offstage(offstage: tab != i, child: TickerMode(enabled: tab == i, child: _Fade(active: tab == i, child: pages[i])))),
        // toast
        Positioned(left: 24, right: 24, top: MediaQuery.paddingOf(context).top + 8, child: ListenableBuilder(listenable: h, builder: (_, __) => _Toast(h.toast))),
        Positioned(left: 0, right: 0, bottom: 0, child: _TabBar(index: tab, onChanged: (i) => setState(() => tab = i))),
      ]),
    );
  }
}

/// Short cross-fade when a tab becomes active (tab switches are frequent: fast and subtle).
class _Fade extends StatefulWidget {
  final bool active;
  final Widget child;
  const _Fade({required this.active, required this.child});
  @override
  State<_Fade> createState() => _FadeState();
}

class _FadeState extends State<_Fade> with SingleTickerProviderStateMixin {
  late final c = AnimationController(vsync: this, duration: const Duration(milliseconds: 180), value: 1);
  @override
  void didUpdateWidget(_Fade o) { super.didUpdateWidget(o); if (widget.active && !o.active) { c.value = reduceMotion(context) ? 1 : 0; c.animateTo(1, curve: const Cubic(.23, 1, .32, 1)); } }
  @override
  void dispose() { c.dispose(); super.dispose(); }
  @override
  Widget build(BuildContext context) => FadeTransition(opacity: c, child: widget.child);
}

class _Toast extends StatelessWidget {
  final String text;
  const _Toast(this.text);
  @override
  Widget build(BuildContext context) => IgnorePointer(
        child: AnimatedSlide(
          offset: text.isEmpty ? const Offset(0, -.6) : Offset.zero, duration: const Duration(milliseconds: 320), curve: const Cubic(.32, .72, 0, 1),
          child: AnimatedOpacity(opacity: text.isEmpty ? 0 : 1, duration: const Duration(milliseconds: 200), curve: Curves.easeOut,
              child: Center(child: Glass(radius: 22, padding: const EdgeInsets.symmetric(horizontal: 18, vertical: 12), child: Text(text, style: T.body.copyWith(fontSize: 14, fontWeight: FontWeight.w500), textAlign: TextAlign.center)))),
        ),
      );
}

class _TabBar extends StatelessWidget {
  final int index;
  final ValueChanged<int> onChanged;
  const _TabBar({required this.index, required this.onChanged});
  static const items = [(CupertinoIcons.cube_fill, 'Live'), (CupertinoIcons.map_fill, 'Map'), (CupertinoIcons.waveform_path_ecg, 'Signals'), (CupertinoIcons.slider_horizontal_3, 'Control'), (CupertinoIcons.antenna_radiowaves_left_right, 'Hub')];
  @override
  Widget build(BuildContext context) {
    final bottom = MediaQuery.paddingOf(context).bottom;
    return Padding(
      padding: EdgeInsets.fromLTRB(16, 0, 16, bottom + 10),
      child: Glass(
        radius: 30, blur: 34, padding: const EdgeInsets.all(6),
        child: LayoutBuilder(builder: (_, bc) {
          final w = bc.maxWidth / items.length;
          return SizedBox(height: 56, child: Stack(children: [
            SpringBuilder(value: index.toDouble(), response: .4, damping: .88, builder: (_, v) => Positioned(left: v * w, width: w, top: 0, bottom: 0, child: DecoratedBox(decoration: ShapeDecoration(color: const Color(0x26FFFFFF), shape: sq(24))))),
            Row(children: [for (var i = 0; i < items.length; i++)
              Expanded(child: GestureDetector(behavior: HitTestBehavior.opaque, onTap: () { if (i != index) { HapticFeedback.selectionClick(); onChanged(i); } },
                child: Column(mainAxisAlignment: MainAxisAlignment.center, children: [
                  Icon(items[i].$1, size: 22, color: i == index ? P.blue : P.label2), const SizedBox(height: 3),
                  Text(items[i].$2, style: T.caption.copyWith(fontSize: 10.5, fontWeight: FontWeight.w600, color: i == index ? P.blue : P.label2)),
                ])))]),
          ]));
        }),
      ),
    );
  }
}
