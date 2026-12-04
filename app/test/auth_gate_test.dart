import 'package:bkl_app/app.dart';
import 'package:bkl_app/core/map_access.dart';
import 'package:bkl_app/core/router/app_router.dart';
import 'package:bkl_app/core/session.dart';
import 'package:flutter/cupertino.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

class TestSession extends SessionController {
  @override
  Future<String?> build() async => null;

  void signIn() => state = const AsyncData('test');
  void signOut() => state = const AsyncData(null);
}

class RestoredSession extends SessionController {
  @override
  Future<String?> build() async => 'restored-test-session';
}

void main() {
  testWidgets('已有会话缺少定位权限时仍拦在登录页', (tester) async {
    const channel = MethodChannel('bkl/amap');
    final messenger =
        TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger;
    var status = 'location';
    messenger.setMockMethodCallHandler(channel, (_) async => status);
    addTearDown(() => messenger.setMockMethodCallHandler(channel, null));
    final container = ProviderContainer(overrides: [
      sessionProvider.overrideWith(RestoredSession.new),
    ]);
    addTearDown(container.dispose);
    await tester.pumpWidget(UncontrolledProviderScope(
      container: container,
      child: const BklApp(),
    ));
    await tester.pumpAndSettle();

    final router = container.read(appRouterProvider);
    for (final path in ['/map', '/settings']) {
      router.go(path);
      await tester.pumpAndSettle();
      expect(router.routeInformationProvider.value.uri.path, '/login');
      expect(find.text('授权定位'), findsOneWidget);
      expect(find.byType(CupertinoTextField), findsNothing);
    }
    router.go('/bind?d=BKL-2026-000123&c=7QK2M5XJ4TZP6RWN');
    await tester.pumpAndSettle();
    expect(router.routeInformationProvider.value.uri.path, '/login');
    status = 'ready';
    container.invalidate(mapAccessProvider);
    await tester.pumpAndSettle();
    expect(router.routeInformationProvider.value.uri.path, '/bind');
    status = 'location';
    container.invalidate(mapAccessProvider);
    await tester.pumpAndSettle();
    expect(router.routeInformationProvider.value.uri.path, '/login');
  });

  testWidgets('登录页先确认隐私，定位获准后才显示表单', (tester) async {
    const channel = MethodChannel('bkl/amap');
    final messenger =
        TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger;
    var status = 'consent';
    var requests = 0;
    messenger.setMockMethodCallHandler(channel, (call) async {
      switch (call.method) {
        case 'status':
          return status;
        case 'agree':
          status = 'location';
        case 'requestLocation':
          if (++requests == 2) status = 'ready';
      }
      return null;
    });
    addTearDown(() => messenger.setMockMethodCallHandler(channel, null));
    await tester.pumpWidget(ProviderScope(overrides: [
      sessionProvider.overrideWith(TestSession.new),
    ], child: const BklApp()));
    await tester.pumpAndSettle();

    expect(find.byType(CupertinoTextField), findsNothing);
    await tester.tap(find.text('同意隐私说明'));
    await tester.pumpAndSettle();
    expect(find.byType(CupertinoTextField), findsNothing);
    await tester.tap(find.text('授权定位'));
    await tester.pumpAndSettle();
    expect(find.byType(CupertinoTextField), findsNothing);
    await tester.tap(find.text('授权定位'));
    await tester.pumpAndSettle();
    expect(find.byType(CupertinoTextField), findsNWidgets(2));
  });

  testWidgets('高德隐私政策打开失败时提示，并允许重试', (tester) async {
    const sdk = MethodChannel('bkl/amap');
    const launcher = MethodChannel('plugins.flutter.io/url_launcher');
    final messenger =
        TestDefaultBinaryMessengerBinding.instance.defaultBinaryMessenger;
    var open = false;
    messenger.setMockMethodCallHandler(sdk, (_) async => 'consent');
    messenger.setMockMethodCallHandler(launcher, (_) async => open);
    addTearDown(() {
      messenger.setMockMethodCallHandler(sdk, null);
      messenger.setMockMethodCallHandler(launcher, null);
    });
    await tester.pumpWidget(ProviderScope(overrides: [
      sessionProvider.overrideWith(TestSession.new),
    ], child: const BklApp()));
    await tester.pumpAndSettle();

    final link = find.text('查看高德隐私政策');
    final error = find.text('无法打开高德隐私政策，请重试。');
    await tester.tap(link);
    await tester.pumpAndSettle();
    expect(error, findsOneWidget);
    expect(find.byType(CupertinoTextField), findsNothing);

    open = true;
    await tester.tap(link);
    await tester.pumpAndSettle();
    expect(error, findsNothing);
    expect(find.text('同意隐私说明'), findsOneWidget);
  });

  for (final size in [const Size(360, 640), const Size(640, 360)]) {
    testWidgets('登录表单在 $size 大字体和键盘下可操作', (tester) async {
      tester.view.physicalSize = size;
      tester.view.devicePixelRatio = 1;
      tester.platformDispatcher.textScaleFactorTestValue = 2;
      addTearDown(tester.view.resetPhysicalSize);
      addTearDown(tester.view.resetDevicePixelRatio);
      addTearDown(tester.view.resetViewInsets);
      addTearDown(tester.platformDispatcher.clearTextScaleFactorTestValue);
      await tester.pumpWidget(ProviderScope(overrides: [
        mapAccessProvider.overrideWith((ref) async => MapAccess.ready),
        sessionProvider.overrideWith(TestSession.new),
      ], child: const BklApp()));
      await tester.pumpAndSettle();
      final email = find.byType(CupertinoTextField).first;
      await tester.ensureVisible(email);
      await tester.enterText(email, 'layout@example.com');
      tester.view.viewInsets = const FakeViewPadding(bottom: 180);
      await tester.pumpAndSettle();
      final password = find.byType(CupertinoTextField).last;
      await tester.ensureVisible(password);
      await tester.enterText(password, 'layout-password');
      final register = find.text('创建账号');
      await tester.ensureVisible(register);
      await tester.tap(register);
      await tester.pumpAndSettle();
      expect(find.text('已有账号？登录'), findsOneWidget);
      expect(tester.takeException(), isNull);
    });
  }

  testWidgets('未登录时所有业务路由均跳到登录页', (tester) async {
    final container = ProviderContainer(overrides: [
      mapAccessProvider.overrideWith((ref) async => MapAccess.ready),
      sessionProvider.overrideWith(TestSession.new),
    ]);
    addTearDown(container.dispose);
    await tester.pumpWidget(UncontrolledProviderScope(
      container: container,
      child: const BklApp(),
    ));
    await tester.pumpAndSettle();
    final router = container.read(appRouterProvider);
    for (final path in [
      '/map',
      '/rides',
      '/device',
      '/settings',
      '/device/pair'
    ]) {
      router.go(path);
      await tester.pumpAndSettle();
      expect(router.routeInformationProvider.value.uri.path, '/login');
      expect(find.byType(CupertinoTabBar), findsNothing);
      expect(find.byType(CupertinoTextField), findsNWidgets(2));
    }
  });

  testWidgets('绑定深链登录后恢复，退出后回登录页', (tester) async {
    final container = ProviderContainer(overrides: [
      mapAccessProvider.overrideWith((ref) async => MapAccess.ready),
      sessionProvider.overrideWith(TestSession.new),
    ]);
    addTearDown(container.dispose);
    await tester.pumpWidget(UncontrolledProviderScope(
      container: container,
      child: const BklApp(),
    ));
    await tester.pumpAndSettle();
    final router = container.read(appRouterProvider);
    router.go('/bind?d=BKL-2026-000123&c=7QK2M5XJ4TZP6RWN');
    await tester.pumpAndSettle();
    expect(router.routeInformationProvider.value.uri.path, '/login');
    final session = container.read(sessionProvider.notifier) as TestSession;
    session.signIn();
    await tester.pumpAndSettle();
    expect(router.routeInformationProvider.value.uri.path, '/bind');
    expect(
        tester
            .widget<CupertinoTextField>(find.byType(CupertinoTextField).first)
            .controller!
            .text,
        'BKL-2026-000123');
    session.signOut();
    await tester.pumpAndSettle();
    expect(router.routeInformationProvider.value.uri.path, '/login');
    expect(find.text('确认绑定'), findsNothing);
  });
}
