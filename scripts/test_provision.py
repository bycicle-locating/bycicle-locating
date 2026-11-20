import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).with_name("provision-device.py")
# Windows 上用户目录含非 ASCII 时默认临时目录不可用；放在仓库的忽略目录里。
TMP_ROOT = Path(__file__).resolve().parent.parent / "fwbuild" / "tmp"
TMP_ROOT.mkdir(parents=True, exist_ok=True)


class ProvisionDeviceTest(unittest.TestCase):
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
