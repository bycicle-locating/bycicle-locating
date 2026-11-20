# scripts

## provision-device.py

生成设备 NVS 镜像（`device_id` / MQTT 主机 / 用户名 / 密码），用于 M1a 真机联调。

```bash
python scripts/provision-device.py \
  --device-id BKL-2026-990001 \
  --mqtt-host mqtt.bycicle-locating.top \
  --mqtt-pass '<broker-password>' \
  --out fwbuild/nvs.bin
```

- 只生成 CSV、不生成镜像：加 `--csv-only`。
- 不想在命令行里出现密码：用 `--generate-pass`，脚本会把密码写到 `<out>.pass`（0600），不打印。
- 生成后按脚本输出的命令烧录 NVS：`esptool write_flash 0x9000 <nvs.bin>`。
- 服务器端 broker 必须用同一组用户名/密码：`mosquitto_passwd -b <passwd> <device-id> '<password>'`。
- CSV/镜像含密码，权限 0600，**不要提交**。

测试：

```bash
python -m unittest test_provision.py -v
```
