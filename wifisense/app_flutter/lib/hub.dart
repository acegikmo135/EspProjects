import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:math' as m;
import 'dart:typed_data';
import 'dart:ui' as ui;

import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:shared_preferences/shared_preferences.dart';

const nodeShort = ['TX1', 'TX2', 'RX', 'HUB'];
const linkTx = [0, 1, 0, 1];
const linkRx = [2, 3, 3, 2];
String linkName(int i) => '${nodeShort[linkTx[i]]} \u2192 ${nodeShort[linkRx[i]]}';

double _d(dynamic v, [double d = 0]) => v is num ? v.toDouble() : d;
int _i(dynamic v, [int d = 0]) => v is num ? v.toInt() : d;
bool _b(dynamic v) => v == true || v == 1;

class LinkInfo {
  final bool on, warm;
  final double z, ca, ra;
  final int rssi, pps;
  const LinkInfo({this.on = false, this.warm = false, this.z = 0, this.ca = 0, this.ra = 0, this.rssi = 0, this.pps = 0});
}

class HubState {
  final String ver;
  final bool present, nearby, calib, warming, baseline, pos, aiHave, aiOn, aiUse;
  final int prog, heap;
  final double x, y, conf, score, thr, pe, po, ps;
  final List<LinkInfo> links;
  const HubState({
    this.ver = '', this.present = false, this.nearby = false, this.calib = false, this.warming = false, this.baseline = false,
    this.pos = false, this.aiHave = false, this.aiOn = false, this.aiUse = false, this.prog = 0, this.heap = 0,
    this.x = 0, this.y = 0, this.conf = 0, this.score = 0, this.thr = 3, this.pe = 1, this.po = 0, this.ps = 0,
    this.links = const [LinkInfo(), LinkInfo(), LinkInfo(), LinkInfo()],
  });

  factory HubState.parse(String js) {
    final o = jsonDecode(js) as Map<String, dynamic>;
    final ls = (o['links'] as List?) ?? const [];
    final links = List.generate(4, (i) {
      if (i >= ls.length) return const LinkInfo();
      final l = ls[i] as Map<String, dynamic>;
      return LinkInfo(on: _b(l['on']), warm: _b(l['warm']), z: _d(l['z']), ca: _d(l['ca']), ra: _d(l['ra']), rssi: _i(l['rssi']), pps: _i(l['pps']));
    });
    final ai = (o['ai'] as Map?) ?? const {};
    return HubState(
      ver: '${o['ver'] ?? ''}', present: _b(o['present']), nearby: _b(o['nearby']), calib: _b(o['calib']), warming: _b(o['warming']),
      baseline: _b(o['baseline']), pos: _b(o['pos']), aiHave: _b(ai['have']), aiOn: _b(ai['on']), aiUse: _b(ai['use']),
      prog: _i(o['prog']), heap: _i(o['heap']), x: _d(o['x']), y: _d(o['y']), conf: _d(o['conf']), score: _d(o['score']),
      thr: _d(o['thr'], 3), pe: _d(ai['pe'], 1), po: _d(ai['po']), ps: _d(ai['ps']), links: links,
    );
  }
}

class RawInfo {
  final List<double> feat;
  final List<bool> valid;
  final List<double> spots, sp;
  const RawInfo({this.feat = const [], this.valid = const [false, false, false, false], this.spots = const [], this.sp = const []});
  factory RawInfo.parse(String js) {
    final o = jsonDecode(js) as Map<String, dynamic>;
    List<double> dl(dynamic a, [double k = 1]) => a is List ? a.map((e) => _d(e) * k).toList() : <double>[];
    final v = (o['v'] as List?) ?? const [];
    return RawInfo(feat: dl(o['f']), valid: List.generate(4, (i) => i < v.length && _i(v[i]) != 0), spots: dl(o['spots'], .01), sp: dl(o['sp'], .001));
  }
}

class HubCfg {
  double w = 2.33, d = 2.33, sigma = .4, sens = 1, zone = .6, smooth = .35;
  int hold = 3, led = 40, sBr = 25, sMode = 0, sFlip = 0;
  List<double> nx = [0, 2.33, 2.33, 0], ny = [2.33, 2.33, 0, 0];
  HubCfg();
  factory HubCfg.parse(String js) {
    final o = jsonDecode(js) as Map<String, dynamic>;
    final c = HubCfg();
    c.w = _d(o['W'], c.w); c.d = _d(o['D'], c.d); c.sigma = _d(o['sigma'], c.sigma); c.sens = _d(o['sens'], c.sens);
    c.zone = _d(o['zone'], c.zone); c.smooth = _d(o['smooth'], c.smooth); c.hold = _i(o['hold'], c.hold); c.led = _i(o['led'], c.led);
    c.sBr = _i(o['sBr'], c.sBr); c.sMode = _i(o['sMode'], c.sMode); c.sFlip = _i(o['sFlip'], c.sFlip);
    final n = o['nodes'];
    if (n is List) for (var i = 0; i < m.min(4, n.length); i++) { c.nx[i] = _d(n[i]['x'], c.nx[i]); c.ny[i] = _d(n[i]['y'], c.ny[i]); }
    return c;
  }
}

class Ring {
  final int n;
  final Float32List a;
  int count = 0, head = 0;
  Ring(this.n) : a = Float32List(n);
  void add(double v) { a[head] = v; head = (head + 1) % n; if (count < n) count++; }
  double at(int i) => a[(head - count + i + n * 2) % n];
}

class Ev { final DateTime t; final String text; final int kind; Ev(this.t, this.text, this.kind); }

enum HeatMode { raw('Raw'), ai('AI'), blend('Blend'), dwell('Dwell'); const HeatMode(this.label); final String label; }

/// Raw heat map: every link's disturbance spread over its sensing ellipse. Always computed - even when nobody is detected.
class HeatField {
  static const n = 40;
  static const _stops = [
    [0.00, 4, 8, 22], [0.14, 14, 42, 120], [0.34, 10, 132, 255], [0.52, 100, 210, 255],
    [0.68, 48, 209, 88], [0.82, 255, 214, 10], [0.92, 255, 140, 20], [1.00, 255, 69, 58],
  ];
  static final lut = Uint32List.fromList(List.generate(256, (i) => _color(i / 255)));
  static int _color(double v) {
    v = v.clamp(0.0, 1.0);
    var i = 0;
    while (i < _stops.length - 2 && v > _stops[i + 1][0]) { i++; }
    final a = _stops[i], b = _stops[i + 1];
    final t = ((v - a[0]) / (b[0] - a[0])).clamp(0.0, 1.0);
    int c(int k) => (a[k] + (b[k] - a[k]) * t).round();
    return (0xFF << 24) | (c(1) << 16) | (c(2) << 8) | c(3);
  }
  static ui.Color colorAt(double v) => ui.Color(_color(v));

  static void raw(HubCfg cfg, List<double> z, double thr, Float32List out) {
    final sig = m.max(.15, cfg.sigma), t = m.max(.5, thr);
    final d = List.generate(4, (l) => m.sqrt(m.pow(cfg.nx[linkTx[l]] - cfg.nx[linkRx[l]], 2) + m.pow(cfg.ny[linkTx[l]] - cfg.ny[linkRx[l]], 2)));
    for (var j = 0; j < n; j++) {
      final py = (j + .5) / n * cfg.d;
      for (var i = 0; i < n; i++) {
        final px = (i + .5) / n * cfg.w;
        var s = 0.0;
        for (var l = 0; l < 4; l++) {
          final zn = z[l] / t;
          if (zn < .02) continue;
          final tx = cfg.nx[linkTx[l]], ty = cfg.ny[linkTx[l]], rx = cfg.nx[linkRx[l]], ry = cfg.ny[linkRx[l]];
          final e = m.sqrt((px - tx) * (px - tx) + (py - ty) * (py - ty)) + m.sqrt((px - rx) * (px - rx) + (py - ry) * (py - ry)) - d[l];
          final k = m.exp(-(e / sig) * (e / sig));
          s += (zn * k) * (zn * k);
        }
        out[j * n + i] = m.sqrt(s);
      }
    }
  }

  static void ai(HubCfg cfg, List<double> spots, List<double> sp, Float32List out) {
    out.fillRange(0, out.length, 0);
    final k = m.min(spots.length ~/ 2, sp.length);
    if (k == 0) return;
    var md = 9.0;
    for (var a = 0; a < k; a++) { for (var b = a + 1; b < k; b++) { md = m.min(md, m.sqrt(m.pow(spots[2 * a] - spots[2 * b], 2) + m.pow(spots[2 * a + 1] - spots[2 * b + 1], 2))); } }
    final r = m.max(.2, .55 * md), inv = 1 / (2 * r * r);
    for (var j = 0; j < n; j++) {
      final py = (j + .5) / n * cfg.d;
      for (var i = 0; i < n; i++) {
        final px = (i + .5) / n * cfg.w;
        var s = 0.0;
        for (var q = 0; q < k; q++) { final dx = px - spots[2 * q], dy = py - spots[2 * q + 1]; s += sp[q] * m.exp(-(dx * dx + dy * dy) * inv); }
        out[j * n + i] = m.min(1, s * 1.15);
      }
    }
  }

  static int shade(double v) => (m.pow(v.clamp(0.0, 1.0), .85) * 255).round().clamp(0, 255);
  static Uint8List bytes(Float32List f) => Uint8List.fromList([for (final v in f) shade(v)]);
  /// RGBA pixels (little-endian ARGB ints written as bytes R,G,B,A)
  static Uint8List rgba(Float32List f) {
    final o = Uint8List(f.length * 4);
    for (var i = 0; i < f.length; i++) { final c = lut[shade(f[i])]; o[i * 4] = (c >> 16) & 255; o[i * 4 + 1] = (c >> 8) & 255; o[i * 4 + 2] = c & 255; o[i * 4 + 3] = 255; }
    return o;
  }
}

class Demo {
  static final _r = m.Random(7);
  static (HubState, RawInfo) step(double t, HubCfg cfg) {
    final phase = t % 70;
    final inRoom = phase < 46, outside = phase >= 46 && phase < 56;
    final px = cfg.w / 2 + .75 * m.cos(t * .33) * (cfg.w / 2.33), py = cfg.d / 2 + .62 * m.sin(t * .27 + .8) * (cfg.d / 2.33);
    final z = List<double>.filled(4, 0);
    for (var l = 0; l < 4; l++) {
      final tx = cfg.nx[linkTx[l]], ty = cfg.ny[linkTx[l]], rx = cfg.nx[linkRx[l]], ry = cfg.ny[linkRx[l]];
      final d = m.sqrt(m.pow(tx - rx, 2) + m.pow(ty - ry, 2));
      var v = .25 + .2 * _r.nextDouble();
      if (inRoom) {
        final e = m.sqrt(m.pow(px - tx, 2) + m.pow(py - ty, 2)) + m.sqrt(m.pow(px - rx, 2) + m.pow(py - ry, 2)) - d;
        v += 3.0 * m.exp(-(e / .4) * (e / .4));
      } else if (outside && l == 1) { v += 1.8 + .6 * m.sin(t * 2); }
      else { v += m.max(0, 1.1 * m.sin(t * .5 + l * 1.7)) * .8; }
      z[l] = v;
    }
    final s = [...z]..sort((a, b) => b.compareTo(a));
    final score = m.sqrt((s[0] * s[0] + s[1] * s[1]) / 2);
    const thr = 2.0;
    final present = inRoom && score > thr;
    final links = List.generate(4, (l) => LinkInfo(on: true, warm: true, z: z[l], ca: z[l] * .012, ra: z[l] * .4, rssi: -48 - l * 6 - _r.nextInt(3), pps: 38 + _r.nextInt(3)));
    final st = HubState(ver: 'demo', present: present, nearby: outside && score > 1.5, baseline: true, x: px, y: py, pos: present, conf: .85,
        score: score, thr: thr, aiHave: true, aiOn: true, aiUse: true, pe: present ? .05 : .93, ps: present ? .93 : .04, links: links, heap: 180000);
    final feat = List<double>.filled(116, 0);
    for (var l = 0; l < 4; l++) {
      for (var g = 0; g < 13; g++) {
        final v = z[l] * .045 * (.6 + .4 * m.sin(g * .7 + t * 1.3 + l));
        feat[l * 29 + g] = v.abs() + .01 * _r.nextDouble();
      }
    }
    final mm = m.max(.3, .15 * m.min(cfg.w, cfg.d));
    final spots = <double>[];
    for (var j = 0; j < 5; j++) { for (var i = 0; i < 5; i++) { spots..add(mm + (cfg.w - 2 * mm) * i / 4)..add(mm + (cfg.d - 2 * mm) * j / 4); } }
    final sp = List<double>.filled(25, 0);
    var tot = 0.0;
    for (var k = 0; k < 25; k++) { final dx = spots[2 * k] - px, dy = spots[2 * k + 1] - py; sp[k] = inRoom ? m.exp(-(dx * dx + dy * dy) / (2 * .09)) : .004; tot += sp[k]; }
    for (var k = 0; k < 25; k++) { sp[k] = sp[k] / tot * (inRoom ? .95 : .05); }
    return (st, RawInfo(feat: feat, valid: const [true, true, true, true], spots: spots, sp: sp));
  }
}

class HubController extends ChangeNotifier {
  static const _ch = MethodChannel('wifisense/net');
  static const N = HeatField.n;
  final _http = HttpClient()..connectionTimeout = const Duration(seconds: 2);
  SharedPreferences? _p;

  String host = '192.168.4.1', ssid = 'WiFiSense', pass = 'sense1234';
  bool keepOn = true, vibrate = true, demo = false, connected = false, auto = false, cfgLoaded = false, netUp = false;
  HubState state = const HubState();
  RawInfo raw = const RawInfo();
  HubCfg cfg = HubCfg();
  HeatMode mode = HeatMode.raw;
  bool layerRaw = true, layerAi = true, layerLinks = true, layerTrail = true, terrain = true;
  String viewPreset = 'iso';
  int viewTick = 0;
  String busy = '', toast = '';
  double busyProgress = -1;

  final heat = Float32List(N * N), aiHeat = Float32List(N * N), dwell = Float32List(N * N);
  final _rawTmp = Float32List(N * N), _aiTmp = Float32List(N * N);
  final scoreRing = Ring(240);
  final linkZ = List.generate(4, (_) => Ring(240));
  final rssiRing = List.generate(4, (_) => Ring(240));
  final events = <Ev>[];
  double presentSec = 0;
  int eventsCount = 0;
  bool _lastPresent = false, _lastNearby = false, _lastCalib = false, _disposed = false;
  int _lastSave = 0;

  HubController() { _init(); }
  void touch() => notifyListeners();

  Future<void> _init() async {
    _p = await SharedPreferences.getInstance();
    host = _p!.getString('host') ?? host; ssid = _p!.getString('ssid') ?? ssid; pass = _p!.getString('pass') ?? pass;
    keepOn = _p!.getBool('keepOn') ?? true; vibrate = _p!.getBool('vibrate') ?? true;
    presentSec = _p!.getDouble('presentSec') ?? 0; eventsCount = _p!.getInt('eventsCount') ?? 0;
    final dw = _p!.getString('dwell');
    if (dw != null) { try { final b = base64Decode(dw); for (var i = 0; i < m.min(b.length, N * N); i++) { dwell[i] = b[i] / 255 * 40; } } catch (_) {} }
    _ch.setMethodCallHandler((c) async { if (c.method == 'net') { netUp = c.arguments == true; notifyListeners(); } });
    try { await _ch.invokeMethod('bindWifi'); } catch (_) {}
    notifyListeners();
    _loop();
    _autoLoop();
  }

  void saveSettings() {
    _p?..setString('host', host)..setString('ssid', ssid)..setString('pass', pass)..setBool('keepOn', keepOn)..setBool('vibrate', vibrate);
    notifyListeners();
  }

  void _ev(String t, int k) { events.insert(0, Ev(DateTime.now(), t, k)); if (events.length > 80) events.removeLast(); }

  Future<String> get(String path, {int ms = 1500}) async {
    final rq = await _http.getUrl(Uri.http(host, path)).timeout(Duration(milliseconds: ms));
    final rs = await rq.close().timeout(Duration(milliseconds: ms));
    return await rs.transform(utf8.decoder).join().timeout(Duration(milliseconds: ms));
  }

  Future<String> post(String path, [String body = '']) async {
    final rq = await _http.postUrl(Uri.http(host, path)).timeout(const Duration(seconds: 4));
    rq.headers.contentType = ContentType.json;
    rq.write(body);
    final rs = await rq.close().timeout(const Duration(seconds: 6));
    return await rs.transform(utf8.decoder).join();
  }

  Future<void> _loop() async {
    var fails = 0;
    final t0 = DateTime.now();
    while (!_disposed) {
      if (demo) {
        final t = DateTime.now().difference(t0).inMilliseconds / 1000.0;
        final (s, r) = Demo.step(t, cfg);
        connected = true;
        _apply(s, r);
      } else {
        try {
          final s = HubState.parse(await get('/api/state'));
          RawInfo r = const RawInfo();
          try { r = RawInfo.parse(await get('/api/raw')); } catch (_) {}
          if (!connected) { connected = true; _ev('Connected to hub ${s.ver}', 0); loadCfg(); }
          fails = 0;
          _apply(s, r);
        } catch (_) {
          fails++;
          if (fails >= 3 && connected) { connected = false; _ev('Hub not reachable', 2); notifyListeners(); }
        }
      }
      await Future.delayed(Duration(milliseconds: connected ? 250 : 1200));
    }
  }

  void _apply(HubState s, RawInfo r) {
    state = s; raw = r;
    final z = List.generate(4, (i) => (s.links[i].on && s.links[i].warm) ? s.links[i].z : 0.0);
    HeatField.raw(cfg, z, s.thr, _rawTmp);
    for (var i = 0; i < heat.length; i++) { heat[i] += .5 * (_rawTmp[i] - heat[i]); }
    if (r.sp.isNotEmpty && r.spots.isNotEmpty) {
      HeatField.ai(cfg, r.spots, r.sp, _aiTmp);
      for (var i = 0; i < aiHeat.length; i++) { aiHeat[i] += .5 * (_aiTmp[i] - aiHeat[i]); }
    } else { for (var i = 0; i < aiHeat.length; i++) { aiHeat[i] *= .8; } }
    scoreRing.add(s.score);
    for (var l = 0; l < 4; l++) { linkZ[l].add(z[l]); rssiRing[l].add(s.links[l].on ? s.links[l].rssi.toDouble() : -100); }
    if (s.present && s.pos) {
      final cx = (s.x / cfg.w * N).floor().clamp(0, N - 1), cy = (s.y / cfg.d * N).floor().clamp(0, N - 1);
      for (var dy = -1; dy <= 1; dy++) { for (var dx = -1; dx <= 1; dx++) {
        final x = cx + dx, y = cy + dy;
        if (x >= 0 && x < N && y >= 0 && y < N) dwell[y * N + x] += (dx == 0 && dy == 0) ? .25 : .1;
      } }
    }
    if (s.present) presentSec += .25;
    if (s.present != _lastPresent) {
      _ev(s.present ? 'Person in the zone' : 'Zone is empty again', 1);
      if (s.present) { eventsCount++; if (vibrate) HapticFeedback.mediumImpact(); } else if (vibrate) { HapticFeedback.selectionClick(); }
    }
    if (s.nearby && !_lastNearby) _ev('Movement near the area', 1);
    if (s.calib != _lastCalib) { _ev(s.calib ? 'Calibration started' : 'Calibration finished', 0); if (!s.calib && vibrate) HapticFeedback.lightImpact(); }
    _lastPresent = s.present; _lastNearby = s.nearby; _lastCalib = s.calib;
    final now = DateTime.now().millisecondsSinceEpoch;
    if (now - _lastSave > 20000) { _lastSave = now; persist(); }
    notifyListeners();
  }

  void persist() {
    final p = _p; if (p == null) return;
    p.setString('dwell', base64Encode(Uint8List.fromList([for (final v in dwell) (v / 40 * 255).round().clamp(0, 255)])));
    p.setDouble('presentSec', presentSec); p.setInt('eventsCount', eventsCount);
  }

  void clearDwell() { dwell.fillRange(0, dwell.length, 0); presentSec = 0; eventsCount = 0; persist(); notifyListeners(); }

  Float32List field(HeatMode md) {
    switch (md) {
      case HeatMode.ai: return aiHeat;
      case HeatMode.dwell: return Float32List.fromList([for (final v in dwell) (v / 12).clamp(0.0, 1.0)]);
      case HeatMode.blend: return Float32List.fromList([for (var i = 0; i < heat.length; i++) m.max(heat[i], aiHeat[i])]);
      case HeatMode.raw: return heat;
    }
  }

  String sceneJson() {
    final o = {
      'W': cfg.w, 'D': cfg.d, 'x': state.x, 'y': state.y, 'pos': state.pos, 'present': state.present, 'nearby': state.nearby,
      'calib': state.calib, 'score': state.score, 'thr': state.thr,
      'heat': base64Encode(HeatField.bytes(field(mode))),
      'nodes': [for (var i = 0; i < 4; i++) {'n': nodeShort[i], 'x': cfg.nx[i], 'y': cfg.ny[i], 'on': connected}],
      'links': [for (final l in state.links) {'z': l.z, 'on': l.on && l.warm}],
      'sp': raw.sp, 'spots': raw.spots,
      'layers': {'raw': layerRaw, 'ai': layerAi, 'links': layerLinks, 'trail': layerTrail, 'terrain': terrain},
    };
    return jsonEncode(o);
  }

  // ------------------------------------------------------------------ actions
  void say(String t) { toast = t; notifyListeners(); Future.delayed(const Duration(milliseconds: 3200), () { if (toast == t) { toast = ''; notifyListeners(); } }); }

  Future<void> _act(String ok, Future<dynamic> Function() f) async {
    if (demo) { say('Demo mode - nothing sent'); return; }
    try { await f(); if (ok.isNotEmpty) say(ok); } catch (e) { say('Failed - is the hub reachable?'); }
  }

  Future<void> loadCfg() async {
    if (demo) { cfgLoaded = true; return; }
    try { cfg = HubCfg.parse(await get('/api/config')); cfgLoaded = true; notifyListeners(); } catch (_) {}
  }

  Future<void> calibrate() => _act('Calibration started. Leave the room for 32 s.', () => post('/api/calibrate'));
  Future<void> cancelCalibrate() => _act('', () => post('/api/calibrate/cancel'));
  Future<void> resetBaseline() => _act('Baseline cleared. Calibrate again.', () => post('/api/baseline/reset'));
  Future<void> setAi(bool on) => _act('', () => post('/api/ai', jsonEncode({'on': on})));
  Future<void> reboot() => _act('Hub is restarting', () => post('/api/reboot'));
  Future<void> factoryReset() => _act('Hub reset, restarting', () => post('/api/factory'));

  Future<void> saveTuning(Map<String, dynamic> body) async {
    if (demo) { cfg.sens = (body['sens'] as num).toDouble(); cfg.zone = (body['zone'] as num).toDouble(); say('Saved (demo)'); return; }
    await _act('Saved', () => post('/api/config', jsonEncode(body)));
    await Future.delayed(const Duration(milliseconds: 900));
    loadCfg();
  }

  Future<void> uploadFirmware() async {
    if (demo) { say('Demo mode'); return; }
    final path = await _ch.invokeMethod<String>('pickFile');
    if (path == null) return;
    busy = 'Sending firmware'; busyProgress = 0; notifyListeners();
    try {
      final data = await File(path).readAsBytes();
      final b = 'ws${DateTime.now().millisecondsSinceEpoch}';
      final head = utf8.encode('--$b\r\nContent-Disposition: form-data; name="update"; filename="firmware.bin"\r\nContent-Type: application/octet-stream\r\n\r\n');
      final tail = utf8.encode('\r\n--$b--\r\n');
      final rq = await _http.postUrl(Uri.http(host, '/update'));
      rq.headers.set('Content-Type', 'multipart/form-data; boundary=$b');
      rq.contentLength = head.length + data.length + tail.length;
      rq.add(head);
      var off = 0;
      while (off < data.length) {
        final e = m.min(off + 16384, data.length);
        rq.add(Uint8List.sublistView(data, off, e)); off = e;
        busyProgress = off / data.length; notifyListeners();
        await Future.delayed(Duration.zero);
      }
      rq.add(tail);
      final rs = await rq.close().timeout(const Duration(seconds: 90));
      await rs.drain();
      say('Firmware sent. The hub restarts now.');
    } catch (e) { say('Upload failed'); }
    busy = ''; busyProgress = -1; notifyListeners();
  }

  // ------------------------------------------------------------------ Wi-Fi / auto connect
  Future<void> joinHub() async {
    try { final r = await _ch.invokeMethod<String>('connectHub', {'ssid': ssid, 'pass': pass}); say(r == 'joined' ? 'Joining hub Wi-Fi' : 'Approve the Wi-Fi prompt'); }
    catch (_) { say('Join "$ssid" in Android Wi-Fi settings'); }
  }

  /// Keeps trying to join the hub Wi-Fi (dropping the current one) until connected; resumes whenever the link is lost.
  void toggleAuto() {
    auto = !auto;
    HapticFeedback.selectionClick();
    if (auto) {
      say('Auto connect on');
      _ch.invokeMethod('suggest', {'ssid': ssid, 'pass': pass}).catchError((_) {});
    } else {
      _ch.invokeMethod('bindWifi').catchError((_) {});
      say('Auto connect off');
    }
    notifyListeners();
  }

  Future<void> _autoLoop() async {
    var last = 0;
    while (!_disposed) {
      if (auto && !connected && !demo) {
        final now = DateTime.now().millisecondsSinceEpoch;
        if (now - last > 40000) {
          last = now;
          try { await _ch.invokeMethod('connectHub', {'ssid': ssid, 'pass': pass}); } catch (_) {}
        }
      }
      if (connected) last = 0;
      await Future.delayed(const Duration(seconds: 2));
    }
  }

  void setDemo(bool v) { demo = v; connected = v; if (v) cfgLoaded = true; else { connected = false; } notifyListeners(); }

  @override
  void dispose() { _disposed = true; persist(); super.dispose(); }
}
