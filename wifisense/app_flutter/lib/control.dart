import 'package:flutter/cupertino.dart';

import 'common.dart';
import 'hub.dart';
import 'ui.dart';

class ControlScreen extends StatefulWidget {
  final HubController h;
  const ControlScreen(this.h, {super.key});
  @override
  State<ControlScreen> createState() => _ControlScreenState();
}

class _ControlScreenState extends State<ControlScreen> {
  HubCfg? seen;
  double sens = 1, zone = .6, smooth = .35, hold = 3, sigma = .4, led = 40, sBr = 25;
  int sMode = 0, sFlip = 0;
  bool dirty = false;

  void _sync(HubCfg c) {
    if (identical(seen, c) || dirty) return;
    seen = c; sens = c.sens; zone = c.zone; smooth = c.smooth; hold = c.hold.toDouble(); sigma = c.sigma; led = c.led.toDouble(); sBr = c.sBr.toDouble(); sMode = c.sMode; sFlip = c.sFlip;
  }

  void _set(VoidCallback f) => setState(() { dirty = true; f(); });

  @override
  Widget build(BuildContext context) {
    final h = widget.h;
    return ListenableBuilder(listenable: h, builder: (_, __) {
      _sync(h.cfg);
      final s = h.state;
      return AppPage(title: 'Control', children: [
        StatusCapsule(h),
        const SizedBox(height: 22),
        Group(header: 'Calibration', footer: 'Leave the room and close the door. It learns the quiet signal of an empty room in about 32 seconds.', children: [
          if (s.calib)
            Cell(child: Column(children: [
              Row(children: [Expanded(child: Text('Calibrating', style: T.body)), Text('${s.prog}%', style: T.num(15, c: P.orange))]),
              const SizedBox(height: 10),
              ClipPath(clipper: ShapeBorderClipper(shape: sq(4)), child: SizedBox(height: 8, child: Stack(children: [
                const Positioned.fill(child: ColoredBox(color: Color(0x22FFFFFF))),
                FractionallySizedBox(widthFactor: (s.prog / 100).clamp(.02, 1.0), child: const ColoredBox(color: P.orange)),
              ]))),
              const SizedBox(height: 14),
              Btn('Cancel', color: P.red, style: BtnStyle.tinted, onTap: h.cancelCalibrate),
            ]))
          else
            Cell(child: Row(children: [
              Expanded(child: Btn('Calibrate', icon: CupertinoIcons.dot_radiowaves_left_right, onTap: h.calibrate)),
              const SizedBox(width: 10),
              Expanded(child: Btn('Reset', color: P.orange, style: BtnStyle.tinted, onTap: h.resetBaseline)),
            ])),
        ]),
        Group(header: 'AI model', footer: s.aiHave ? 'In zone ${(s.ps * 100).round()}%  |  empty ${(s.pe * 100).round()}%  |  outside ${(s.po * 100).round()}%' : 'No model on the hub yet. Upload one from the hub page in the Hub tab.', children: [
          SwitchRow(title: 'Use AI model', sub: s.aiHave ? 'Loaded on the hub' : 'Not available', icon: CupertinoIcons.sparkles, iconColor: P.purple, value: s.aiOn, onChanged: h.setAi),
        ]),
        Group(header: 'Detection', children: [
          SliderRow(title: 'Sensitivity', valueText: sens.toStringAsFixed(2), value: sens, min: .4, max: 2.5, onChanged: (v) => _set(() => sens = v)),
          SliderRow(title: 'Zone size', valueText: zone.toStringAsFixed(2), value: zone, min: .2, max: 1.2, onChanged: (v) => _set(() => zone = v)),
          SliderRow(title: 'Position smoothing', valueText: smooth.toStringAsFixed(2), value: smooth, min: .05, max: .9, onChanged: (v) => _set(() => smooth = v)),
          SliderRow(title: 'Hold time', valueText: '${hold.round()}', value: hold, min: 1, max: 12, onChanged: (v) => _set(() => hold = v.roundToDouble())),
          SliderRow(title: 'Link width (sigma)', valueText: '${sigma.toStringAsFixed(2)} m', value: sigma, min: .15, max: .9, onChanged: (v) => _set(() => sigma = v)),
        ]),
        Group(header: 'Lights', children: [
          SliderRow(title: 'Status LED', valueText: '${led.round()}', value: led, min: 0, max: 255, onChanged: (v) => _set(() => led = v)),
          SliderRow(title: 'LED strip brightness', valueText: '${sBr.round()}', value: sBr, min: 0, max: 255, onChanged: (v) => _set(() => sBr = v)),
          Cell(child: Seg(items: const ['Strip: presence', 'Strip: RSSI'], index: sMode, onChanged: (i) => _set(() => sMode = i))),
          SwitchRow(title: 'Flip strip direction', value: sFlip == 1, onChanged: (v) => _set(() => sFlip = v ? 1 : 0)),
        ]),
        Padding(padding: const EdgeInsets.only(bottom: 22), child: Btn(dirty ? 'Save to hub' : 'Saved', icon: CupertinoIcons.checkmark_alt, color: P.green, onTap: dirty ? () async {
          await h.saveTuning({'sens': sens, 'zone': zone, 'smooth': smooth, 'hold': hold.round(), 'sigma': sigma, 'led': led.round(), 'sBr': sBr.round(), 'sMode': sMode, 'sFlip': sFlip});
          setState(() { dirty = false; seen = null; });
        } : null)),
        Group(header: 'Hub', children: [
          RowTile(title: 'Restart hub', icon: CupertinoIcons.arrow_2_circlepath, iconColor: P.orange, onTap: h.reboot),
          RowTile(title: 'Factory reset', icon: CupertinoIcons.trash_fill, iconColor: P.red, onTap: () => _confirm(context, h)),
        ]),
      ]);
    });
  }

  void _confirm(BuildContext c, HubController h) {
    showCupertinoDialog(context: c, builder: (_) => CupertinoAlertDialog(
      title: const Text('Reset the hub?'), content: const Text('Settings, learned spots and the baseline are erased. This cannot be undone.'),
      actions: [CupertinoDialogAction(child: const Text('Cancel'), onPressed: () => Navigator.pop(c)), CupertinoDialogAction(isDestructiveAction: true, child: const Text('Reset'), onPressed: () { Navigator.pop(c); h.factoryReset(); })],
    ));
  }
}
