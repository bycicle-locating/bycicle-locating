import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).with_name("provision-device.py")
REPO = SCRIPT.resolve().parent.parent
# Windows 上用户目录含非 ASCII 时默认临时目录不可用；放在仓库的忽略目录里。
TMP_ROOT = REPO / "fwbuild" / "tmp"
TMP_ROOT.mkdir(parents=True, exist_ok=True)


def run_script(args, cwd=None):
    return subprocess.run(
        [sys.executable, str(SCRIPT), *args],
        capture_output=True,
        text=True,
        cwd=cwd,
    )


class ProvisionDeviceTest(unittest.TestCase):
    def test_default_output_is_under_gitignored_fwbuild(self):
        default_csv = REPO / "fwbuild" / "nvs.csv"
        default_csv.unlink(missing_ok=True)
        with tempfile.TemporaryDirectory(dir=str(TMP_ROOT)) as td:
            result = run_script(
                [
                    "--device-id", "BKL-2026-990002",
                    "--mqtt-host", "mqtt.example.com",
                    "--mqtt-pass", "supersecret",
                    "--csv-only",
                ],
                cwd=td,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn(str(default_csv), result.stdout)
            self.assertTrue(default_csv.is_file())
            self.assertFalse((Path(td) / "nvs.csv").exists())
        default_csv.unlink(missing_ok=True)

    def test_refuses_secret_output_inside_repo_without_force(self):
        leak = REPO / "scripts" / "leak-nvs.bin"
        leak.unlink(missing_ok=True)
        leak.with_suffix(".csv").unlink(missing_ok=True)
        result = run_script(
            [
                "--device-id", "BKL-2026-990003",
                "--mqtt-host", "mqtt.example.com",
                "--mqtt-pass", "supersecret",
                "--out", str(leak),
                "--csv-only",
            ]
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("拒绝", result.stderr)
        self.assertFalse(leak.exists())
        self.assertFalse(leak.with_suffix(".csv").exists())

    def test_seq_row_is_written_when_requested(self):
        with tempfile.TemporaryDirectory(dir=str(TMP_ROOT)) as td:
            out = Path(td) / "nvs.bin"
            csv = Path(td) / "nvs.csv"
            result = run_script(
                [
                    "--device-id", "BKL-2026-990004",
                    "--mqtt-host", "mqtt.example.com",
                    "--mqtt-pass", "supersecret",
                    "--seq", "42",
                    "--out", str(out),
                    "--csv", str(csv),
                    "--csv-only",
                ]
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("seq,data,u32,42", csv.read_text(encoding="utf-8"))

    def test_rejects_overlong_device_id(self):
        with tempfile.TemporaryDirectory(dir=str(TMP_ROOT)) as td:
            out = Path(td) / "nvs.bin"
            result = run_script(
                [
                    "--device-id", "BKL-" + "9" * 40,
                    "--mqtt-host", "mqtt.example.com",
                    "--mqtt-pass", "supersecret",
                    "--out", str(out),
                    "--csv-only",
                ]
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("device-id", result.stderr)

    def test_csv_only_writes_keys_without_printing_password(self):
        with tempfile.TemporaryDirectory(dir=str(TMP_ROOT)) as td:
            out = Path(td) / "nvs.bin"
            csv = Path(td) / "nvs.csv"
            result = subprocess.run(
                [
                    sys.executable,
                    str(SCRIPT),
                    "--device-id", "BKL-2026-990001",
                    "--mqtt-host", "mqtt.example.com",
                    "--mqtt-port", "8883",
                    "--mqtt-pass", "supersecret",
                    "--out", str(out),
                    "--csv", str(csv),
                    "--csv-only",
                ],
                capture_output=True,
                text=True,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertNotIn("supersecret", result.stdout)
            text = csv.read_text(encoding="utf-8")
            for key in ["device_id", "mqtt_host", "mqtt_port", "mqtt_user", "mqtt_pass"]:
                self.assertIn(key, text)
            self.assertIn("BKL-2026-990001", text)
            self.assertIn("8883", text)


if __name__ == "__main__":
    unittest.main()
