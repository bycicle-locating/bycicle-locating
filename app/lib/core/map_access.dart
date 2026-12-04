import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

const mapAccessChannel = MethodChannel('bkl/amap');

enum MapAccess { unavailable, privacyRequired, locationRequired, ready }

final mapAccessProvider = FutureProvider<MapAccess>((ref) async {
  if (kIsWeb || defaultTargetPlatform != TargetPlatform.android) {
    return MapAccess.unavailable;
  }
  final lifecycle = AppLifecycleListener(onResume: ref.invalidateSelf);
  ref.onDispose(lifecycle.dispose);
  try {
    return switch (await mapAccessChannel.invokeMethod<String>('status')) {
      'consent' => MapAccess.privacyRequired,
      'location' => MapAccess.locationRequired,
      'ready' => MapAccess.ready,
      _ => MapAccess.unavailable,
    };
  } on MissingPluginException {
    return MapAccess.unavailable;
  }
});
