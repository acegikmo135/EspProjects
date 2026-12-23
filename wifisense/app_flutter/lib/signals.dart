import 'dart:math' as math;

import 'package:flutter/material.dart';

import 'common.dart';
import 'hub.dart';
import 'ui.dart';

class SignalsScreen extends StatelessWidget {
  final HubController h;
  final bool active;
  const SignalsScreen(this.h, {super.key, required this.active});
  @override
  Widget build(BuildContext context) => ActiveBuilder(listenable: h, active: active, builder: (_) {
        final thr = h.state.thr;
        return AppPage(title: 'Signals', children: [
          StatusCapsule(h),
          const SizedBox(height: 18),
          _Card(child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
            Text('DETECTION SCORE', style: T.overline),
            const SizedBox(height: 8),
            Row(crossAxisAlignment: CrossAxisAlignment.end, children: [
              Text(h.state.score.toStringAsFixed(1), style: T.num(40)),
              const SizedBox(width: 8),
              Padding(padding: const EdgeInsets.only(bottom: 6), child: Text('trigger ${thr.toStringAsFixed(1)}', style: T.sub)),
            ]),
            const SizedBox(height: 12),
            spark(h.scoreRing, P.blue, 84, lo: 0, ref: thr),
          ])),
          const SizedBox(height: 14),
          for (var l = 0; l < 4; l++) ...[_LinkCard(h, l), const SizedBox(height: 14)],
        ]);
      });
}

class _Card extends StatelessWidget {
  final Widget child;
  const _Card({required this.child});
  @override
  Widget build(BuildContext context) => Material(color: P.grouped, shape: sq(26), child: Padding(padding: const EdgeInsets.all(18), child: child));
}

class _LinkCard extends StatelessWidget {
  final HubController h;
  final int l;
  const _LinkCard(this.h, this.l);
  @override
  Widget build(BuildContext context) {
    final lk = h.state.links[l];
    final t = lk.z / math.max(.5, h.state.thr);
    final col = !lk.on ? P.label3 : t > .8 ? P.red : t > .4 ? P.orange : P.green;
    Widget stat(String v, String k) => Expanded(child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [Text(v, style: T.num(19)), const SizedBox(height: 2), Text(k, style: T.caption)]));
    return _Card(child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
      Row(children: [
        DecoratedBox(decoration: BoxDecoration(color: col, shape: BoxShape.circle), child: const SizedBox(width: 9, height: 9)),
        const SizedBox(width: 10),
        Expanded(child: Text(linkName(l), style: T.headline)),
        Text(!lk.on ? 'Offline' : lk.warm ? 'z ${lk.z.toStringAsFixed(1)}' : 'Warming', style: T.num(14, c: col)),
      ]),
      const SizedBox(height: 14),
      Row(children: [
        stat(lk.on ? '${lk.rssi}' : '-', 'RSSI dBm'), stat('${lk.pps}', 'packets/s'), stat(lk.ca.toStringAsFixed(2), 'CSI'), stat(lk.ra.toStringAsFixed(1), 'RSSI act.'),
      ]),
      const SizedBox(height: 16),
      Row(children: [
        Expanded(child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [Text('Disturbance', style: T.caption), const SizedBox(height: 4), spark(h.linkZ[l], col, 48, lo: 0, ref: h.state.thr)])),
        const SizedBox(width: 14),
        Expanded(child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [Text('Signal strength', style: T.caption), const SizedBox(height: 4), spark(h.rssiRing[l], P.purple, 48, lo: -90, hi: -30)])),
      ]),
      if (h.raw.valid[l] && h.raw.feat.length >= (l + 1) * 29) ...[
        const SizedBox(height: 16),
        Text('CSI sub-carrier groups', style: T.caption),
        const SizedBox(height: 6),
        SizedBox(height: 54, width: double.infinity, child: CustomPaint(painter: _Bars(h.raw.feat.sublist(l * 29, l * 29 + 13)))),
      ],
    ]));
  }
}

class _Bars extends CustomPainter {
  final List<double> v;
  _Bars(this.v);
  @override
  void paint(Canvas c, Size s) {
    final bw = s.width / v.length;
    for (var i = 0; i < v.length; i++) {
      final t = (v[i] / .12).clamp(0.0, 1.0);
      final hh = math.max(4.0, t * s.height);
      c.drawRRect(RRect.fromRectAndRadius(Rect.fromLTWH(i * bw + 2, s.height - hh, bw - 4, hh), const Radius.circular(4)), Paint()..color = HeatField.colorAt(.2 + t * .8));
    }
  }
  @override
  bool shouldRepaint(covariant _Bars o) => true;
}
