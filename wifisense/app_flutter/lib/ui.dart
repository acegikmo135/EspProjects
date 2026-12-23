import 'dart:ui' as ui;

import 'package:flutter/cupertino.dart';
import 'package:flutter/physics.dart';
import 'package:flutter/services.dart';

// ------------------------------------------------------------------ palette (iOS dark system colours)
class P {
  static const bg = Color(0xFF000000);
  static const grouped = Color(0xFF1C1C1E);
  static const grouped2 = Color(0xFF2C2C2E);
  static const sep = Color(0x33FFFFFF);
  static const label = Color(0xFFFFFFFF);
  static const label2 = Color(0x99EBEBF5);
  static const label3 = Color(0x4DEBEBF5);
  static const blue = Color(0xFF0A84FF);
  static const green = Color(0xFF30D158);
  static const red = Color(0xFFFF453A);
  static const orange = Color(0xFFFF9F0A);
  static const yellow = Color(0xFFFFD60A);
  static const purple = Color(0xFFBF5AF2);
  static const teal = Color(0xFF64D2FF);
}

// ------------------------------------------------------------------ type: size-specific tracking, Display cut for big sizes
class T {
  static const _tab = [FontFeature.tabularFigures()];
  static const largeTitle = TextStyle(fontFamily: 'InterDisplay', fontSize: 34, fontWeight: FontWeight.w700, letterSpacing: -1.0, height: 1.1, color: P.label, decoration: TextDecoration.none);
  static const title = TextStyle(fontFamily: 'InterDisplay', fontSize: 22, fontWeight: FontWeight.w600, letterSpacing: -.6, height: 1.15, color: P.label, decoration: TextDecoration.none);
  static const headline = TextStyle(fontFamily: 'Inter', fontSize: 16, fontWeight: FontWeight.w600, letterSpacing: -.3, height: 1.25, color: P.label, decoration: TextDecoration.none);
  static const body = TextStyle(fontFamily: 'Inter', fontSize: 15, fontWeight: FontWeight.w400, letterSpacing: -.2, height: 1.35, color: P.label, decoration: TextDecoration.none);
  static const sub = TextStyle(fontFamily: 'Inter', fontSize: 13, fontWeight: FontWeight.w400, letterSpacing: -.05, height: 1.35, color: P.label2, decoration: TextDecoration.none);
  static const caption = TextStyle(fontFamily: 'Inter', fontSize: 11, fontWeight: FontWeight.w500, letterSpacing: .15, height: 1.3, color: P.label2, decoration: TextDecoration.none);
  static const overline = TextStyle(fontFamily: 'Inter', fontSize: 11, fontWeight: FontWeight.w600, letterSpacing: .7, height: 1.3, color: P.label2, decoration: TextDecoration.none);
  static TextStyle num(double size, {Color c = P.label, FontWeight w = FontWeight.w600}) =>
      TextStyle(fontFamily: 'InterDisplay', fontSize: size, fontWeight: w, letterSpacing: -size * .022, height: 1.05, color: c, fontFeatures: _tab, decoration: TextDecoration.none);
}

// ------------------------------------------------------------------ continuous-corner (squircle) shapes
ShapeBorder sq(double r, {BorderSide side = BorderSide.none}) => RoundedSuperellipseBorder(borderRadius: BorderRadius.circular(r), side: side);

bool reduceMotion(BuildContext c) => MediaQuery.maybeDisableAnimationsOf(c) ?? false;

// ------------------------------------------------------------------ springs (damping ratio + response, like UIKit)
SpringDescription spring(double response, [double damping = 1.0]) {
  final w = 2 * 3.141592653589793 / response;
  return SpringDescription(mass: 1, stiffness: w * w, damping: 2 * damping * w);
}

/// Animates [value] with a spring. Re-targeting starts from the CURRENT position and velocity, so it can be interrupted any time.
class SpringBuilder extends StatefulWidget {
  final double value, response, damping;
  final Widget Function(BuildContext, double) builder;
  const SpringBuilder({super.key, required this.value, required this.builder, this.response = .38, this.damping = 1});
  @override
  State<SpringBuilder> createState() => _SpringBuilderState();
}

class _SpringBuilderState extends State<SpringBuilder> with SingleTickerProviderStateMixin {
  late final AnimationController c = AnimationController.unbounded(vsync: this, value: widget.value);
  @override
  void didUpdateWidget(SpringBuilder o) {
    super.didUpdateWidget(o);
    if (o.value != widget.value) {
      if (reduceMotion(context)) { c.value = widget.value; return; }
      c.animateWith(SpringSimulation(spring(widget.response, widget.damping), c.value, widget.value, c.velocity));
    }
  }
  @override
  void dispose() { c.dispose(); super.dispose(); }
  @override
  Widget build(BuildContext context) => AnimatedBuilder(animation: c, builder: (ctx, _) => widget.builder(ctx, c.value));
}

/// Press feedback on pointer-DOWN (instant), commit on release. Scale springs back with velocity.
class Pressable extends StatefulWidget {
  final Widget child;
  final VoidCallback? onTap;
  final double scale;
  final bool haptic;
  const Pressable({super.key, required this.child, this.onTap, this.scale = .965, this.haptic = true});
  @override
  State<Pressable> createState() => _PressableState();
}

class _PressableState extends State<Pressable> with SingleTickerProviderStateMixin {
  late final AnimationController c = AnimationController.unbounded(vsync: this, value: 1);
  void _to(double t) {
    if (reduceMotion(context)) { c.value = 1; return; }
    c.animateWith(SpringSimulation(spring(.28), c.value, t, c.velocity));
  }
  @override
  void dispose() { c.dispose(); super.dispose(); }
  @override
  Widget build(BuildContext context) => Listener(
        onPointerDown: (_) { if (widget.onTap != null) _to(widget.scale); },
        onPointerUp: (_) => _to(1),
        onPointerCancel: (_) => _to(1),
        child: GestureDetector(
          behavior: HitTestBehavior.opaque,
          onTap: widget.onTap == null ? null : () { if (widget.haptic) HapticFeedback.selectionClick(); widget.onTap!(); },
          child: AnimatedBuilder(animation: c, builder: (ctx, ch) => Transform.scale(scale: c.value, child: ch), child: widget.child),
        ),
      );
}

// ------------------------------------------------------------------ materials
/// Translucent material: blur + tint + bright top edge. Bigger surfaces use stronger blur.
class Glass extends StatelessWidget {
  final Widget child;
  final double radius, blur;
  final EdgeInsets padding;
  final Color tint;
  const Glass({super.key, required this.child, this.radius = 24, this.blur = 28, this.padding = EdgeInsets.zero, this.tint = const Color(0xB31C1C1E)});
  @override
  Widget build(BuildContext context) {
    final solid = MediaQuery.maybeHighContrastOf(context) ?? false;
    return DecoratedBox(
      decoration: ShapeDecoration(shape: sq(radius), shadows: const [BoxShadow(color: Color(0x66000000), blurRadius: 30, offset: Offset(0, 10))]),
      child: ClipPath(
        clipper: ShapeBorderClipper(shape: sq(radius)),
        child: BackdropFilter(
          filter: solid ? ui.ImageFilter.blur() : ui.ImageFilter.blur(sigmaX: blur, sigmaY: blur),
          child: DecoratedBox(
            decoration: ShapeDecoration(color: solid ? const Color(0xFF1C1C1E) : tint, shape: sq(radius, side: const BorderSide(color: Color(0x1FFFFFFF), width: .6))),
            child: DecoratedBox(
              decoration: ShapeDecoration(
                shape: sq(radius),
                gradient: const LinearGradient(begin: Alignment.topCenter, end: Alignment.bottomCenter, colors: [Color(0x14FFFFFF), Color(0x00FFFFFF)], stops: [0, .5]),
              ),
              child: Padding(padding: padding, child: child),
            ),
          ),
        ),
      ),
    );
  }
}

/// Inset-grouped container (Settings style).
class Group extends StatelessWidget {
  final String? header, footer;
  final List<Widget> children;
  const Group({super.key, this.header, this.footer, required this.children});
  @override
  Widget build(BuildContext context) {
    final rows = <Widget>[];
    for (var i = 0; i < children.length; i++) {
      rows.add(children[i]);
      if (i < children.length - 1) rows.add(const Padding(padding: EdgeInsets.only(left: 16), child: SizedBox(height: .5, child: ColoredBox(color: P.sep))));
    }
    return Padding(
      padding: const EdgeInsets.only(bottom: 22),
      child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
        if (header != null) Padding(padding: const EdgeInsets.fromLTRB(16, 0, 16, 7), child: Text(header!.toUpperCase(), style: T.overline)),
        DecoratedBox(
          decoration: ShapeDecoration(color: P.grouped, shape: sq(22)),
          child: ClipPath(clipper: ShapeBorderClipper(shape: sq(22)), child: Column(children: rows)),
        ),
        if (footer != null) Padding(padding: const EdgeInsets.fromLTRB(16, 7, 16, 0), child: Text(footer!, style: T.sub.copyWith(fontSize: 12))),
      ]),
    );
  }
}

class Cell extends StatelessWidget {
  final Widget child;
  final EdgeInsets pad;
  const Cell({super.key, required this.child, this.pad = const EdgeInsets.fromLTRB(16, 13, 16, 13)});
  @override
  Widget build(BuildContext context) => Padding(padding: pad, child: child);
}

class RowTile extends StatelessWidget {
  final String title;
  final String? sub;
  final Widget? trailing;
  final IconData? icon;
  final Color iconColor;
  final VoidCallback? onTap;
  const RowTile({super.key, required this.title, this.sub, this.trailing, this.icon, this.iconColor = P.blue, this.onTap});
  @override
  Widget build(BuildContext context) {
    final w = Cell(
      child: Row(children: [
        if (icon != null) ...[
          DecoratedBox(decoration: ShapeDecoration(color: iconColor, shape: sq(8)), child: SizedBox(width: 30, height: 30, child: Icon(icon, size: 17, color: CupertinoColors.white))),
          const SizedBox(width: 12),
        ],
        Expanded(child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
          Text(title, style: T.body),
          if (sub != null) Padding(padding: const EdgeInsets.only(top: 2), child: Text(sub!, style: T.sub.copyWith(fontSize: 12))),
        ])),
        if (trailing != null) trailing!,
        if (onTap != null && trailing == null) const Icon(CupertinoIcons.chevron_right, size: 14, color: P.label3),
      ]),
    );
    return onTap == null ? w : Pressable(onTap: onTap, scale: .985, child: w);
  }
}

// ------------------------------------------------------------------ controls
class SwitchRow extends StatelessWidget {
  final String title;
  final String? sub;
  final bool value;
  final ValueChanged<bool> onChanged;
  final IconData? icon;
  final Color iconColor;
  const SwitchRow({super.key, required this.title, this.sub, required this.value, required this.onChanged, this.icon, this.iconColor = P.blue});
  @override
  Widget build(BuildContext context) => RowTile(
        title: title, sub: sub, icon: icon, iconColor: iconColor,
        trailing: CupertinoSwitch(value: value, activeTrackColor: P.green, onChanged: (v) { HapticFeedback.selectionClick(); onChanged(v); }),
      );
}

class SliderRow extends StatelessWidget {
  final String title, valueText;
  final double value, min, max;
  final ValueChanged<double> onChanged;
  const SliderRow({super.key, required this.title, required this.valueText, required this.value, required this.min, required this.max, required this.onChanged});
  @override
  Widget build(BuildContext context) => Cell(
        pad: const EdgeInsets.fromLTRB(16, 12, 16, 6),
        child: Column(children: [
          Row(children: [Expanded(child: Text(title, style: T.body)), Text(valueText, style: T.num(15, c: P.label2, w: FontWeight.w500))]),
          CupertinoSlider(value: value.clamp(min, max), min: min, max: max, activeColor: P.blue, thumbColor: CupertinoColors.white, onChanged: onChanged),
        ]),
      );
}

enum BtnStyle { filled, tinted, plain }

class Btn extends StatelessWidget {
  final String label;
  final IconData? icon;
  final Color color;
  final BtnStyle style;
  final VoidCallback? onTap;
  final bool expand;
  const Btn(this.label, {super.key, this.icon, this.color = P.blue, this.style = BtnStyle.filled, this.onTap, this.expand = true});
  @override
  Widget build(BuildContext context) {
    final fg = style == BtnStyle.filled ? CupertinoColors.white : color;
    final bg = style == BtnStyle.filled ? color : style == BtnStyle.tinted ? color.withValues(alpha: .16) : const Color(0x00000000);
    return Pressable(
      onTap: onTap,
      child: DecoratedBox(
        decoration: ShapeDecoration(color: onTap == null ? bg.withValues(alpha: .4) : bg, shape: sq(16)),
        child: Padding(
          padding: const EdgeInsets.symmetric(horizontal: 18, vertical: 14),
          child: Row(mainAxisSize: expand ? MainAxisSize.max : MainAxisSize.min, mainAxisAlignment: MainAxisAlignment.center, children: [
            if (icon != null) ...[Icon(icon, size: 18, color: fg), const SizedBox(width: 8)],
            Flexible(child: Text(label, style: T.headline.copyWith(color: fg, fontSize: 15), textAlign: TextAlign.center)),
          ]),
        ),
      ),
    );
  }
}

/// Segmented control with a spring-driven thumb.
class Seg extends StatelessWidget {
  final List<String> items;
  final int index;
  final ValueChanged<int> onChanged;
  const Seg({super.key, required this.items, required this.index, required this.onChanged});
  @override
  Widget build(BuildContext context) => LayoutBuilder(builder: (ctx, bc) {
        final w = (bc.maxWidth - 4) / items.length;
        return DecoratedBox(
          decoration: ShapeDecoration(color: const Color(0x66000000), shape: sq(12, side: const BorderSide(color: Color(0x1AFFFFFF), width: .5))),
          child: Padding(
            padding: const EdgeInsets.all(2),
            child: SizedBox(
              height: 32,
              child: Stack(children: [
                SpringBuilder(value: index.toDouble(), response: .34, builder: (_, v) => Positioned(left: v * w, width: w, top: 0, bottom: 0, child: DecoratedBox(decoration: ShapeDecoration(color: const Color(0x4DFFFFFF), shape: sq(10))))),
                Row(children: [
                  for (var i = 0; i < items.length; i++)
                    Expanded(child: GestureDetector(behavior: HitTestBehavior.opaque, onTap: () { if (i != index) { HapticFeedback.selectionClick(); onChanged(i); } },
                        child: Center(child: Text(items[i], style: T.caption.copyWith(fontSize: 12, fontWeight: FontWeight.w600, color: i == index ? P.label : P.label2))))),
                ]),
              ]),
            ),
          ),
        );
      });
}

/// Small toggle chip (layers).
class ChipBtn extends StatelessWidget {
  final String label;
  final bool on;
  final VoidCallback onTap;
  final Color color;
  const ChipBtn(this.label, this.on, this.onTap, {super.key, this.color = P.blue});
  @override
  Widget build(BuildContext context) => Pressable(
        onTap: onTap,
        child: DecoratedBox(
          decoration: ShapeDecoration(color: on ? color.withValues(alpha: .28) : const Color(0x1FFFFFFF), shape: sq(12, side: BorderSide(color: on ? color.withValues(alpha: .7) : const Color(0x14FFFFFF), width: .6))),
          child: Padding(padding: const EdgeInsets.symmetric(horizontal: 13, vertical: 8), child: Text(label, style: T.caption.copyWith(fontSize: 12.5, fontWeight: FontWeight.w600, color: on ? P.label : P.label2))),
        ),
      );
}

// ------------------------------------------------------------------ page scaffold: large title that collapses into a glass bar
class AppPage extends StatefulWidget {
  final String title;
  final Widget? trailing;
  final List<Widget> children;
  const AppPage({super.key, required this.title, required this.children, this.trailing});
  @override
  State<AppPage> createState() => _PageState();
}

class _PageState extends State<AppPage> {
  final sc = ScrollController();
  @override
  void dispose() { sc.dispose(); super.dispose(); }
  @override
  Widget build(BuildContext context) {
    final top = MediaQuery.paddingOf(context).top;
    return Stack(children: [
      ListView(
        controller: sc,
        physics: const BouncingScrollPhysics(parent: AlwaysScrollableScrollPhysics()),
        padding: EdgeInsets.fromLTRB(16, top + 54, 16, 130),
        children: [
          Padding(padding: const EdgeInsets.fromLTRB(4, 0, 4, 18), child: Row(children: [Expanded(child: Text(widget.title, style: T.largeTitle)), if (widget.trailing != null) widget.trailing!])),
          ...widget.children,
        ],
      ),
      // scroll-edge effect: no hairline, content fades under translucent chrome
      Positioned(left: 0, right: 0, top: 0, child: AnimatedBuilder(
        animation: sc,
        builder: (_, __) {
          final o = sc.hasClients ? ((sc.offset - 24) / 30).clamp(0.0, 1.0) : 0.0;
          return IgnorePointer(child: Opacity(opacity: o, child: ClipRect(child: BackdropFilter(
            filter: ui.ImageFilter.blur(sigmaX: 22, sigmaY: 22),
            child: Container(
              height: top + 48,
              decoration: const BoxDecoration(gradient: LinearGradient(begin: Alignment.topCenter, end: Alignment.bottomCenter, colors: [Color(0xE6000000), Color(0x99000000)])),
              alignment: Alignment.bottomCenter,
              padding: const EdgeInsets.only(bottom: 12),
              child: Text(widget.title, style: T.headline),
            ),
          ))));
        },
      )),
    ]);
  }
}
