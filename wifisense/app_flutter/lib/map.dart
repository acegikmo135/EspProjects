import 'dart:math' as math;
import 'dart:typed_data';
import 'dart:ui' as ui;

import 'package:flutter/cupertino.dart';

import 'common.dart';
import 'hub.dart';
import 'ui.dart';

class MapScreen extends StatefulWidget {
  final HubController h;
  final bool active;
  const MapScreen(this.h, {super.key, required this.active});
  @override
  State<MapScreen> createState() => _MapScreenState();
}

class _MapScreenState extends State<MapScreen> {
  @override
  Widget build(BuildContext context) {
    final h = widget.h;
    return ListenableBuilder(listenable: h, builder: (_, __) {
      final cfg = h.cfg;
      return AppPage(title: 'Heat map', children: [
        StatusCapsule(h),
        const SizedBox(height: 14),
        Seg(items: [for (final m in HeatMode.values) m.label], index: h.mode.index, onChanged: (i) { h.mode = HeatMode.values[i]; h.touch(); }),
        const SizedBox(height: 14),
        DecoratedBox(
          decoration: ShapeDecoration(color: P.grouped, shape: sq(34), shadows: const [BoxShadow(color: Color(0x80000000), blurRadius: 40, offset: Offset(0, 16))]),
          child: Padding(
            padding: const EdgeInsets.all(10),
            child: Column(children: [
              ClipPath(
                clipper: ShapeBorderClipper(shape: sq(26)),
                child: AspectRatio(aspectRatio: cfg.w / cfg.d, child: CustomPaint(painter: _MapPainter(h), size: Size.infinite)),
              ),
              Padding(padding: const EdgeInsets.fromLTRB(8, 12, 8, 6), child: Row(children: [
                Text('Quiet', style: T.caption), const SizedBox(width: 10),
                Expanded(child: ClipPath(clipper: ShapeBorderClipper(shape: sq(4)), child: SizedBox(height: 8, child: DecoratedBox(decoration: BoxDecoration(gradient: LinearGradient(colors: [for (var i = 0; i < 16; i++) HeatField.colorAt(i / 15)])))))),
                const SizedBox(width: 10), Text('Trigger', style: T.caption),
              ])),
            ]),
          ),
        ),
        const SizedBox(height: 22),
        Group(header: 'About this view', children: [
          Cell(child: Text(switch (h.mode) {
            HeatMode.raw => 'Disturbance of every link, spread over its sensing ellipse. Always on, also when nobody is detected, so fans, doors and pets show up. Red is the level where the hub triggers.',
            HeatMode.ai => 'What the trained model believes: a soft glow around each learned spot, brighter for higher probability.',
            HeatMode.blend => 'Raw field and AI belief combined: the stronger of the two at every point.',
            HeatMode.dwell => 'Where people stayed since you last cleared it. Stored on this phone.',
          }, style: T.sub.copyWith(color: P.label, fontSize: 14))),
          if (h.mode == HeatMode.dwell) Cell(child: Btn('Clear dwell map', color: P.orange, style: BtnStyle.tinted, onTap: h.clearDwell)),
        ]),
      ]);
    });
  }
}

/// Smooth heat surface: a 40x40 vertex mesh with per-vertex colour (Gouraud shading), drawn synchronously.
void _heat(Canvas c, Size s, Float32List f) {
  const n = HeatField.n;
  final pos = Float32List(n * n * 2);
  final col = Int32List(n * n);
  for (var j = 0; j < n; j++) {
    for (var i = 0; i < n; i++) {
      final k = j * n + i;
      pos[k * 2] = i / (n - 1) * s.width; pos[k * 2 + 1] = j / (n - 1) * s.height;
      col[k] = HeatField.lut[HeatField.shade(f[k])];
    }
  }
  final idx = Uint16List((n - 1) * (n - 1) * 6);
  var q = 0;
  for (var j = 0; j < n - 1; j++) {
    for (var i = 0; i < n - 1; i++) {
      final a = j * n + i, b = a + 1, d = a + n, e = d + 1;
      idx[q++] = a; idx[q++] = b; idx[q++] = d; idx[q++] = b; idx[q++] = e; idx[q++] = d;
    }
  }
  c.drawVertices(ui.Vertices.raw(ui.VertexMode.triangles, pos, colors: col, indices: idx), BlendMode.dst, Paint());
}

class _MapPainter extends CustomPainter {
  final HubController h;
  _MapPainter(this.h);
  @override
  void paint(Canvas c, Size s) {
    final cfg = h.cfg;
    c.drawRect(Offset.zero & s, Paint()..color = const Color(0xFF04081A));
    _heat(c, s, h.field(h.mode));
    final sx = s.width / cfg.w, sy = s.height / cfg.d;
    final grid = Paint()..color = const Color(0x0FFFFFFF)..strokeWidth = .6;
    for (var i = 1; i < 5; i++) { c.drawLine(Offset(s.width * i / 5, 0), Offset(s.width * i / 5, s.height), grid); c.drawLine(Offset(0, s.height * i / 5), Offset(s.width, s.height * i / 5), grid); }
    for (var l = 0; l < 4; l++) {
      final a = linkTx[l], b = linkRx[l], lk = h.state.links[l];
      final t = (lk.z / math.max(.5, h.state.thr)).clamp(0.0, 1.0);
      c.drawLine(Offset(cfg.nx[a] * sx, cfg.ny[a] * sy), Offset(cfg.nx[b] * sx, cfg.ny[b] * sy),
          Paint()..color = lk.on ? Colors2.white.withValues(alpha: .12 + .4 * t) : const Color(0x22FFFFFF)..strokeWidth = 1.4);
    }
    final sp = h.raw.spots;
    for (var k = 0; k < sp.length ~/ 2; k++) {
      final pr = k < h.raw.sp.length ? h.raw.sp[k] : 0.0;
      c.drawCircle(Offset(sp[2 * k] * sx, sp[2 * k + 1] * sy), 2 + pr * 9, Paint()..color = Colors2.white.withValues(alpha: .16 + pr * .7));
    }
    for (var i = 0; i < 4; i++) {
      final o = Offset(cfg.nx[i] * sx, cfg.ny[i] * sy);
      c.drawCircle(o, 11, Paint()..color = const Color(0xFF000000));
      c.drawCircle(o, 11, Paint()..color = P.teal..style = PaintingStyle.stroke..strokeWidth = 2.2);
      final tp = TextPainter(text: TextSpan(text: nodeShort[i], style: T.caption.copyWith(color: P.label, fontWeight: FontWeight.w700, fontSize: 10)), textDirection: TextDirection.ltr)..layout();
      final lx = (o.dx - tp.width / 2).clamp(4.0, s.width - tp.width - 4), ly = (o.dy + (o.dy < s.height / 2 ? 16 : -26)).clamp(4.0, s.height - 16);
      tp.paint(c, Offset(lx, ly));
    }
    if (h.state.present && h.state.pos) {
      final o = Offset(h.state.x * sx, h.state.y * sy);
      c.drawCircle(o, 30, Paint()..color = P.red.withValues(alpha: .22));
      c.drawCircle(o, 12, Paint()..color = CupertinoColors.white);
      c.drawCircle(o, 8, Paint()..color = P.red);
    }
  }
  @override
  bool shouldRepaint(covariant _MapPainter o) => true;
}

class Colors2 { static const white = Color(0xFFFFFFFF); }
