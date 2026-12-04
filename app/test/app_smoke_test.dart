import 'package:bkl_app/app.dart';
import 'package:bkl_app/core/api/api_client.dart';
import 'package:bkl_app/core/map_access.dart';
import 'package:bkl_app/core/session.dart';
import 'package:bkl_app/core/providers.dart';

import 'package:flutter/cupertino.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

class SignedInSession extends SessionController {
  @override
  Future<String?> build() async => 'test-token';
}

class BindFailApi extends ApiClient {
  @override
  Future<DeviceView> bindDevice(
          {required String deviceId,
          required String claimCode,
          String? label}) async =>
      throw ApiException('绑定失败测试');
}

Future<void> _pumpApp(WidgetTester tester,
    {Size size = const Size(1080, 2400),
    double textScale = 1,
    List<Override> overrides = const []}) async {
  tester.platformDispatcher.textScaleFactorTestValue = textScale;
  addTearDown(tester.platformDispatcher.clearTextScaleFactorTestValue);
  tester.view.physicalSize = size;
  tester.view.devicePixelRatio = 1.0;
  addTearDown(tester.view.resetPhysicalSize);
  addTearDown(tester.view.resetDevicePixelRatio);

  final messenger =
      TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger;
  messenger.setMockMethodCallHandler(SystemChannels.platform_views,
      (call) async {
    final arguments = call.arguments as Map;
    return switch (call.method) {
      'create' => arguments['hybrid'] == true ? null : arguments['id'],
      'resize' => {'width': arguments['width'], 'height': arguments['height']},
      _ => null,
    };
  });
  addTearDown(() =>
      messenger.setMockMethodCallHandler(SystemChannels.platform_views, null));
  await tester.pumpWidget(ProviderScope(overrides: [
    mapAccessProvider.overrideWith((ref) async => MapAccess.ready),
    sessionProvider.overrideWith(SignedInSession.new),
    devicesProvider.overrideWith((ref) async => []),
    ...overrides,
  ], child: const BklApp()));
  await tester.pumpAndSettle();
}

Finder _tab(String label) => find.descendant(
    of: find.byType(CupertinoTabBar), matching: find.text(label));

void main() {
  testWidgets('面板标题与标签同名，各档位字号与对齐一致', (tester) async {
    await _pumpApp(tester);
    final sheet = tester.widget<DraggableScrollableSheet>(
        find.byType(DraggableScrollableSheet));
    final controller = sheet.controller!;
    expect(find.text('我的车'), findsNWidgets(2));
    final heading = find.text('我的车').first;
    final style = tester.widget<Text>(heading).style;
    final left = tester.getTopLeft(heading).dx;
    for (final extent in [sheet.minChildSize, .5, .94]) {
      controller.jumpTo(extent);
      await tester.pumpAndSettle();
      expect(tester.widget<Text>(heading).style, style);
      expect(tester.getTopLeft(heading).dx, left);
      expect(heading.hitTestable(), findsOneWidget);
      expect(_tab('我的车').hitTestable(), findsOneWidget);
      expect(tester.takeException(), isNull);
    }
    for (final tab in ['骑行记录', '设置']) {
      await tester.tap(_tab(tab));
      await tester.pumpAndSettle();
      expect(find.text(tab), findsNWidgets(2));
      final title = find.text(tab).first;
      expect(tester.widget<Text>(title).style, style);
      expect(tester.getTopLeft(title).dx, left);
      expect(controller.size, closeTo(.94, .01));
    }
  });
  for (final size in [const Size(360, 640), const Size(640, 360)]) {
    testWidgets('布局适应 $size 和两倍字号', (tester) async {
      await _pumpApp(tester, size: size, textScale: 2);
      for (final tab in ['设置', '骑行记录', '我的车']) {
        await tester.tap(_tab(tab));
        await tester.pumpAndSettle();
        expect(tester.takeException(), isNull);
      }
      final handle = find.byWidgetPredicate((widget) =>
          widget is Semantics && widget.properties.label == '展开或收起面板');
      await tester.tap(handle);
      await tester.pumpAndSettle();
      expect(tester.takeException(), isNull);
    });
  }

  testWidgets('面板把手上拉展开，导航切换后仍可收起', (tester) async {
    await _pumpApp(tester);
    final sheet = tester
        .widget<DraggableScrollableSheet>(find.byType(DraggableScrollableSheet))
        .controller!;
    expect(sheet.size, closeTo(.5, .01));
    final handle = find.byWidgetPredicate((widget) =>
        widget is Semantics && widget.properties.label == '展开或收起面板');
    await tester.drag(handle, const Offset(0, -900));
    await tester.pumpAndSettle();
    expect(sheet.size, closeTo(.94, .01));
    await tester.tap(_tab('设置'));
    await tester.pumpAndSettle();
    await tester.tap(handle);
    await tester.pumpAndSettle();
    expect(sheet.size, closeTo(.5, .01));
    expect(tester.takeException(), isNull);
  });

  testWidgets('一级 tab、绑定入口与返回可用', (tester) async {
    await _pumpApp(tester);

    expect(find.text('我的车'), findsNWidgets(2));
    expect(_tab('我的车'), findsOneWidget);
    expect(_tab('骑行记录'), findsOneWidget);
    expect(_tab('设置'), findsOneWidget);

    await tester.tap(_tab('设置'));
    await tester.pumpAndSettle();
    expect(find.text('退出登录'), findsOneWidget);

    await tester.tap(_tab('我的车'));
    await tester.pumpAndSettle();
    expect(find.text('我的车'), findsNWidgets(2));

    await tester.tap(find.byWidgetPredicate(
        (widget) => widget is Icon && widget.semanticLabel == '绑定设备'));
    await tester.pumpAndSettle();
    expect(find.text('添加你的车辆'), findsOneWidget);

    final submit = find.widgetWithText(CupertinoButton, '确认绑定');
    expect(tester.widget<CupertinoButton>(submit).onPressed, isNull);

    await tester.enterText(
      find.byType(CupertinoTextField).at(0),
      'BKL-2026-000123',
    );
    await tester.enterText(
      find.byType(CupertinoTextField).at(1),
      'ABCDEFGHJKLMNPQR',
    );
    await tester.pump();
    expect(tester.widget<CupertinoButton>(submit).onPressed, isNotNull);

    await tester.tap(find.byWidgetPredicate(
        (widget) => widget is Icon && widget.semanticLabel == '关闭'));
    await tester.pumpAndSettle();
    expect(find.text('我的车'), findsNWidgets(2));
  });

  testWidgets('深色模式下可渲染一级页面', (tester) async {
    tester.platformDispatcher.platformBrightnessTestValue = Brightness.dark;
    addTearDown(tester.platformDispatcher.clearPlatformBrightnessTestValue);

    await _pumpApp(tester);

    expect(find.text('我的车'), findsNWidgets(2));
    await tester.tap(_tab('设置'));
    await tester.pumpAndSettle();
    expect(find.text('退出登录'), findsOneWidget);
  });

  testWidgets('绑定失败显示错误并保留输入', (tester) async {
    await _pumpApp(tester, overrides: [
      apiClientProvider.overrideWith((ref) => BindFailApi()),
    ]);
    await tester.tap(find.byWidgetPredicate(
        (widget) => widget is Icon && widget.semanticLabel == '绑定设备'));
    await tester.pumpAndSettle();

    await tester.enterText(
        find.byType(CupertinoTextField).at(0), 'BKL-2026-000123');
    await tester.enterText(
        find.byType(CupertinoTextField).at(1), 'ABCDEFGHJKLMNPQR');
    await tester.pump();
    await tester.tap(find.widgetWithText(CupertinoButton, '确认绑定'));
    await tester.pumpAndSettle();

    expect(find.text('绑定失败测试'), findsOneWidget);
    expect(
        tester
            .widget<CupertinoTextField>(find.byType(CupertinoTextField).at(0))
            .controller!
            .text,
        'BKL-2026-000123');
    expect(
        tester
            .widget<CupertinoTextField>(find.byType(CupertinoTextField).at(1))
            .controller!
            .text,
        'ABCDEFGHJKLMNPQR');
    expect(find.text('添加你的车辆'), findsOneWidget);
  });
}
