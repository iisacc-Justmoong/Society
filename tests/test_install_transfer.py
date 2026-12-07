"""Exercise Society's installer transfer against an in-process loopback server."""

from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import subprocess
import sys
import threading
import time


PAYLOAD = b"Society installer fixture"


class Handler(BaseHTTPRequestHandler):
    """Provide successful and adversarial responses without external services."""

    requests = []

    def do_GET(self):
        self.requests.append(self.path)
        if self.path == "/redirect":
            self.send_response(302)
            self.send_header("Location", "/success")
            self.send_header("Content-Length", str(len(PAYLOAD)))
            self.end_headers()
            try:
                self.wfile.write(PAYLOAD)
            except (BrokenPipeError, ConnectionResetError):
                pass
            return
        if self.path == "/error":
            self.send_response(404)
            self.send_header("Content-Length", str(len(PAYLOAD)))
            self.end_headers()
            try:
                self.wfile.write(PAYLOAD)
            except (BrokenPipeError, ConnectionResetError):
                pass
            return
        self.send_response(200)
        self.send_header("Content-Length", str(len(PAYLOAD)))
        self.end_headers()
        try:
            if self.path == "/cancel-after-data":
                self.wfile.write(PAYLOAD[:5])
                self.wfile.flush()
                time.sleep(0.2)
                self.wfile.write(PAYLOAD[5:])
            else:
                self.wfile.write(PAYLOAD[:5] if self.path == "/short" else PAYLOAD)
        except (BrokenPipeError, ConnectionResetError):
            pass  # The bounded client is expected to stop oversized transfers.
        self.close_connection = True

    def log_message(self, format, *args):
        pass


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: test_install_transfer.py <test executable>")
    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        base = f"http://127.0.0.1:{server.server_port}"
        for mode in ("success", "redirect", "error", "short", "oversize", "write-error", "cancelled", "cancel-after-data", "start-error"):
            before = len(Handler.requests)
            subprocess.run([sys.argv[1], f"{base}/{mode}", mode], check=True, timeout=20)
            observed = Handler.requests[before:]
            if mode in ("cancelled", "start-error") and observed:
                raise AssertionError(f"A request was sent without admission: {observed}")
            if mode == "redirect" and observed != ["/redirect"]:
                raise AssertionError(f"A redirect was followed: {observed}")
    finally:
        server.shutdown()
        thread.join()
        server.server_close()


if __name__ == "__main__":
    main()
