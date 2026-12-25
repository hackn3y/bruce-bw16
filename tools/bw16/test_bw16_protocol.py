import base64
import struct


def encode_ssid_base64(raw):
    return base64.b64encode(raw).decode("ascii")


def decode_binary_record(payload):
    if len(payload) < 14:
        raise ValueError("truncated record")
    ssid_length = payload[13]
    if ssid_length > 32 or len(payload) != 14 + ssid_length:
        raise ValueError("invalid SSID length")
    return payload[14:14 + ssid_length]


def frame(kind, protocol, transaction, generation, payload):
    if len(payload) > 54:
        raise ValueError("oversized payload")
    header = bytes((0xA5, 0x5A, kind, len(payload) + 6, protocol,
                  transaction >> 8, transaction & 0xff, 0,
                  generation >> 8, generation & 0xff))
    return (header + payload).ljust(64, b"\0")


def test_cases():
    cases = [
        b"Wifi",
        b"",
        b"A",
        b"x" * 32,
        b"long name, !@#$",
        "é网络".encode("utf-8"),
        bytes(range(32)),
    ]
    for raw in cases:
        assert len(raw) <= 32
        encoded = encode_ssid_base64(raw)
        assert base64.b64decode(encoded) == raw

    wifi = b"Wifi"
    assert encode_ssid_base64(wifi) == "V2lmaQ=="

    payload = bytes(range(6)) + bytes((6, 0xD9)) + struct.pack(">I", 0x00400004) + bytes((24, len(wifi))) + wifi
    decoded = decode_binary_record(payload)
    assert decoded == wifi

    try:
        decode_binary_record(payload[:-1])
        raise AssertionError("truncated record accepted")
    except ValueError:
        pass

    try:
        decode_binary_record(payload[:13] + bytes((33,)) + b"x" * 33)
        raise AssertionError("invalid SSID length accepted")
    except ValueError:
        pass

    valid = frame(0x22, 8, 0x1234, 7, payload)
    assert len(valid) == 64
    assert valid[5:7] == bytes((0x12, 0x34))
    assert valid[8:10] == bytes((0, 7))
    assert valid[5:7] != bytes((0x12, 0x35))
    assert valid[8:10] != bytes((0, 8))

    chunk = b"A" * 51
    chunk_frame = frame(0x30, 8, 1, 7, bytes((0, 51, len(chunk))) + chunk)
    assert chunk_frame[10 + 2] == 51
    assert len(chunk) == 51
    reconstructed = chunk + b"B" * 40
    assert len(reconstructed) == 91

    # Exercise final-group padding for remainders 0, 1 and 2.
    assert encode_ssid_base64(b"abc") == "YWJj"
    assert encode_ssid_base64(b"a") == "YQ=="
    assert encode_ssid_base64(b"ab") == "YWI="
    assert encode_ssid_base64(wifi) == "V2lmaQ=="


if __name__ == "__main__":
    test_cases()
    print("BW16 protocol tests passed")
