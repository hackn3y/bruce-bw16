"""Windows physical CH340 exercise. No scan identifiers are printed or saved."""
import ctypes as c
import subprocess
import tempfile
import time
import sys
from pathlib import Path
import serial
from serial.tools.list_ports import comports


def find():
    matches = [p.device for p in comports() if (p.vid, p.pid) == (0x1a86, 0x7523)]
    if len(matches) != 1:
        raise RuntimeError(f"Expected one CH340, found {len(matches)}")
    return matches[0]


def now():
    return time.perf_counter_ns() // 1000000


def run(lib):
    target = find()
    print("CH340", target, "115200 8N1")
    port = serial.Serial(baudrate=115200, timeout=0, write_timeout=.3)
    port.dtr = port.rts = False
    sent = 0
    chunk = 128
    pieces = 0
    attached = True

    @c.CFUNCTYPE(c.c_int, c.c_int, c.c_void_p, c.c_int)
    def transport(op, data, size):
        nonlocal sent, pieces
        try:
            if op == 0:
                return int(attached)
            if op == 1:
                if find() != target:
                    return 0
                port.port = target
                port.open()
                return 1
            if op == 2:
                cmd = c.string_at(data)
                if cmd == b"INFO\n":
                    print("PING ms", now() - sent)
                sent = now()
                pieces = 0
                return int(port.write(cmd) == len(cmd))
            if op == 3:
                packet = port.read(min(size, chunk))
                if packet:
                    pieces += 1
                    c.memmove(data, packet, len(packet))
                return len(packet)
            if op == 4:
                port.close()
                return 1
        except Exception as error:
            print(type(error).__name__)
        return -1

    lib.setup_port(transport)

    def wait():
        while True:
            state = lib.poll_session(now())
            if state == 4:
                return
            if state in (0, 7):
                raise RuntimeError(f"session fault {lib.fault_code()}")
            time.sleep(.002)

    def connect():
        lib.start_session(now())
        wait()
        print("INFO ms", now() - sent, "v0.8.1")

    def scan(band):
        if not lib.scan_band(now(), band):
            raise RuntimeError(f"scan rejected {lib.fault_code()}")

    try:
        connect()
        if "--unplug" in sys.argv:
            print("Ready for removal", flush=True)
            deadline = now() + 600000
            while any(p.device == target for p in comports()):
                if now() > deadline:
                    raise TimeoutError("no unplug observed")
                time.sleep(.15)
            attached = False
            if lib.poll_session(now()) != 2 or lib.fault_code() != 4:
                raise RuntimeError("removal not recognized")
            print("Removed, waiting for reattachment", flush=True)
            while now() < deadline:
                matches = [p.device for p in comports() if (p.vid, p.pid) == (0x1a86, 0x7523)]
                if len(matches) == 1:
                    target = matches[0]
                    break
                lib.poll_session(now())
                time.sleep(.15)
            else:
                raise TimeoutError("no reconnect")
            time.sleep(3)  # let the BW16 finish booting
            attached = True
            if lib.poll_session(now()) == 7:
                connect()  # bounded discovery timeout expired
            else:
                wait()
            print("Reconnected", target, "v0.8.1")
            scan(5)
            wait()
            print("post-removal scan ms", now()-sent, "count", lib.result_count())
            return
        for band, chunk in [(24, 128), (5, 7), (0, 3), (5, 128)]:
            scan(band)
            wait()
            print("band", band or "dual", "ms", now()-sent, "reads", pieces,
                  "limit", chunk, "count", lib.result_count())
            time.sleep(.15)  # allow trailing verbose diagnostics to arrive
        scan(5)
        time.sleep(.25)
        if lib.poll_session(now()) != 5:
            raise RuntimeError("expected active scan")
        lib.cancel_session()
        if port.is_open or lib.poll_session(now()) != 0:
            raise RuntimeError("cancel failed")
        print("local cancellation, reopening serial handle")
        connect()
        scan(5)
        wait()
        print("recovery scan ms", now()-sent, "count", lib.result_count())
    finally:
        lib.cancel_session()
        port.close()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        dll = Path(folder) / "session.dll"
        subprocess.run(["g++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                        "-shared", "-static", "-Wl,--export-all-symbols", "serial_bridge.cpp",
                        "usb_session.cpp", "usb_serial_parser.cpp", "-o", str(dll)],
                       cwd=Path(__file__).resolve().parent, check=True)
        library = c.CDLL(str(dll))
        try:
            run(library)
        finally:
            import _ctypes
            _ctypes.FreeLibrary(library._handle)
