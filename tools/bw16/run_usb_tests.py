"""Run the production USB tests with a native C++ compiler, outside the source tree."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def main():
    root = Path(__file__).resolve().parent
    subprocess.run([sys.executable, "-B", "test_bw16_protocol.py"], cwd=root, check=True)
    subprocess.run([sys.executable, "-B", "test_usb_size.py"], cwd=root, check=True)
    with tempfile.TemporaryDirectory(prefix="bw16-") as output:
        for name in ("usb_serial_parser", "usb_session", "usb_owner", "ch340", "bench_power", "gauge"):
            sources = ["usb_serial_parser.cpp"]
            if name != "usb_serial_parser":
                sources.append("usb_session.cpp")
            if name == "bench_power":
                sources = ["-DBW16_USB_POC=1", "-DPMIC_BQ25896", "-Wno-unused-parameter",
                           "../../src/hal/power/pmic.cpp"]
            if name == "gauge":
                sources = ["-DBW16_USB_POC=1", "-DGAUGE_BQ27220", "-Igauge_fake",
                           "-I../../lib/utility", "../../src/hal/power/gauge.cpp"]
            binary = Path(output) / (name + (".exe" if os.name == "nt" else ""))
            subprocess.run(
                [os.environ.get("CXX", "g++"), "-std=c++11", "-Wall", "-Wextra", "-Werror",
                 *sources, f"test_{name}.cpp", "-o", str(binary)],
                cwd=root, check=True,
            )
            subprocess.run([str(binary)], check=True)
            if name == "ch340":
                subprocess.run(
                    [os.environ.get("CXX", "g++"), "-std=c++11", "-Wall", "-Wextra", "-Werror",
                     "-DBW16_STANDALONE_DIAGNOSTIC=1", *sources, "test_ch340.cpp", "-o", str(binary)],
                    cwd=root, check=True,
                )
                subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()
