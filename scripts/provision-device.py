#!/usr/bin/env python3
"""生成设备 NVS 镜像（device_id / MQTT 主机与凭据）。

示例：
  python scripts/provision-device.py \
    --device-id BKL-2026-990001 --mqtt-host mqtt.bycicle-locating.top \
    --mqtt-pass '<broker-password>' --out fwbuild/nvs.bin

只写 CSV 不生成镜像：
  python scripts/provision-device.py ... --csv-only

密码不会打印到 stdout；默认输出到 git-ignored 的 `fwbuild/nvs.bin`。
仓库内其它位置会被拒绝，除非显式 `--force`。Windows 上 chmod 0600 只是 advisory，
产物仍不要提交。

重刷整个 NVS 分区会重置 `seq`。设备已用过时，用 `--seq <上次值>` 把计数器带回去，
否则后端按 `(device_id, seq)` 去重会吞掉重启后的新点。
"""

import argparse
import csv
import os
import re
import secrets
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUT = REPO_ROOT / "fwbuild" / "nvs.bin"
DEVICE_ID_RE = re.compile(r"^BKL-\d{4}-\d{6}$")

FIELDS = ("device_id", "mqtt_host", "mqtt_port", "mqtt_user", "mqtt_pass", "seq")


def parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(description="生成设备 NVS 镜像")
    p.add_argument("--device-id", required=True, help="例如 BKL-2026-990001")
    p.add_argument("--mqtt-host", required=True, help="broker 主机名")
    p.add_argument("--mqtt-port", type=int, default=8883)
    p.add_argument("--mqtt-user", default=None, help="默认等于 device-id")
    p.add_argument("--mqtt-pass", default=None, help="MQTT 密码（与 --generate-pass 二选一）")
    p.add_argument("--generate-pass", action="store_true", help="随机生成密码并写到 <out>.pass")
    p.add_argument("--out", default=str(DEFAULT_OUT),
                   help="NVS 镜像输出路径（默认 fwbuild/nvs.bin）")
    p.add_argument("--csv", default=None, help="CSV 输出路径（默认与 --out 同名 .csv）")
    p.add_argument("--seq", type=int, default=None,
                   help="写入 NVS 的上次 seq 值；重刷已用设备时用来保留计数器")
    p.add_argument("--force", action="store_true",
                   help="允许把含密码的产物写到仓库内非 fwbuild 目录")
    p.add_argument("--csv-only", action="store_true", help="只生成 CSV，不调用 nvs_partition_gen")
    p.add_argument("--nvs-gen", default=None, help="nvs_partition_gen.py 路径")
    p.add_argument("--partition-size", default="0x5000", help="NVS 分区大小")
    return p.parse_args()


def check_len(flag: str, value: str, cap: int) -> None:
    if not value:
        raise SystemExit(f"--{flag} 不能为空")
    if len(value) >= cap:
        raise SystemExit(f"--{flag} 长度必须小于 {cap}（固件缓冲区上限）")


def validate_args(args: argparse.Namespace) -> None:
    if not DEVICE_ID_RE.match(args.device_id):
        raise SystemExit("--device-id 必须形如 BKL-YYYY-NNNNNN")
    check_len("device-id", args.device_id, 32)
    check_len("mqtt-host", args.mqtt_host, 64)
    check_len("mqtt-user", args.mqtt_user or args.device_id, 32)
    if args.mqtt_pass is not None:
        check_len("mqtt-pass", args.mqtt_pass, 64)
    if not (1 <= args.mqtt_port <= 65535):
        raise SystemExit("--mqtt-port 必须在 1..65535")
    if args.seq is not None and not (0 <= args.seq <= 0xFFFFFFFF):
        raise SystemExit("--seq 必须在 0..4294967295")


def ensure_safe_output(path: Path, flag: str, force: bool) -> None:
    resolved = path.expanduser().resolve()
    try:
        resolved.relative_to(REPO_ROOT)
    except ValueError:
        return
    if resolved.is_relative_to(REPO_ROOT / "fwbuild") or force:
        return
    raise SystemExit(
        f"拒绝把含密码的 {flag} 写到仓库内（{path}）；"
        "请用 fwbuild/ 下的路径或加 --force"
    )


def resolve_password(args: argparse.Namespace, out: Path) -> str:
    if args.mqtt_pass and args.generate_pass:
        raise SystemExit("--mqtt-pass 与 --generate-pass 只能选一个")
    if args.generate_pass:
        password = secrets.token_urlsafe(24)
        pass_file = out.with_suffix(out.suffix + ".pass") if out.suffix else Path(str(out) + ".pass")
        pass_file.parent.mkdir(parents=True, exist_ok=True)
        pass_file.write_text(password + "\n", encoding="utf-8")
        os.chmod(pass_file, 0o600)
        print(f"PASS_FILE: {pass_file}")
        return password
    if not args.mqtt_pass:
        raise SystemExit("必须提供 --mqtt-pass 或 --generate-pass")
    return args.mqtt_pass


def write_csv(path: Path, args: argparse.Namespace, password: str) -> None:
    user = args.mqtt_user or args.device_id
    rows = [
        ("key", "type", "encoding", "value"),
        ("bkl", "namespace", "", ""),
        ("device_id", "data", "string", args.device_id),
        ("mqtt_host", "data", "string", args.mqtt_host),
        ("mqtt_port", "data", "u16", str(args.mqtt_port)),
        ("mqtt_user", "data", "string", user),
        ("mqtt_pass", "data", "string", password),
    ]
    if args.seq is not None:
        rows.append(("seq", "data", "u32", str(args.seq)))
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="", encoding="utf-8") as fh:
        csv.writer(fh).writerows(rows)
    os.chmod(path, 0o600)


def find_nvs_gen(explicit: str | None) -> Path:
    if explicit:
        path = Path(explicit)
        if path.is_file():
            return path
        raise SystemExit(f"nvs_partition_gen.py 不存在: {path}")
    idf_path = os.environ.get("IDF_PATH")
    if idf_path:
        path = (
            Path(idf_path)
            / "components"
            / "nvs_flash"
            / "nvs_partition_generator"
            / "nvs_partition_gen.py"
        )
        if path.is_file():
            return path
    raise SystemExit("找不到 nvs_partition_gen.py；设置 IDF_PATH 或传 --nvs-gen，或只用 --csv-only")


def main() -> int:
    args = parse_args()
    validate_args(args)
    out = Path(args.out).expanduser()
    csv_path = Path(args.csv).expanduser() if args.csv else out.with_suffix(".csv")
    ensure_safe_output(out, "--out", args.force)
    ensure_safe_output(csv_path, "--csv", args.force)
    password = resolve_password(args, out)
    write_csv(csv_path, args, password)
    print(f"CSV: {csv_path}")
    if args.csv_only:
        return 0

    nvs_gen = find_nvs_gen(args.nvs_gen)
    out.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        [sys.executable, str(nvs_gen), "generate", str(csv_path), str(out), args.partition_size],
        check=True,
    )
    if not out.is_file():
        raise SystemExit(f"NVS 镜像未生成: {out}")
    os.chmod(out, 0o600)
    print(f"NVS: {out}")
    print(f"FLASH: esptool write_flash 0x9000 {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
