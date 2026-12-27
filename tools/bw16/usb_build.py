"""Experimental profiles only. Restrict optimization flags to USB sources."""
Import("env")
from SCons.Script import COMMAND_LINE_TARGETS

driver = env["PIOENV"] == "bw16-driver-check"
if driver and any("upload" in t or "erase" in t for t in COMMAND_LINE_TARGETS):
    raise RuntimeError("BW16 driver-check is compile only")

def optimize_usb(build, node):
    src = node.srcnode().get_path().replace("\\", "/")
    if "tools/bw16/" not in src:
        return node
    flags = list(build["CCFLAGS"]) + ["-Os"]
    if "managed_components/" in src:
        flags.append("-DLOG_LOCAL_LEVEL=1")
    return build.Object(node, CCFLAGS=flags)

env.AddBuildMiddleware(optimize_usb)
