"""Check redirected workload bytes under termole_check without opening a terminal."""
import csv
import math
from pathlib import Path
import subprocess
import sys


def check(writer, name, record, chunk):
    repeats = 5
    size = len(record)
    result = subprocess.run([writer, name, str(size), str(repeats), str(chunk)],
                            capture_output=True, check=True)
    expected = record * repeats
    if result.stdout != expected:
        raise ValueError((name, size, chunk, "payload"))
    digest = 14695981039346656037
    for byte in expected:
        digest = ((digest ^ byte) * 1099511628211) % (1 << 64)
    row, = csv.reader(result.stderr.decode("ascii").splitlines())
    requests = math.ceil(len(expected) / chunk)
    if (row[:6] != list(map(str, (name, size, repeats, chunk, len(expected), requests)))
            or int(row[6]) < requests or int(row[7], 16) != digest or not float(row[8]) > 0):
        raise ValueError((name, size, chunk, row))


def main():
    runner, writer = (Path(arg).resolve(strict=True) for arg in sys.argv[1:])
    subprocess.run([runner, "--verify"], check=True)
    reset = b"\033[0m\r\n"
    rows = [("ascii", b"x" * 76 + reset), ("unicode", "终端测".encode() * 12 + reset),
            ("csi", b"".join(b"\033[%dmABCDEFGHIJKL" % n for n in range(31, 37)) + reset)]
    st = b"\033\\"
    for mode, start, end, sizes in [
        ("osc", b"\033]99991;", st, [515, 516, 517, 8029]),
        ("dcs", b"\033P?999z", st, [4099, 4100, 4101, 8029]),
        ("osc8", b"\033]8;;urn:termole:", st + b"\033]8;;" + st, [8029]),
    ]:
        for size in sizes:
            length = size - len(start) - len(end)
            body = (b"abcdefghijklmnopqrstuvwxyz" * math.ceil(length / 26))[:length]
            rows.append((mode, start + body + end))
    for name, record in rows:
        for chunk in (len(record), len(record) - 1, 4095, 4096, 16384):
            check(writer, name, record, chunk)
    for args in (["ascii", "81"], ["osc8", "4"], ["dcs", "999999999"], ["osc", "8029", "999999"]):
        result = subprocess.run([writer, *args], capture_output=True)
        if result.returncode != 2 or result.stdout:
            raise ValueError(args)
    print("Verified 60 payloads and 4 invalid argument cases")


if __name__ == "__main__":
    main()
