"""Test the CyImageLab client against a real CyModelHub service with an empty profile."""

import os
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
from threading import Thread
import time


class ModelSource(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path != "/downloaded.bin":
            self.send_error(404)
            return
        if self.headers.get("Range") == "bytes=0-0":
            self.send_response(206)
            self.send_header("Content-Range", "bytes 0-0/3")
            self.send_header("Content-Length", "1")
            self.end_headers()
            self.wfile.write(b"d")
            return
        self.server.downloads += 1
        time.sleep(0.3)  # Keep the first request in flight while the second caller joins.
        self.send_response(200)
        self.send_header("Content-Length", "3")
        self.end_headers()
        self.wfile.write(b"def")

    def log_message(self, format, *args):
        pass


def main():
    test = Path(sys.argv[1]).resolve()
    service = Path(sys.argv[2]).resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="cyimagelab-hub-test-") as temporary:
        root = Path(temporary).resolve()
        (root / "hub").mkdir()
        env = {**os.environ, "CYMODELHUB_DATA": str(root / "hub"),
               "CYMODELHUB_SERVICE": str(root / "missing-service.exe")}
        instance = subprocess.Popen([str(service), "--data", env["CYMODELHUB_DATA"], "--no-scan"],
                                    env=env, creationflags=subprocess.CREATE_NO_WINDOW)
        try:
            deadline = time.monotonic() + 15
            while not (root / "hub" / "service.json").exists():
                if time.monotonic() > deadline or instance.poll() is not None:
                    raise RuntimeError("The isolated CyModelHub service did not start.")
                time.sleep(0.1)
            with ThreadingHTTPServer(("127.0.0.1", 0), ModelSource) as source:
                source.downloads = 0
                server = Thread(target=source.serve_forever, daemon=True)
                server.start()
                url = f"http://127.0.0.1:{source.server_port}/downloaded.bin"
                try:
                    subprocess.run([str(test), "--model-hub", str(root), sys.executable, url],
                                   env=env, timeout=45, check=True)
                    if source.downloads != 1:
                        raise RuntimeError(f"Expected one shared download, got {source.downloads}.")
                finally:
                    source.shutdown()
                    server.join()
            if instance.poll() is not None:
                raise RuntimeError("The client stopped the shared service.")
            weights = root / "hub" / "models" / "shared-fixture" / "fixture.bin"
            worker = Path(__file__).resolve().parents[2] / "workers" / "local_models.py"
            snapshot = runpy.run_path(str(worker))["snapshot"]
            with snapshot([{"file": weights.name, "path": str(weights)}], root) as model:
                if model != weights.parent:
                    raise RuntimeError("The Python loader staged an already shared model.")
            missing = {**env, "CYMODELHUB_DATA": str(root / "absent-hub")}
            subprocess.run([str(test), "--model-hub", str(root), sys.executable, ""],
                           env=missing, timeout=15, check=True)
        finally:
            instance.terminate()
            instance.wait(timeout=5)


if __name__ == "__main__":
    main()
