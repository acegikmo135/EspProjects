import 'package:flutter/material.dart';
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
  runApp(const WiFiSenseApp());
}

class WiFiSenseApp extends StatelessWidget {
  const WiFiSenseApp({super.key});
  @override
  Widget build(BuildContext context) => MaterialApp(
        debugShowCheckedModeBanner: false, title: 'WiFi Sense', theme: buildTheme(), darkTheme: buildTheme(), themeMode: ThemeMode.dark, home: const Shell(),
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
  final visited = <int>{0};
  String _toast = '';

  @override
  void initState() { super.initState(); WidgetsBinding.instance.addObserver(this); h.addListener(_onHub); }
  @override
  void dispose() { WidgetsBinding.instance.removeObserver(this); h.removeListener(_onHub); h.dispose(); super.dispose(); }
  @override
  void didChangeAppLifecycleState(AppLifecycleState s) { if (s == AppLifecycleState.paused) h.persist(); }

  void _onHub() {
    if (h.toast != _toast) {
      _toast = h.toast;
      if (_toast.isNotEmpty && mounted) {
        final m = ScaffoldMessenger.of(context);
        m.hideCurrentSnackBar();
        m.showSnackBar(SnackBar(content: Text(_toast), duration: const Duration(seconds: 3)));
      }
    }
  }

  Widget _page(int i) {
    switch (i) {
      case 0: return LiveScreen(h, active: tab == 0);
      case 1: return MapScreen(h, active: tab == 1);
      case 2: return SignalsScreen(h, active: tab == 2);
      case 3: return ControlScreen(h, active: tab == 3);
      default: return MoreScreen(h, active: tab == 4);
    }
  }

  @override
  Widget build(BuildContext context) => Scaffold(
        body: Stack(children: [
          for (var i = 0; i < 5; i++)
            if (visited.contains(i)) Positioned.fill(child: Offstage(offstage: tab != i, child: TickerMode(enabled: tab == i, child: _page(i)))),
        ]),
        bottomNavigationBar: NavigationBar(
          selectedIndex: tab,
          onDestinationSelected: (i) => setState(() { tab = i; visited.add(i); }),
          destinations: const [
            NavigationDestination(icon: Icon(Icons.view_in_ar_outlined), selectedIcon: Icon(Icons.view_in_ar_rounded), label: 'Live'),
            NavigationDestination(icon: Icon(Icons.map_outlined), selectedIcon: Icon(Icons.map_rounded), label: 'Map'),
            NavigationDestination(icon: Icon(Icons.show_chart_rounded), selectedIcon: Icon(Icons.show_chart_rounded), label: 'Signals'),
            NavigationDestination(icon: Icon(Icons.tune_rounded), selectedIcon: Icon(Icons.tune_rounded), label: 'Control'),
            NavigationDestination(icon: Icon(Icons.router_outlined), selectedIcon: Icon(Icons.router_rounded), label: 'Hub'),
          ],
        ),
      );
}
