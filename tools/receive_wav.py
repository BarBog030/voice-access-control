#!/usr/bin/env python3
"""Local multipart receiver for ESP32 WAV checks; never identifies a speaker."""
import argparse
from email import policy
from email.parser import BytesParser
from http.server import BaseHTTPRequestHandler, HTTPServer
import io
import json
from pathlib import Path
import struct
import time
import wave

MAX_BODY = 2 * 1024 * 1024


def extract_wav(content_type, body):
    envelope = b"Content-Type: " + content_type.encode("ascii") + b"\r\nMIME-Version: 1.0\r\n\r\n" + body
    message = BytesParser(policy=policy.default).parsebytes(envelope)
    if not message.is_multipart() or message.defects:
        raise ValueError("Invalid multipart")
    parts = list(message.iter_parts())
    if len(parts) != 1:
        raise ValueError("Expected one file")
    part = parts[0]
    if part.get_param("name", header="content-disposition") != "file" or part.get_filename() != "recording.wav":
        raise ValueError("Unexpected form field or filename")
    if part.get_content_type() != "audio/wav":
        raise ValueError("Unexpected media type")
    data = part.get_payload(decode=True)
    with wave.open(io.BytesIO(data), "rb") as audio:
        if (audio.getnchannels(), audio.getsampwidth(), audio.getframerate(), audio.getnframes()) != (1, 2, 16000, 80000):
            raise ValueError("Expected 5 s, 16 kHz, mono PCM16")
        pcm = audio.readframes(80000)
    if len(data) != 160044 or len(pcm) != 160000:
        raise ValueError("Unexpected WAV length")
    return data, pcm


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", default="0.0.0.0")
    parser.add_argument("--port", type=int, default=8001)
    parser.add_argument("--output", type=Path, default=Path("build-received"))
    parser.add_argument("--status", type=int, default=200)
    parser.add_argument("--delay", type=float, default=0)
    parser.add_argument("--response", default='{"authenticated":false,"matched_user":null,"similarities":[]}')
    parser.add_argument("--scenarios", type=Path, help="JSON list of per-request HTTP fault fixtures")
    parser.add_argument("--http11", action="store_true", help="Allow persistent HTTP/1.1 connections (TCP lifetime checks)")
    args = parser.parse_args()
    scenarios = json.loads(args.scenarios.read_text()) if args.scenarios else []
    if not isinstance(scenarios, list) or any(not isinstance(item, dict) for item in scenarios):
        parser.error("--scenarios must contain a list of objects")
    args.output.mkdir(parents=True, exist_ok=True)

    class Receiver(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1" if args.http11 else "HTTP/1.0"

        def do_POST(self):
            try:
                length = int(self.headers.get("Content-Length", "0"))
                if self.path != "/authenticate" or not 0 < length <= MAX_BODY:
                    raise ValueError("Invalid path or size")
                scenario = scenarios[self.server.request_index % len(scenarios)] if scenarios else {}
                self.server.request_index += 1
                self.connection.settimeout(15)
                close_after = scenario.get("close_after_bytes", 0)
                if close_after:
                    self.rfile.read(min(length, close_after))
                    print(json.dumps({"case": scenario.get("name"), "early_disconnect": True}), flush=True)
                    self.close_connection = True
                    return
                body = self.rfile.read(length)
                if len(body) != length:
                    raise ValueError("Truncated body")
                data, pcm = extract_wav(self.headers.get("Content-Type", ""), body)
                path = args.output / f"recording-{time.time_ns()}.wav"
                path.write_bytes(data)
                values = struct.unpack("<80000h", pcm)
                print(json.dumps({"case": scenario.get("name"), "file": str(path), "bytes": len(data), "samples": len(values),
                                  "sum": sum(values), "peak": max(map(abs, values)),
                                  "rms": (sum(x*x for x in values)/len(values))**0.5}), flush=True)
                time.sleep(scenario.get("delay", args.delay))
                response = scenario.get("response", args.response)
                if not isinstance(response, str): response = json.dumps(response)
                response = response.encode() + b" " * scenario.get("padding_bytes", 0)
                self.send_response(scenario.get("status", args.status))
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(response)))
                self.end_headers()
                if scenario.get("truncate_bytes", 0):
                    response = response[:-scenario["truncate_bytes"]]
                    self.close_connection = True
                fragment_size = scenario.get("fragment_bytes", len(response)) or 1
                for offset in range(0, len(response), fragment_size):
                    self.wfile.write(response[offset:offset + fragment_size])
                    self.wfile.flush()
                    if scenario.get("fragment_delay", 0): time.sleep(scenario["fragment_delay"])
            except (ValueError, wave.Error) as error:
                self.send_error(400, str(error))
            except (OSError, TimeoutError) as error:
                print(f"Connection ended: {error}", flush=True)

    print(f"WAV test receiver on {args.bind}:{args.port}; response is a fixture, not identification", flush=True)
    server = HTTPServer((args.bind, args.port), Receiver)
    server.request_index = 0
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
