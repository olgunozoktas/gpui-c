#!/usr/bin/env python3
"""
Node-free local static preview server for GPUI-C GitHub Pages (_site/) & dist/web.
Serves under a configurable project prefix (default /gpui-c/) with strict MIME types
including application/wasm, zero directory listing, and clean 404.html handling.
"""
import argparse
import http.server
import os
import posixpath
import socketserver
import sys
import urllib.parse


MIME_MAP = {
    ".html": "text/html; charset=utf-8",
    ".htm": "text/html; charset=utf-8",
    ".css": "text/css; charset=utf-8",
    ".js": "application/javascript; charset=utf-8",
    ".mjs": "application/javascript; charset=utf-8",
    ".json": "application/json; charset=utf-8",
    ".wasm": "application/wasm",
    ".svg": "image/svg+xml",
    ".png": "image/png",
    ".ico": "image/x-icon",
    ".xml": "application/xml; charset=utf-8",
    ".txt": "text/plain; charset=utf-8",
    ".c": "text/plain; charset=utf-8",
    ".h": "text/plain; charset=utf-8",
    ".ts": "text/plain; charset=utf-8",
}


def make_handler(root_dir: str, prefix: str):
    norm_prefix = "/" + prefix.strip("/")
    if norm_prefix == "/":
        norm_prefix = ""

    class PrefixHandler(http.server.BaseHTTPRequestHandler):
        def log_message(self, fmt, *args):
            sys.stdout.write(f"[serve] {self.address_string()} - {fmt % args}\n")
            sys.stdout.flush()

        def _serve(self, head_only: bool):
            parsed = urllib.parse.urlsplit(self.path)
            req_path = posixpath.normpath(urllib.parse.unquote(parsed.path))
            if parsed.path.endswith("/") and not req_path.endswith("/"):
                req_path += "/"

            if norm_prefix:
                if req_path == norm_prefix:
                    self.send_response(301)
                    self.send_header("Location", norm_prefix + "/")
                    self.end_headers()
                    return
                if not req_path.startswith(norm_prefix + "/"):
                    self._send_404(head_only)
                    return
                rel = req_path[len(norm_prefix) + 1:]
            else:
                rel = req_path.lstrip("/")

            if ".." in rel.split("/"):
                self._send_404(head_only)
                return

            fs_path = os.path.join(root_dir, rel)
            if os.path.isdir(fs_path):
                if not req_path.endswith("/"):
                    self.send_response(301)
                    self.send_header("Location", req_path + "/")
                    self.end_headers()
                    return
                fs_path = os.path.join(fs_path, "index.html")

            if not os.path.isfile(fs_path):
                self._send_404(head_only)
                return

            self._send_file(fs_path, 200, head_only)

        def _send_404(self, head_only: bool):
            nf = os.path.join(root_dir, "404.html")
            if os.path.isfile(nf):
                self._send_file(nf, 404, head_only)
            else:
                body = b"404 Not Found\n"
                self.send_response(404)
                self.send_header("Content-Type", "text/plain; charset=utf-8")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                if not head_only:
                    self.wfile.write(body)

        def _send_file(self, path: str, code: int, head_only: bool):
            ext = os.path.splitext(path)[1].lower()
            ctype = MIME_MAP.get(ext, "application/octet-stream")
            with open(path, "rb") as f:
                data = f.read()
            self.send_response(code)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(data)))
            self.send_header("X-Content-Type-Options", "nosniff")
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            if not head_only:
                self.wfile.write(data)

        def do_GET(self):
            self._serve(False)

        def do_HEAD(self):
            self._serve(True)

    return PrefixHandler


class ReusableTCPServer(socketserver.TCPServer):
    allow_reuse_address = True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dir", required=True)
    ap.add_argument("--prefix", default="/gpui-c/")
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=8787)
    args = ap.parse_args()

    root = os.path.abspath(args.dir)
    if not os.path.isdir(root):
        sys.stderr.write(f"ERROR: directory does not exist: {root}\n")
        sys.exit(2)

    handler = make_handler(root, args.prefix)
    with ReusableTCPServer((args.host, args.port), handler) as httpd:
        pref = "/" + args.prefix.strip("/") + "/" if args.prefix.strip("/") else "/"
        print(f"Serving {root} at http://{args.host}:{args.port}{pref}")
        sys.stdout.flush()
        try:
            httpd.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
