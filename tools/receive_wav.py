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
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)

    class Receiver(BaseHTTPRequestHandler):
        def do_POST(self):
            try:
                length = int(self.headers.get("Content-Length", "0"))
                if self.path != "/authenticate" or not 0 < length <= MAX_BODY:
                    raise ValueError("Invalid path or size")
                self.connection.settimeout(15)
                body = self.rfile.read(length)
                if len(body) != length:
                    raise ValueError("Truncated body")
                data, pcm = extract_wav(self.headers.get("Content-Type", ""), body)
                path = args.output / f"recording-{time.time_ns()}.wav"
                path.write_bytes(data)
                values = struct.unpack("<80000h", pcm)
                print(json.dumps({"file": str(path), "bytes": len(data), "samples": len(values),
                                  "sum": sum(values), "peak": max(map(abs, values)),
                                  "rms": (sum(x*x for x in values)/len(values))**0.5}), flush=True)
                time.sleep(args.delay)
                response = args.response.encode()
                self.send_response(args.status)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(response)))
                self.end_headers()
                self.wfile.write(response)
            except (ValueError, wave.Error) as error:
                self.send_error(400, str(error))
            except (OSError, TimeoutError) as error:
                print(f"Connection ended: {error}", flush=True)

    print(f"WAV test receiver on {args.bind}:{args.port}; response is a fixture, not identification", flush=True)
    HTTPServer((args.bind, args.port), Receiver).serve_forever()


if __name__ == "__main__":
    main()
