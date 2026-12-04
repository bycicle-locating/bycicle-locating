# app

Flutter 手机端。架构约定为 **Riverpod + feature-first**。

新增或修改界面前必读 [App 视觉与交互规范](../docs/app-design-system.md)：统一设计令牌、亚克力材质、可展开底部面板、共享组件及视觉验收要求。现有页面尚未全面迁移，不应将旧页面的局部样式作为新设计基准。

> **验证状态**：✅ Flutter 3.47.9 下通过 `flutter analyze`（0 issue）、`flutter test`、
> `dart format --set-exit-if-changed`；`flutter build apk --debug` 通过。模拟器完成公网注册、登录、会话恢复、绑定与解绑闭环。
>
> ✅ **Android 平台工程已生成**（`android/`，applicationId `top.byciclelocating.app`），可直接构建 debug APK。
> **iOS 尚未生成**；需要时执行（先把 `<org>` 换成自己的反向域名，`com.example` 之后很难改）：

```bash
cd app
flutter create --platforms=ios --org <你的域名> --project-name bkl_app .
```

`lib/` 与 `test/` 不受影响（已存在不会被覆盖）。

## 当前状态

| 部分 | 状态 |
|---|---|
| 路由（含 `/bind?d=&c=` 深链） | ✅ |
| `core/api`（dio 封装、错误归一化） | ✅ |
| `core/nfc` 的 `BindTagParser` | ✅ 有单测 |
| `core/ble` / `core/nfc` 插件接入 | ⛔ 接口 + 桩（M1） |
| 地图 | Android 高德地图。默认以手机定位为中心，车辆详情显示所选车辆的位置和最近 24 小时轨迹 |
| 骑行列表 | ⛔ 占位页 |
| 登录 / JWT / 会话恢复 | ✅ 安全存储 + 过期处理 |
| 车辆绑定、列表、解绑 | ✅ 接入公网 API |
| 视觉规范与共享组件 | ✅ `docs/app-design-system.md`、`core/theme` |
| `android/` 平台工程 | ✅ 可构建 debug APK（applicationId `top.byciclelocating.app`） |
| `ios/` 平台工程 | ⛔ 待生成（见上） |

## 命令

```bash
flutter pub get
flutter analyze                    # 必须 0 issue（已验证）
dart format --set-exit-if-changed .
flutter test

# 构建 Android debug APK
flutter build apk --debug

# Android 模拟器连接本机 Compose 的 nginx 入口
flutter run --dart-define=API_BASE_URL=http://10.0.2.2:32525

# Android 真机通过 USB 调试连接本机 Compose
adb -d reverse tcp:32525 tcp:32525
flutter run --dart-define=API_BASE_URL=http://127.0.0.1:32525
```

本地 HTTP 联调使用 Android debug 构建。若更改 Compose 的 `BKL_HTTP_PORT`，同步调整上述端口。公网地址与鉴权见 [部署与联调环境](../docs/deployment.md)。

Android 使用高德地图 SDK。使用包名 `top.byciclelocating.app` 和实际 APK 签名 SHA-1 申请 Android Key，将 `amap.android.key` 写入本机 `android/local.properties`，也可设置环境变量 `AMAP_ANDROID_KEY`。登录或恢复会话进入主界面前，须在登录页确认高德隐私说明，并授权 Android 前台定位。系统提供大致位置时也可继续。

Android 构建会下载并校验[高德官方 3D 地图 SDK](https://lbs.amap.com/api/android-sdk/download) 的 11.3.300 AAR。离线首次构建或官网更新下载包后，可用环境变量 `AMAP_ANDROID_SDK_AAR` 指向同版本的官方 AAR。

高德 SDK 提供地图手势和相机动画。用 `flutter build apk --debug --target-platform android-arm,android-arm64` 构建 ARM 调试包，模拟器需支持 ARM64 翻译。打开车辆详情后，地图会移到车辆的最新有效定位。关闭详情后，地图回到手机定位。车辆定位和轨迹来自 [位置与轨迹接口](../docs/http-api.md#31-最新位置与轨迹)，App 在前台时每 10 秒刷新所选车辆。

## 结构

```
lib/
  main.dart                 ProviderScope 入口
  app.dart                  CupertinoApp.router + 主题
  core/
    env.dart                编译期配置（--dart-define）与近场阈值
    log.dart                日志封装（禁止裸 print）
    providers.dart          ApiClient / BleClient / NfcReader 的注入点
    api/api_client.dart     REST 调用 + DioException → ApiException
    ble/ble_client.dart     BLE 接口与桩实现
    nfc/nfc_reader.dart     NFC 接口 + NDEF URI 解析（纯函数，可测）
    router/app_router.dart  go_router 路由表
    theme/app_theme.dart
  features/
    map/ ride/ device/ auth/ settings/
test/
  bind_tag_parser_test.dart
```

## 分层规则

1. **feature-first**：新功能在 `features/<name>/` 下自成一块，内部可再分
   `data/`（repository、DTO）、`domain/`（模型）、`presentation/`（页面与 provider）。
2. **跨 feature 只经 `core/`**。`features/map` 不许 import `features/ride` 的内部文件。
3. **widget 不发请求**：网络调用只出现在 `data/` 层或 provider 里，页面 watch provider。
4. **单位转换只在展示层**。后端存 m/s，UI 显示 km/h。设备坐标存 WGS-84，高德地图在 Android 展示时转换为 GCJ-02。
5. **不引入代码生成**：骨架阶段模型手写。要做 `freezed`/`json_serializable` 时，
   同步更新 `.gitignore`（已预置 `*.g.dart`、`*.freezed.dart`）与 `analysis_options.yaml`。

## 待办（M1）

- [ ] 接 `nfc_manager`：`readBindTag()` 读 NDEF URI，交给现有 `BindTagParser`
- [ ] 接 `flutter_blue_plus`：实现 `BleClient.watchStatus`，含 MTU 协商与分片（pairing.md §5.3）
- [x] Android 接入高德底图及车辆定位和轨迹
- [ ] 骑行记录的轨迹回放
- [x] 登录与 token 持久化，移除 `Env.devUserId`
- [ ] 把心跳、告警接入 WebSocket
- [ ] Android/iOS 权限配置：`BLUETOOTH_SCAN/CONNECT`、`NSBluetoothAlwaysUsageDescription`、NFC 能力声明

## 注意

- **BLE 与 RSSI 只做 UI 提示**，不要用它判断"车是否安全"或在附近就免鉴权。
- 声明码是敏感数据：不要写日志、不要进埋点、不要显示在分享卡片里。
