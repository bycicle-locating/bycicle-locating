import 'package:flutter/cupertino.dart';
import 'package:flutter/material.dart' show Icons;
import 'package:go_router/go_router.dart';
import '../theme/app_surface.dart';

class PanelScrollScope extends InheritedWidget {
  const PanelScrollScope(
      {super.key,
      required this.controller,
      required this.activeIndex,
      required this.showVehicleDetails,
      required super.child});
  final ScrollController controller;
  final int activeIndex;
  final bool showVehicleDetails;
  static ScrollController? of(BuildContext context, int index) {
    final scope =
        context.dependOnInheritedWidgetOfExactType<PanelScrollScope>();
    return scope?.activeIndex == index ? scope?.controller : null;
  }

  static bool isActive(BuildContext context, int index) {
    final scope =
        context.dependOnInheritedWidgetOfExactType<PanelScrollScope>();
    return scope == null ||
        (scope.activeIndex == index && !scope.showVehicleDetails);
  }

  @override
  bool updateShouldNotify(PanelScrollScope oldWidget) =>
      controller != oldWidget.controller ||
      activeIndex != oldWidget.activeIndex ||
      showVehicleDetails != oldWidget.showVehicleDetails;
}

class MainShell extends StatefulWidget {
  const MainShell({
    super.key,
    required this.navigationShell,
    required this.showVehicleDetails,
    required this.mapBackground,
  });
  final StatefulNavigationShell navigationShell;
  final bool showVehicleDetails;
  final Widget Function(
      bool focusVehicle, ValueGetter<double> readCameraCenterY) mapBackground;
  @override
  State<MainShell> createState() => _MainShellState();
}

class _MainShellState extends State<MainShell> {
  static const _tabs = [
    BottomNavigationBarItem(icon: Icon(Icons.pedal_bike), label: '我的车'),
    BottomNavigationBarItem(icon: Icon(CupertinoIcons.clock), label: '骑行记录'),
    BottomNavigationBarItem(icon: Icon(CupertinoIcons.gear), label: '设置'),
  ];

  final _sheet = DraggableScrollableController();
  late bool _focusVehicle = widget.showVehicleDetails;
  double _dragStartY = 0;
  double _dragStartSize = .5;

  @override
  void didUpdateWidget(covariant MainShell oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (widget.navigationShell.currentIndex == 0) {
      _focusVehicle = widget.showVehicleDetails;
    }
  }

  @override
  void dispose() {
    _sheet.dispose();
    super.dispose();
  }

  void _toggle(double middle, double expanded) {
    if (!_sheet.isAttached) return;
    final target = _sheet.size > (middle + expanded) / 2 ? middle : expanded;
    _sheet.animateTo(target,
        duration: MediaQuery.disableAnimationsOf(context)
            ? Duration.zero
            : const Duration(milliseconds: 300),
        curve: Curves.easeOutCubic);
  }

  @override
  Widget build(BuildContext context) {
    final dark = CupertinoTheme.brightnessOf(context) == Brightness.dark;
    final insets = MediaQuery.paddingOf(context);
    final currentIndex = widget.navigationShell.currentIndex;
    return CupertinoPageScaffold(
      child: LayoutBuilder(builder: (context, constraints) {
        final safeHeight = constraints.maxHeight - insets.vertical;
        final sheetHeight = (safeHeight - 16).clamp(1.0, double.infinity);
        final textScale = MediaQuery.textScalerOf(context).scale(22) / 22;
        final compact =
            safeHeight < 600 || MediaQuery.textScalerOf(context).scale(17) > 24;
        final collapsed = ((89 + 56 * textScale) / sheetHeight).clamp(.10, .70);
        // 除面板上方 8 dp 间距外，再为 52 dp 地图标记保留净高。
        final expanded = (1 - 52 / sheetHeight).clamp(collapsed, .94);
        final middle = .50.clamp(collapsed, expanded);
        final initialSize = compact ? expanded : middle;
        final snapSizes = [
          collapsed,
          if (middle > collapsed && middle < expanded) middle,
          if (expanded > collapsed) expanded,
        ];
        return Stack(children: [
          Positioned.fill(
              child: DecoratedBox(
                  decoration: BoxDecoration(
            gradient: LinearGradient(
                begin: Alignment.topLeft,
                end: Alignment.bottomRight,
                colors: dark
                    ? const [
                        Color(0xFF172C2C),
                        Color(0xFF12191F),
                        Color(0xFF273036)
                      ]
                    : const [
                        Color(0xFFDDEAE6),
                        Color(0xFFE9EEF0),
                        Color(0xFFC9D8D4)
                      ]),
          ))),
          Positioned.fill(
            child: widget.mapBackground(_focusVehicle, () {
              final extent = _sheet.isAttached
                  ? _sheet.size.clamp(collapsed, expanded)
                  : initialSize;
              final exposedHeight = 8 + sheetHeight * (1 - extent);
              return insets.top + exposedHeight / 2;
            }),
          ),
          SafeArea(
              child: Padding(
                  padding: const EdgeInsets.fromLTRB(12, 8, 12, 8),
                  child: DraggableScrollableSheet(
                    controller: _sheet,
                    initialChildSize: initialSize,
                    minChildSize: collapsed,
                    maxChildSize: expanded,
                    snap: true,
                    snapAnimationDuration: const Duration(milliseconds: 300),
                    snapSizes: snapSizes,
                    builder: (context, scrollController) => AppSurface(
                        glass: true,
                        radius: 32,
                        child: Column(children: [
                          Semantics(
                              button: true,
                              label: '展开或收起面板',
                              child: GestureDetector(
                                  behavior: HitTestBehavior.opaque,
                                  onTap: () => _toggle(middle, expanded),
                                  onVerticalDragStart: (details) {
                                    _dragStartY = details.globalPosition.dy;
                                    _dragStartSize = _sheet.isAttached
                                        ? _sheet.size
                                        : initialSize;
                                  },
                                  onVerticalDragUpdate: (details) {
                                    if (_sheet.isAttached) {
                                      _sheet.jumpTo((_dragStartSize -
                                              (details.globalPosition.dy -
                                                      _dragStartY) /
                                                  sheetHeight)
                                          .clamp(collapsed, expanded));
                                    }
                                  },
                                  onVerticalDragEnd: (_) {
                                    if (!_sheet.isAttached) return;
                                    final size = _sheet.size;
                                    final target = snapSizes.reduce((a, b) =>
                                        (a - size).abs() <= (b - size).abs()
                                            ? a
                                            : b);
                                    _sheet.animateTo(target,
                                        duration: MediaQuery
                                                .disableAnimationsOf(context)
                                            ? Duration.zero
                                            : const Duration(milliseconds: 300),
                                        curve: Curves.easeOutCubic);
                                  },
                                  child: SizedBox(
                                      height: 28,
                                      width: double.infinity,
                                      child: Center(
                                          child: Container(
                                              width: 36,
                                              height: 5,
                                              decoration: BoxDecoration(
                                                  color: CupertinoColors
                                                      .systemGrey3
                                                      .resolveFrom(context),
                                                  borderRadius:
                                                      BorderRadius.circular(
                                                          3))))))),
                          Padding(
                            padding: const EdgeInsets.symmetric(horizontal: 20),
                            child: SizedBox(
                              height: 56 * textScale,
                              child: Row(children: [
                                if (widget.showVehicleDetails)
                                  CupertinoButton(
                                    padding: EdgeInsets.zero,
                                    onPressed: () => context.pop(),
                                    child: const Icon(
                                        CupertinoIcons.chevron_back,
                                        semanticLabel: '返回车辆列表'),
                                  ),
                                Expanded(
                                    child: Text(
                                        widget.showVehicleDetails
                                            ? '车辆管理'
                                            : _tabs[currentIndex].label!,
                                        style: const TextStyle(
                                            fontSize: 22,
                                            height: 1.25,
                                            fontWeight: FontWeight.w600))),
                                if (currentIndex == 0 &&
                                    !widget.showVehicleDetails)
                                  CupertinoButton(
                                      padding: const EdgeInsets.all(12),
                                      onPressed: () =>
                                          context.push('/device/pair'),
                                      child: const Icon(CupertinoIcons.plus,
                                          size: 24, semanticLabel: '绑定设备')),
                              ]),
                            ),
                          ),
                          Expanded(
                              child: ClipRect(
                                  child: PanelScrollScope(
                                      activeIndex: currentIndex,
                                      showVehicleDetails:
                                          widget.showVehicleDetails,
                                      controller: scrollController,
                                      child: widget.navigationShell))),
                          Container(
                              height: .5,
                              color: CupertinoColors.separator
                                  .resolveFrom(context)),
                          CupertinoTabBar(
                            height: 60,
                            backgroundColor: CupertinoColors.transparent,
                            border: null,
                            currentIndex: currentIndex,
                            onTap: (index) =>
                                widget.navigationShell.goBranch(index),
                            items: _tabs,
                          ),
                        ])),
                  ))),
        ]);
      }),
    );
  }
}
