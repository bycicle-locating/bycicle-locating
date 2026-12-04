# AGENTS.md

给 AI 代理与新协作者的仓库工作约定。

`CLAUDE.md` 是指向本文件的**符号链接**（Windows 上创建软链需开启开发者模式）。
**内容只维护这一份**，不要在两处分别编辑。

## 1. 这是什么

自行车定位与骑行记录产品，三层单体仓库：

| 目录 | 角色 | 技术栈 | 状态 |
|---|---|---|---|
| `app/` | 手机端：绑定、地图、骑行记录 | Flutter + Riverpod + go_router | Android 已接入账号、车辆和轨迹 API；NFC/BLE 为桩，骑行记录为占位 |
| `firmware/` | 车载硬件：采样、离线缓存、上报 | ESP-IDF v5.x (C) + NimBLE | 骨架，硬件模块为桩 |
| `backend/` | 云端：MQTT 接入 + HTTP API | Go 1.27，pgx + x/crypto/argon2 | M1：Postgres 用户/设备 + JWT；支持 MQTT TLS 上报入库 |
| `docs/` | 契约与设计 | Markdown | **跨端唯一真相** |

硬件（**已实测**，见 `docs/hardware.md` §0）：**ESP32-S3**（8 MB flash / 带 PSRAM）+ Quectel **EC800MCNGB**
（Cat.1，GNSS 可用）+ **ST25DV16K** NFC 标签（I²C + Type 5）+ IMU。
板上当前跑的是 **MicroPython v1.29.0**，不是本项目固件。

**公网联调**使用 [部署与联调环境](docs/deployment.md) 的入口和鉴权配置。设备通过 EC800M 4G 上网，处于运营商 CGNAT 之后，**无法加入开发机所在局域网**。设备链路经公网 MQTT broker 中转。

**里程碑与验收**见 [路线图](docs/roadmap.md)。

## 2. 命令

工具链、构建和冒烟用法见 [后端 README](backend/README.md)、[App README](app/README.md) 和 [固件 README](firmware/README.md)。CI 当前覆盖后端内存与 Postgres 栈、App 分析与测试、固件主机单测。iOS 平台工程与 ESP-IDF 完整构建的验收状态见路线图。

```bash
# 后端
cd backend
cp .env.example .env                                            # 填 CLAIM_PEPPER
go build ./... && go vet ./... && go test ./...
set -a; . ./.env; set +a; go run ./cmd/server                   # 本地 dev 可使用内存模式
docker compose up -d --build --wait                             # nginx + backend
docker compose --profile deps up -d                             # 本地 mosquitto + postgres（先在 .env 填 POSTGRES_PASSWORD）

# 手机端
cd app
flutter pub get && flutter analyze && flutter test
dart format --set-exit-if-changed .

# 固件
cd firmware
. $IDF_PATH/export.sh
idf.py set-target esp32s3 && idf.py build
```

**验证诚实原则**：没跑过的命令不要说跑过了；没编译过的代码不要声称可用。改动后如果因为缺工具链无法验证，在总结里明说。

## 3. 架构边界（改代码前必读）

### 3.1 契约优先

跨端只有一个强耦合点：**协议**。任何字段改动必须按顺序：

1. 先改 `docs/protocol.md`（设备↔云）或 `docs/pairing.md`（App↔设备）；
2. 不兼容变更（改单位、改语义、加必填、删字段）→ 提升 `v` 并新增 `v2/` 主题前缀；
3. 再改三端实现：固件 `main/proto` → 后端 `internal/protocol` → App `core/api` + 模型；
4. 同一个 PR 内完成，PR 描述贴协议 diff。

**已定死的语义**（改它们要写 ADR）：
- 时间一律 UTC RFC3339；**排序只信 `seq`，不信设备时钟**。
- `seq` 是设备级单一单调计数器，**每个轨迹点各占一个号**，因此 `(deviceId, seq)` 全局唯一。
- 单位：位置 m、速度 **m/s**、航向度、海拔米。km/h 只在 UI 出现。
- 坐标一律 WGS-84；转 GCJ-02 只在 App 展示层。

### 3.2 固件

- **AT 指令字符串只允许出现在 `main/modem/`**。其它模块调 `modem_*` 接口。
- 采样路径**不得阻塞**在 AT 或网络；上报由独立任务驱动。
- **先持久化 `seq` 再用它**；深度睡眠会清 RAM，唤醒后从 NVS 恢复 `seq` 与缓冲元数据。
- **发布成功才 `commit`** 缓冲；宁可在线上重传，也不能删掉未发出的点。
- 睡眠前必须主动发布 `online:false`——broker 的遗嘱只在异常断开时触发（protocol.md §2.2）。
- `CONFIG_NEWLIB_NANO_FORMAT=y`，**`printf` 不支持 `%f`**；全部用整数定点格式化（见 `proto_encode.c`）。
- `main.c` 目前用 **RAM 后端**跑 ringbuf，休眠即丢数据；M1 换成 `track` 分区上的 LittleFS。

### 3.3 后端

- handler 只做：鉴权 → 解码 → 调 service → 编码。**不许写业务判断**。
- **SQL 只出现在 `store` 实现里**；接口不得暴露 `pgx`/`sql.Row`。
- **幂等靠主键**：`INSERT ... ON CONFLICT (device_id, seq) DO NOTHING`，不做"先查再插"。
- 绑定必须**原子**：校验声明码 + 占用该码 + 写车主在同一次写操作内（data-model.md §3）。
- 后端依赖面保持最小：Postgres 用 `pgx`，密码哈希用 `x/crypto/argon2`；新增依赖前先说清楚理由。
- `APP_ENV=prod` 必须配置 `DATABASE_URL`、独立的 `JWT_SECRET` 和带凭据的 `mqtts://` Broker。
- 配置 `DATABASE_URL` 后必须显式设置独立 `JWT_SECRET`；公开的开发默认 secret 只允许纯内存 dev。

### 3.4 手机端

- **feature-first**：`features/<name>/{data,domain,presentation}`；跨 feature 只经 `core/`。
- **widget 不发请求**：网络调用只在 `data/` 或 provider，页面 `watch` provider。
- 错误统一成 `ApiException`，UI 不认识 `DioException`。
- 禁止裸 `print`（linter 已开 `avoid_print`），用 `core/log.dart`。

### 3.5 安全红线（违反即为缺陷，不是风格问题）

1. **绑定必须由后端核验声明码**。NFC 只提供"在场证明"，BLE 连接不授予任何权限。
2. **BLE 与 RSSI 不得用于布防/撤防或任何授权判定**，只做 UI 提示（需滞回 + 去抖）。
3. **解绑只能由车主账号在服务端发起**。设备长按只清本地状态，绝不清服务端绑定。
4. 声明码是 16 位 Base32（字母表 `A-Z2-7`，**不含 0/1/8/9**），后端只存带 pepper 的 HMAC 哈希。
   绑定后**不要删哈希**：先校验码、再判当前是否已被绑定（看 `claimed_by`，不是 `claimed_at`），
   否则会向任何知道 deviceId 的人泄露车辆注册状态。声明码**不是一次性使用**：解绑后原码恢复可用。
5. 对外错误不得泄露设备是否存在：声明码错误与设备不存在返回同一个 403。
6. MQTT 必须 TLS + 每设备独立凭据 + ACL 只能读写自己的主题；载荷上限 4 KB。
7. 报文校验三层都要做：主题白名单、载荷校验、**主题设备 ID 与载荷设备 ID 必须一致**。

## 4. 操作授权与范围纪律（AI 代理必读）

### 4.1 Git 操作必须先征得人类同意

**任何 git 写操作都由人类决定是否执行，代理不得自行完成。** 包括但不限于：

- `add` / `commit` / `branch` / `tag` / `rm` / `mv`（任何会进历史、进索引的动作）
- `push`（含推送新分支）、`pull` 覆盖本地改动、`rebase` / `reset --hard` / 强推
- `gh pr create` / `pr merge` / `pr close`、打 tag 发 release
- 改远端状态：`git remote`、分支保护、仓库可见性、Actions 权限、仓库设置

做法：把工作区改完之后**停下来**，用选项或提问说明"准备执行什么、会影响哪些分支或 PR"，
等人类明确同意再动手。

- 一次同意只对当次操作有效：批准了"提交"，不等于批准了"推送"或"合并"。
- 人类的明确指令本身就是同意（例如"提交并推送""开个 PR 合进去"），不必再问一遍。
- 只读操作不需要同意：`status` / `diff` / `log` / `show` / `fetch`、`gh api` 的 GET。

### 4.2 只做被要求的事

需求是"番茄炒蛋"，就不要加东坡肉。额外改动即使是顺手改进，也要**先说清楚再问要不要做**，
而不是先做了再解释。

判断标准：**去掉这项改动后，用户的请求还完整吗？**
- 完整 → 它不必要，先问。
- 不完整 → 它必要，做。

### 4.3 描述只写必要信息

PR 标题、提交信息、注释与文档，只写**结果**和**将来有用的理由**，不要写成变更流水账：

- 标题写交付物本身：`fix: 番茄炒蛋`，不写 `fix: 番茄炒蛋（无东坡肉）`。
- 撤掉多余的改动就安静地撤掉，不要在注释里论证"本菜为什么不需要东坡肉"——
  没人问过，这种解释只会让后来的人以为这里曾经有过争议。
- 只有**备选方案真实存在**且影响将来决策时，才写"为什么不用 X"；这类内容进 ADR，
  不进代码注释。

反面教材（真实发生）：让代理做番茄炒蛋，它顺手加了东坡肉；被指出后，PR 标题写成
"番茄炒蛋（无东坡肉）"，注释里还附了一长段"为什么本道菜不需要东坡肉"。

### 4.4 任务、Issue 和 PR 交接

在任务跨会话继续、转交维护者审查，或接手他人的工作时，使用 `$handoff`。技能未出现在会话列表时，直接读取技能文件。[`$handoff`](.agents/skills/handoff/SKILL.md)

1. **交出。** 说明目标和验收条件，记录仓库、分支和本地 HEAD。涉及 PR 时附编号、目标分支和当前 PR head SHA。指出只存在于原工作区的修改和未跟踪文件。
2. **给证据。** 附实际跑过的检查和结果，说明失败项、跳过项、未运行项及原因。留下下一项动作和它的完成条件。涉及 Issue 时阅读正文、讨论和关联 PR，指出仍待验收的事项。
3. **接手。** 先核对当前工作区，并按 §4.5 刷新 GitHub 状态。缺少本地文件或测试条件时标记阻塞，继续可独立完成的检查。使用 `Closes #编号` 前确认 Issue 的验收条件都已满足。
4. **确认授权。** 交接记录只传递任务状态。提交、推送、发布评审、合并及关闭 Issue 按 §4.1 核对本次明确授权。交接记录中仅保留脱敏的证据和链接。

### 4.5 及时检查 GitHub 状态

1. **开始或恢复仓库维护任务时先查 GitHub。** 已指定 PR 或 Issue 时直接读取该对象、最新讨论和关联事项。未指定编号时，用 `gh pr list --state open` 和 `gh issue list --state open` 查看待办，再按当前任务选取相关事项。
2. **PR 有新提交时重新确认审查和 CI。** 用 `gh pr view <编号> --json baseRefName,headRefOid,isDraft,state,reviewDecision` 核对目标分支、当前 head SHA、草稿和评审状态，用 `gh pr checks <编号> --required` 核对必需检查。head 变化时重新审查改动，并以新提交的检查结果为准。
3. **跟进正在等待的检查。** 推送或更新 PR 后查一次 CI。在当前任务内等待时，用 `gh pr checks <编号> --required --watch` 跟进已有检查。检查尚未生成时，每 30–60 秒复查一次。发现失败时查看日志。读取失败或需要人工解锁时，说明具体阻塞和最近核实的状态。
4. **写入前后确认状态。** 发布评审、合并 PR 或关闭 Issue 前，刷新对应对象并确认上次核对的前提仍成立。合并时核对已审查的 SHA、必需检查和评审对话。操作后读取 GitHub 结果，汇报时附编号、链接和适用的提交 SHA。[分支保护规则](docs/branch-protection.md)

## 5. 编码约定

- **Go**：`context` 首位；错误用 `%w` 包装；日志用 `slog`（不要 `fmt.Println`）；不用 ORM。
- **Dart**：显式返回类型；`const` 优先；模型手写（暂不引代码生成）；单位换算只在展示层。
- **C**：`esp_err_t` 返回错误码；结构体用定点整数表示物理量；回调/中断里不阻塞、不分配内存。
- **注释**：只写代码表达不了的约束（为什么这样、不能怎样）。不写"这行做了什么"。
- **提交**：`<type>(<scope>): <中文简述>`，见 `CONTRIBUTING.md`。
- **合并**：`main` 受**服务端强制**保护——开分支 → 推分支 → PR → 四个检查全绿 → squash 合并。
  `enforce_admins=true`，管理员直推也会被 `GH006` 拒绝，没有本地可绕过的开关。
  应急时才由管理员临时停用保护，见 `CONTRIBUTING.md` §1.1。

## 6. 已知坑

| 坑 | 说明 |
|---|---|
| **板子是 ESP32-S3** | 经典 ESP32 的引脚表在这里会翻车：GPIO19/20 是原生 USB，GPIO22–25 **不存在**，GPIO26–34 被 flash/PSRAM 占用，ADC1 只在 GPIO1–10，strapping 脚是 0/3/45/46 |
| 板上现有固件是 MicroPython | 烧写 ESP-IDF 固件会覆盖它，`scripts/*.py` 那套 bring-up 手段随之失效；反过来，bring-up 阶段它是最快的验证路径 |
| **设备在运营商 CGNAT 之后** | 实测模块拿到 `10.43.x.x` 私网 IP，**后端永远无法主动连设备**。一切下行只能靠 broker 中转（设备订阅自己的 `cmd` 主题），不要设计"后端直连设备"的功能 |
| EC800M GNSS 选配 | 实测 SKU `EC800MCNGB` 支持 GNSS（`AT+QGPS=1` → OK）；`LC/LE` 不带。室内 `AT+QGPSLOC?` 返回 `CME ERROR: 516` 是"未定位"而非故障 |
| EC800M MQTT 是 AT 栈 | `AT+QMTOPEN/CONN/PUBEX`，URC（`+QMTRECV`）会插在回显中间，必须按行解析 |
| `AT+QMTPUBEX` 两段式 | 先发指令等 `>`，再发裸数据；不能用一次阻塞命令搞定 |
| 主动断开发不出遗嘱 | 睡眠前自己发 `online:false`，否则后端一直显示在线 |
| Cat.1 上行约 5 Mbps | 按流量计费；单批 ≤ 60 点、≤ 4 KB |
| NFC 标签可克隆 | 声明码只在**绑定期间**失效、解绑后恢复，所以克隆标签在"解绑 → 新车主绑定"窗口内仍可用；这也是"解绑是敏感操作"的原因。关闭手段是声明码轮换（M3） |
| ST25DV16K 是芯片不是贴纸 | 要自绘 13.56 MHz 天线并在**整机装配状态**下调谐；**RF 场存在时不能经 I²C 写**（靠 GPO 判断）；iOS 的 Type 5 后台触碰资料少，必须真机验证 |
| BLE 分片 | 单次写入默认 20 字节；Android 要主动协商 MTU，iOS 行为不同 |
| RSSI 抖动 | 必须滞回（-65/-78 dBm）+ 连续 3 采样去抖 |
| 深度睡眠清 RAM | `seq`/缓冲元数据必须落 NVS 或 RTC 内存 |
| Flutter 缺 iOS 平台目录 | `app/` 已有 `android/`（可构建 debug APK），尚无 `ios/`；iOS 打包前先 `flutter create --platforms=ios --org <你的域名> --project-name bkl_app .` |
| Windows 软链 | `CLAUDE.md` 是指向 `AGENTS.md` 的符号链接（仓库已设 `core.symlinks=true`）；未开开发者模式的机器检出时会退化成普通文件，需开启后 `rm CLAUDE.md && MSYS=winsymlinks:nativestrict ln -s AGENTS.md CLAUDE.md` |

## 7. 改这些之前先读文档

| 要改的东西 | 必读 |
|---|---|
| 报文字段、主题、QoS | `docs/protocol.md` |
| 绑定、解绑、BLE 特征 | `docs/pairing.md`、`docs/adr/0003-nfc-binding.md` |
| 表结构、索引、骑行切分 | `docs/data-model.md` |
| 引脚、外设、功耗 | `docs/hardware.md` |
| 模块职责与 seam | `docs/architecture.md` |
| 分支保护规则、必需检查 | `docs/branch-protection.md` |
| 技术选型理由 | `docs/adr/` |

## 8. 不要做的事

- 不要把业务逻辑（轨迹切分、里程、围栏、告警升级）放进固件——改不动，得 OTA。
- 不要用 BLE 传轨迹或做授权。
- 不要在 `store` 之外写 SQL，也不要在 handler 里做业务判断。
- 不要为了"跑通"放宽安全边界（开发鉴权、无 TLS、无限流）。
- 不要新增顶层目录来放单个文件；三层结构是有意保持的。
- 不要删除或伪造测试来让流水线变绿。
