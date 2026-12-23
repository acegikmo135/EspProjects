import 'package:flutter/material.dart';

// ------------------------------------------------------------------ Material 3 (dark) tones, seed 0xFF0061A4
class P {
  static const bg = Color(0xFF101418);
  static const grouped = Color(0xFF1C2024);
  static const grouped2 = Color(0xFF262A2F);
  static const sep = Color(0xFF43474E);
  static const label = Color(0xFFE0E2E8);
  static const label2 = Color(0xFFC3C7CF);
  static const label3 = Color(0xFF8D9199);
  static const blue = Color(0xFFA5C8FF);
  static const onBlue = Color(0xFF00315E);
  static const green = Color(0xFF6DD58C);
  static const red = Color(0xFFFF8A80);
  static const orange = Color(0xFFFFB74D);
  static const yellow = Color(0xFFFFE082);
  static const purple = Color(0xFFD0BCFF);
  static const teal = Color(0xFF80DEEA);
}

ThemeData buildTheme() {
  final cs = ColorScheme.fromSeed(seedColor: const Color(0xFF0061A4), brightness: Brightness.dark).copyWith(
    surface: P.bg, surfaceContainer: P.grouped, surfaceContainerHigh: P.grouped2, primary: P.blue, onPrimary: P.onBlue,
  );
  return ThemeData(
    useMaterial3: true, colorScheme: cs, scaffoldBackgroundColor: P.bg,
    splashFactory: InkSparkle.splashFactory,
    appBarTheme: const AppBarTheme(backgroundColor: P.bg, surfaceTintColor: Colors.transparent, scrolledUnderElevation: 0),
    navigationBarTheme: NavigationBarThemeData(backgroundColor: P.grouped, surfaceTintColor: Colors.transparent, indicatorShape: sq(16), height: 68),
    snackBarTheme: SnackBarThemeData(behavior: SnackBarBehavior.floating, shape: sq(16)),
    dialogTheme: DialogThemeData(shape: sq(28), backgroundColor: P.grouped2),
    segmentedButtonTheme: SegmentedButtonThemeData(style: ButtonStyle(shape: WidgetStatePropertyAll(sq(14)), visualDensity: VisualDensity.compact)),
  );
}

// ------------------------------------------------------------------ type (M3 scale, system font)
class T {
  static const _tab = [FontFeature.tabularFigures()];
  static const largeTitle = TextStyle(fontSize: 32, fontWeight: FontWeight.w500, height: 1.15, color: P.label);
  static const title = TextStyle(fontSize: 22, fontWeight: FontWeight.w500, height: 1.2, color: P.label);
  static const headline = TextStyle(fontSize: 16, fontWeight: FontWeight.w600, letterSpacing: .15, height: 1.3, color: P.label);
  static const body = TextStyle(fontSize: 16, fontWeight: FontWeight.w400, letterSpacing: .4, height: 1.35, color: P.label);
  static const sub = TextStyle(fontSize: 14, fontWeight: FontWeight.w400, letterSpacing: .25, height: 1.35, color: P.label2);
  static const caption = TextStyle(fontSize: 12, fontWeight: FontWeight.w500, letterSpacing: .4, height: 1.3, color: P.label2);
  static const overline = TextStyle(fontSize: 12, fontWeight: FontWeight.w600, letterSpacing: .8, height: 1.3, color: P.blue);
  static TextStyle num(double size, {Color c = P.label, FontWeight w = FontWeight.w500}) =>
      TextStyle(fontSize: size, fontWeight: w, height: 1.1, color: c, fontFeatures: _tab);
}

/// Continuous-corner (squircle) shape.
RoundedSuperellipseBorder sq(double r, {BorderSide side = BorderSide.none}) => RoundedSuperellipseBorder(borderRadius: BorderRadius.circular(r), side: side);

bool reduceMotion(BuildContext c) => MediaQuery.maybeDisableAnimationsOf(c) ?? false;

/// Rebuilds from [listenable] only while [active]; hidden tabs keep their last frame and cost nothing.
class ActiveBuilder extends StatefulWidget {
  final Listenable listenable;
  final bool active;
  final WidgetBuilder builder;
  const ActiveBuilder({super.key, required this.listenable, required this.builder, this.active = true});
  @override
  State<ActiveBuilder> createState() => _ActiveBuilderState();
}

class _ActiveBuilderState extends State<ActiveBuilder> {
  Widget? last;
  @override
  void initState() { super.initState(); widget.listenable.addListener(_on); }
  @override
  void didUpdateWidget(ActiveBuilder o) {
    super.didUpdateWidget(o);
    if (o.listenable != widget.listenable) { o.listenable.removeListener(_on); widget.listenable.addListener(_on); }
  }
  @override
  void dispose() { widget.listenable.removeListener(_on); super.dispose(); }
  void _on() { if (widget.active && mounted) setState(() {}); }
  @override
  Widget build(BuildContext context) {
    if (!widget.active && last != null) return last!;
    return last = RepaintBoundary(child: widget.builder(context));
  }
}

/// Tap target with a Material ink response.
class Pressable extends StatelessWidget {
  final Widget child;
  final VoidCallback? onTap;
  const Pressable({super.key, required this.child, this.onTap, double scale = 1, bool haptic = true});
  @override
  Widget build(BuildContext context) => InkWell(onTap: onTap, customBorder: sq(14), child: child);
}

/// Floating surface (used over the 3D view): opaque-ish tonal surface, no blur (blur is the main source of dropped frames).
class Glass extends StatelessWidget {
  final Widget child;
  final double radius;
  final EdgeInsets padding;
  const Glass({super.key, required this.child, this.radius = 24, this.padding = EdgeInsets.zero, double blur = 0, Color? tint});
  @override
  Widget build(BuildContext context) => Material(
        color: P.grouped2.withValues(alpha: .93), elevation: 3, shadowColor: Colors.black, shape: sq(radius), clipBehavior: Clip.antiAlias,
        child: Padding(padding: padding, child: child),
      );
}

/// Inset-grouped list in a tonal container.
class Group extends StatelessWidget {
  final String? header, footer;
  final List<Widget> children;
  const Group({super.key, this.header, this.footer, required this.children});
  @override
  Widget build(BuildContext context) {
    final rows = <Widget>[];
    for (var i = 0; i < children.length; i++) {
      rows.add(children[i]);
      if (i < children.length - 1) rows.add(const Divider(height: 1, thickness: .6, indent: 16, endIndent: 16, color: P.sep));
    }
    return Padding(
      padding: const EdgeInsets.only(bottom: 20),
      child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
        if (header != null) Padding(padding: const EdgeInsets.fromLTRB(16, 0, 16, 8), child: Text(header!, style: T.overline)),
        Material(color: P.grouped, shape: sq(24), clipBehavior: Clip.antiAlias, child: Column(children: rows)),
        if (footer != null) Padding(padding: const EdgeInsets.fromLTRB(16, 8, 16, 0), child: Text(footer!, style: T.caption.copyWith(color: P.label3))),
      ]),
    );
  }
}

class Cell extends StatelessWidget {
  final Widget child;
  final EdgeInsets pad;
  const Cell({super.key, required this.child, this.pad = const EdgeInsets.fromLTRB(16, 12, 16, 12)});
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
          Container(width: 40, height: 40, decoration: ShapeDecoration(color: iconColor.withValues(alpha: .16), shape: sq(14)), child: Icon(icon, size: 22, color: iconColor)),
          const SizedBox(width: 14),
        ],
        Expanded(child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
          Text(title, style: T.body),
          if (sub != null) Padding(padding: const EdgeInsets.only(top: 2), child: Text(sub!, style: T.sub.copyWith(fontSize: 13))),
        ])),
        if (trailing != null) trailing!,
        if (onTap != null && trailing == null) const Icon(Icons.chevron_right_rounded, size: 22, color: P.label3),
      ]),
    );
    return onTap == null ? w : InkWell(onTap: onTap, child: w);
  }
}

class SwitchRow extends StatelessWidget {
  final String title;
  final String? sub;
  final bool value;
  final ValueChanged<bool> onChanged;
  final IconData? icon;
  final Color iconColor;
  const SwitchRow({super.key, required this.title, this.sub, required this.value, required this.onChanged, this.icon, this.iconColor = P.blue});
  @override
  Widget build(BuildContext context) => InkWell(
        onTap: () => onChanged(!value),
        child: RowTile(title: title, sub: sub, icon: icon, iconColor: iconColor, trailing: Switch(value: value, onChanged: onChanged)),
      );
}

class SliderRow extends StatelessWidget {
  final String title, valueText;
  final double value, min, max;
  final ValueChanged<double> onChanged;
  const SliderRow({super.key, required this.title, required this.valueText, required this.value, required this.min, required this.max, required this.onChanged});
  @override
  Widget build(BuildContext context) => Cell(
        pad: const EdgeInsets.fromLTRB(16, 10, 16, 2),
        child: Column(children: [
          Row(children: [Expanded(child: Text(title, style: T.body)), Text(valueText, style: T.num(15, c: P.blue))]),
          Slider(value: value.clamp(min, max), min: min, max: max, onChanged: onChanged),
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
    final size = Size(expand ? double.infinity : 0, 50);
    final st = switch (style) {
      BtnStyle.filled => FilledButton.styleFrom(backgroundColor: color, foregroundColor: color == P.blue ? P.onBlue : const Color(0xFF1B1B1F), shape: sq(18), minimumSize: size),
      BtnStyle.tinted => FilledButton.styleFrom(backgroundColor: color.withValues(alpha: .16), foregroundColor: color, shape: sq(18), minimumSize: size),
      BtnStyle.plain => FilledButton.styleFrom(backgroundColor: Colors.transparent, foregroundColor: color, shape: sq(18), minimumSize: size),
    };
    final t = Text(label, textAlign: TextAlign.center, style: const TextStyle(fontWeight: FontWeight.w600, fontSize: 15));
    return icon == null ? FilledButton(onPressed: onTap, style: st, child: t) : FilledButton.icon(onPressed: onTap, style: st, icon: Icon(icon, size: 20), label: t);
  }
}

/// M3 segmented button, full width.
class Seg extends StatelessWidget {
  final List<String> items;
  final int index;
  final ValueChanged<int> onChanged;
  const Seg({super.key, required this.items, required this.index, required this.onChanged});
  @override
  Widget build(BuildContext context) => SegmentedButton<int>(
        segments: [for (var i = 0; i < items.length; i++) ButtonSegment(value: i, label: Text(items[i], maxLines: 1, overflow: TextOverflow.fade, softWrap: false, style: const TextStyle(fontSize: 12.5)))],
        selected: {index}, showSelectedIcon: false, expandedInsets: EdgeInsets.zero,
        onSelectionChanged: (s) => onChanged(s.first),
      );
}

class ChipBtn extends StatelessWidget {
  final String label;
  final bool on;
  final VoidCallback onTap;
  final Color color;
  const ChipBtn(this.label, this.on, this.onTap, {super.key, this.color = P.blue});
  @override
  Widget build(BuildContext context) => FilterChip(
        label: Text(label), selected: on, onSelected: (_) => onTap(), showCheckmark: false, shape: sq(12),
        selectedColor: color.withValues(alpha: .25), backgroundColor: P.grouped2, side: BorderSide(color: on ? color.withValues(alpha: .7) : P.sep, width: .8),
        labelStyle: TextStyle(fontSize: 13, fontWeight: FontWeight.w600, color: on ? P.label : P.label2),
      );
}

/// Page with the standard M3 large collapsing app bar.
class AppPage extends StatelessWidget {
  final String title;
  final Widget? trailing;
  final List<Widget> children;
  const AppPage({super.key, required this.title, required this.children, this.trailing});
  @override
  Widget build(BuildContext context) => CustomScrollView(
        slivers: [
          SliverAppBar.large(title: Text(title), actions: [if (trailing != null) trailing!], backgroundColor: P.bg, surfaceTintColor: Colors.transparent),
          SliverPadding(padding: const EdgeInsets.fromLTRB(16, 4, 16, 24), sliver: SliverList(delegate: SliverChildListDelegate(children))),
        ],
      );
}
