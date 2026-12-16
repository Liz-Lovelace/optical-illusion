"""Serves web/ (and nothing else) on the local network, for testing on a phone.

Usage: python3 serve.py [address] [port]. Ctrl-C stops it.
"""
import sys
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path


class Handler(SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header("Cache-Control", "no-store")  # a reload always gets the latest version
        super().end_headers()


address = sys.argv[1] if len(sys.argv) > 1 else "0.0.0.0"
port = int(sys.argv[2]) if len(sys.argv) > 2 else 3000
root = Path(__file__).resolve().parent / "web"
print(f"http://{address}:{port}", flush=True)
ThreadingHTTPServer((address, port), partial(Handler, directory=root)).serve_forever()
