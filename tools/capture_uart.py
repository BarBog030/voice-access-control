#!/usr/bin/env python3
"""Bounded UART capture for repeatable TTGO hardware checks (requires pyserial)."""
import argparse
from pathlib import Path
import sys
import time

import serial


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default="/dev/ttyACM0")
    parser.add_argument("--seconds", type=float, default=45)
    parser.add_argument("--log", type=Path, required=True)
    parser.add_argument("--reset", action="store_true")
    parser.add_argument("--until", default="")
    parser.add_argument("--expect", default="")
    parser.add_argument("--forbid", action="append", default=[])
    args = parser.parse_args()
    if args.seconds <= 0:
        parser.error("--seconds must be positive")
    port = serial.Serial(port=None, baudrate=115200, timeout=0.2)
    port.port = args.port
    port.dtr = False
    port.rts = False
    port.open()
    data = bytearray()
    try:
        with port, args.log.open("wb") as log:
            if args.reset:
                port.reset_input_buffer()
                port.rts = True
                time.sleep(0.15)
                port.rts = False
            deadline = time.monotonic() + args.seconds
            while time.monotonic() < deadline:
                chunk = port.read(port.in_waiting or 1)
                if not chunk:
                    continue
                data.extend(chunk)
                log.write(chunk)
                log.flush()
                sys.stdout.write(chunk.decode("utf-8", errors="replace"))
                sys.stdout.flush()
                if b"Self-test failed:" in data or (args.until and args.until.encode() in data):
                    break
    except KeyboardInterrupt:
        pass
    if args.expect and args.expect.encode() not in data:
        print(f"\nExpected UART marker missing: {args.expect}", file=sys.stderr)
        return 1
    for forbidden in args.forbid:
        if forbidden.encode() in data:
            print(f"\nForbidden UART marker observed: {forbidden}", file=sys.stderr)
            return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
