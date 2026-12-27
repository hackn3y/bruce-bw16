"""Check even cached binaries on every experimental PlatformIO build."""
from pathlib import Path
import runpy

Import("env")


def validate_size(source, target, env):
    root = Path(env.subst("$BUILD_DIR"))
    check = runpy.run_path(env.subst("$PROJECT_DIR/tools/bw16/usb_size.py"))["check_files"]
    check(root, 102400 if env["PIOENV"] == "bw16-driver-check" else 0)


files = [env.File(env.subst("$BUILD_DIR/" + name)) for name in ("firmware.bin", "partitions.bin")]
guard = env.Alias("bw16-size", files, validate_size)
env.AlwaysBuild(guard)
env.Depends(env.Alias("buildprog"), guard)
