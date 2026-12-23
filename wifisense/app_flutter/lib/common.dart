import 'dart:math' as m;

import 'package:flutter/material.dart';

import 'hub.dart';
import 'ui.dart';

String cm(double v) => '${(v * 100).round()} cm';

(String, Color, String) statusOf(HubController h) {
  final s = h.state;
  if (!h.connected) return ('Not connected', P.red, 'Join the hub Wi-Fi, or try the demo');
  if (s.calib) return ('Calibrating', P.orange, 'Keep the room empty');
  if (s.warming) return ('Warming up', P.orange, 'Collecting the first seconds of data');
  if (!s.baseline) return ('No baseline', P.orange, 'Calibrate with an empty room');
  if (s.present) return ('Present', P.red, s.pos ? '${cm(s.x)}, ${cm(s.y)} from the hub corner' : 'Someone is in the zone');
  if (s.nearby) return ('Movement nearby', P.orange, 'Activity outside the zone');
  return ('Empty', P.green, 'Nothing in the zone');
}

class StatusCapsule extends StatelessWidget {
  final HubController h;
  const StatusCapsule(this.h, {super.key});
  @override
  Widget build(BuildContext context) {
    final (t, c, sub) = statusOf(h);
    return Material(
      color: P.grouped2, shape: sq(26), elevation: 1, shadowColor: Colors.black,
      child: Padding(
        padding: const EdgeInsets.fromLTRB(16, 13, 16, 13),
        child: Row(children: [
          DecoratedBox(decoration: BoxDecoration(color: c, shape: BoxShape.circle), child: const SizedBox(width: 12, height: 12)),
          const SizedBox(width: 12),
          Expanded(child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
            Text(t, style: T.headline), Text(sub, style: T.sub.copyWith(fontSize: 13), maxLines: 1, overflow: TextOverflow.ellipsis),
          ])),
          Column(crossAxisAlignment: CrossAxisAlignment.end, children: [
            Text('${h.state.score.toStringAsFixed(1)} / ${h.state.thr.toStringAsFixed(1)}', style: T.num(15, w: FontWeight.w600)),
            Text(h.state.aiUse ? 'AI ${(h.state.ps * 100).round()}%' : 'Geometry', style: T.caption.copyWith(color: P.teal)),
          ]),
        ]),
      ),
    );
  }
}

class Spark extends CustomPainter {
  final Ring r;
  final Color color;
  final double? lo, hi, ref;
  Spark(this.r, this.color, {this.lo, this.hi, this.ref});
  @override
  void paint(Canvas c, Size s) {
    if (r.count < 2) return;
    var mn = lo ?? double.infinity, mx = hi ?? -double.infinity;
    for (var i = 0; i < r.count; i++) { final v = r.at(i); if (lo == null) mn = m.min(mn, v); if (hi == null) mx = m.max(mx, v); }
    if (hi == null) mx = m.max(mx, m.max((ref ?? 0) * 1.2, mn + 1));
    final span = m.max(1e-3, mx - mn);
    final p = Path(), f = Path();
    for (var i = 0; i < r.count; i++) {
      final x = s.width * (i + (r.n - r.count)) / (r.n - 1);
      final y = s.height - (r.at(i) - mn) / span * s.height * .94 - 2;
      if (i == 0) { p.moveTo(x, y); f.moveTo(x, s.height); f.lineTo(x, y); } else { p.lineTo(x, y); f.lineTo(x, y); }
    }
    f.lineTo(s.width, s.height); f.close();
    c.drawPath(f, Paint()..shader = LinearGradient(begin: Alignment.topCenter, end: Alignment.bottomCenter, colors: [color.withValues(alpha: .32), color.withValues(alpha: 0)]).createShader(Offset.zero & s));
    c.drawPath(p, Paint()..color = color..style = PaintingStyle.stroke..strokeWidth = 2..strokeJoin = StrokeJoin.round..strokeCap = StrokeCap.round);
    if (ref != null) {
      final y = s.height - (ref! - mn) / span * s.height * .94 - 2;
      c.drawLine(Offset(0, y), Offset(s.width, y), Paint()..color = P.yellow.withValues(alpha: .55)..strokeWidth = 1);
    }
  }
  @override
  bool shouldRepaint(covariant Spark o) => true;
}

Widget spark(Ring r, Color c, double h, {double? lo, double? hi, double? ref}) => RepaintBoundary(child: SizedBox(height: h, width: double.infinity, child: CustomPaint(painter: Spark(r, c, lo: lo, hi: hi, ref: ref))));
