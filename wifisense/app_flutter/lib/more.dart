import 'package:flutter/cupertino.dart';
import 'package:webview_flutter/webview_flutter.dart';

import 'common.dart';
import 'hub.dart';
import 'ui.dart';

String two(int n) => n.toString().padLeft(2, '0');

class MoreScreen extends StatefulWidget {
  final HubController h;
  const MoreScreen(this.h, {super.key});
  @override
  State<MoreScreen> createState() => _MoreScreenState();
}

class _MoreScreenState extends State<MoreScreen> {
  bool web = false;
  WebViewController? wc;

  void _openWeb() {
    wc = WebViewController()..setJavaScriptMode(JavaScriptMode.unrestricted)..setBackgroundColor(const Color(0xFF000000))..loadRequest(Uri.http(widget.h.host, '/'));
    setState(() => web = true);
  }

  @override
  Widget build(BuildContext context) {
    final h = widget.h;
    if (web && wc != null) {
      final top = MediaQuery.paddingOf(context).top;
      return Column(children: [
        Padding(padding: EdgeInsets.fromLTRB(16, top + 8, 16, 8), child: Row(children: [
          Pressable(onTap: () => setState(() => web = false), child: Row(children: [const Icon(CupertinoIcons.chevron_left, size: 18, color: P.blue), const SizedBox(width: 4), Text('Hub', style: T.body.copyWith(color: P.blue))])),
          const Spacer(), Text('Hub page', style: T.headline), const Spacer(), const SizedBox(width: 50),
        ])),
        Expanded(child: Padding(padding: const EdgeInsets.only(bottom: 96), child: WebViewWidget(controller: wc!))),
      ]);
    }
    return ListenableBuilder(listenable: h, builder: (_, __) {
      final fmt = (DateTime d) => '${two(d.hour)}:${two(d.minute)}:${two(d.second)}';
      return AppPage(title: 'Hub', children: [
        StatusCapsule(h),
        const SizedBox(height: 22),
        // connection hero
        DecoratedBox(
          decoration: ShapeDecoration(color: P.grouped, shape: sq(28)),
          child: Padding(padding: const EdgeInsets.all(18), child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
            Row(children: [
              DecoratedBox(decoration: ShapeDecoration(color: (h.connected ? P.green : P.red).withValues(alpha: .18), shape: sq(14)), child: SizedBox(width: 46, height: 46, child: Icon(CupertinoIcons.wifi, color: h.connected ? P.green : P.red, size: 24))),
              const SizedBox(width: 14),
              Expanded(child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
                Text(h.demo ? 'Demo mode' : h.connected ? 'Connected' : 'Not connected', style: T.title),
                Text(h.demo ? 'Simulated data' : h.connected ? 'Hub firmware ${h.state.ver}' : h.auto ? 'Trying to join ${h.ssid}...' : 'Join ${h.ssid} to begin', style: T.sub),
              ])),
            ]),
            const SizedBox(height: 16),
            Btn(h.auto ? 'Auto connect is on' : 'Auto connect', icon: CupertinoIcons.arrow_2_circlepath, color: h.auto ? P.green : P.blue, style: h.auto ? BtnStyle.tinted : BtnStyle.filled, onTap: h.toggleAuto),
            const SizedBox(height: 8),
            Text('Auto connect drops your current Wi-Fi and keeps trying to join "${h.ssid}" until it works, and again if the link is lost. Android shows one approval sheet the first time.', style: T.sub.copyWith(fontSize: 12)),
          ])),
        ),
        const SizedBox(height: 22),
        Group(header: 'Connection', children: [
          RowTile(title: 'Join hub Wi-Fi now', icon: CupertinoIcons.wifi, onTap: h.joinHub),
          _Field('Hub address', h.host, (v) { h.host = v; h.saveSettings(); }),
          _Field('Wi-Fi name', h.ssid, (v) { h.ssid = v; h.saveSettings(); }),
          _Field('Wi-Fi password', h.pass, (v) { h.pass = v; h.saveSettings(); }),
          SwitchRow(title: 'Demo mode', sub: 'Simulated data, no hub needed', icon: CupertinoIcons.play_fill, iconColor: P.purple, value: h.demo, onChanged: h.setDemo),
        ]),
        Group(header: 'Today', children: [
          Cell(child: Row(children: [
            Expanded(child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [Text((h.presentSec / 60).toStringAsFixed(1), style: T.num(26)), Text('minutes present', style: T.caption)])),
            Expanded(child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [Text('${h.eventsCount}', style: T.num(26)), Text('detections', style: T.caption)])),
            Expanded(child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [Text(h.state.heap > 0 ? '${h.state.heap ~/ 1024}' : '-', style: T.num(26)), Text('hub kB free', style: T.caption)])),
          ])),
        ]),
        Group(header: 'Hub tools', footer: 'Pick wifisense-hub-s3-...-ota.bin to update. The hub restarts afterwards.', children: [
          RowTile(title: 'Hub page', sub: 'Recorder, AI dataset, model upload', icon: CupertinoIcons.globe, iconColor: P.teal, onTap: _openWeb),
          RowTile(title: 'Update firmware', sub: h.busy.isNotEmpty ? '${h.busy} ${(h.busyProgress * 100).round()}%' : 'Send an .ota.bin from this phone', icon: CupertinoIcons.arrow_up_circle_fill, iconColor: P.orange, onTap: h.uploadFirmware),
        ]),
        Group(header: 'Phone', children: [
          SwitchRow(title: 'Haptics on detection', sub: 'A tap when someone enters or leaves', icon: CupertinoIcons.waveform, iconColor: P.red, value: h.vibrate, onChanged: (v) { h.vibrate = v; h.saveSettings(); }),
        ]),
        Group(header: 'Timeline', children: [
          if (h.events.isEmpty) Cell(child: Text('Nothing yet.', style: T.sub)),
          for (final e in h.events.take(25)) Cell(pad: const EdgeInsets.fromLTRB(16, 10, 16, 10), child: Row(children: [
            DecoratedBox(decoration: BoxDecoration(color: e.kind == 1 ? P.red : e.kind == 2 ? P.orange : P.teal, shape: BoxShape.circle), child: const SizedBox(width: 8, height: 8)),
            const SizedBox(width: 12), Expanded(child: Text(e.text, style: T.body.copyWith(fontSize: 14))), Text(fmt(e.t), style: T.num(12, c: P.label2, w: FontWeight.w500)),
          ])),
        ]),
        Padding(padding: const EdgeInsets.symmetric(horizontal: 16), child: Text('WiFi Sense 2.0. Use only in your own space and with the consent of the people in it.', style: T.caption.copyWith(color: P.label3))),
      ]);
    });
  }
}

class _Field extends StatefulWidget {
  final String label, value;
  final ValueChanged<String> onChanged;
  const _Field(this.label, this.value, this.onChanged);
  @override
  State<_Field> createState() => _FieldState();
}

class _FieldState extends State<_Field> {
  late final tc = TextEditingController(text: widget.value);
  @override
  void dispose() { tc.dispose(); super.dispose(); }
  @override
  Widget build(BuildContext context) => Cell(pad: const EdgeInsets.fromLTRB(16, 4, 16, 4), child: Row(children: [
        SizedBox(width: 118, child: Text(widget.label, style: T.body)),
        Expanded(child: CupertinoTextField(controller: tc, onChanged: widget.onChanged, textAlign: TextAlign.right, style: T.body.copyWith(color: P.label2), decoration: null, padding: const EdgeInsets.symmetric(vertical: 10), cursorColor: P.blue)),
      ]));
}
