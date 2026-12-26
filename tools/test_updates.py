"""Exercise real release packs on loopback in disposable installs."""
import argparse
import hashlib
import http.server
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
import threading
import time


class PackServer(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        asset = self.path.split("/")[-1]
        assert re.fullmatch(r"pack-[\d.-]+\.bin", asset)
        start, end = map(int, self.headers["Range"][6:].split("-"))
        path = self.server.folder / asset
        with path.open("rb") as f:
            f.seek(start)
            data = f.read(end - start + 1)
        with self.server.lock:
            self.server.requests += 1
            self.server.total += len(data)
            if self.server.corrupt:
                data = bytes([data[0] ^ 1]) + data[1:]
        self.send_response(206)
        self.send_header("Content-Range", f"bytes {start}-{end}/{path.stat().st_size}")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)


def install(exe, folder, dest, corrupt=False, interrupt=False):
    manifest = folder / "manifest-client.json"
    target = json.loads(manifest.read_text())
    log = dest.parent / "update.log"
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), PackServer) as server:
        server.folder = folder
        server.total = server.requests = 0
        server.corrupt = corrupt
        server.lock = threading.Lock()
        threading.Thread(target=server.serve_forever, daemon=True).start()
        env = dict(os.environ, GOFF_TEST_MANIFEST=str(manifest.resolve()),
                   GOFF_TEST_BASE=f"http://127.0.0.1:{server.server_port}")
        start = time.monotonic()
        try:
            with subprocess.Popen([exe, "--update-only", "--dir", dest, "--log", log],
                                  env=env) as result:
                if interrupt:
                    while result.poll() is None and time.monotonic() - start < 60:
                        if any(p.stat().st_size > 8_000_000 for p in dest.rglob("*.ucas.part")):
                            result.kill()
                            result.wait()
                            print("Interrupted during archive reconstruction", flush=True)
                            return
                        time.sleep(.02)
                    raise AssertionError("Missed interruption")
                result.wait(timeout=300)
        finally:
            server.shutdown()
        print(folder, round(server.total / 1e6, 3), "MB", server.requests,
              "requests", round(time.monotonic() - start, 2), "seconds", flush=True)
    if corrupt:
        assert result.returncode and "FAILED" in log.read_text()
        return
    assert result.returncode == 0, log.read_text()[-500:]
    assert (dest / ".version").read_text().strip() == target["version"]
    for file in target["files"]:
        with (dest / file["path"]).open("rb") as stream:
            for chunk in file["chunks"]:
                assert hashlib.sha256(stream.read(chunk["n"])).hexdigest() == chunk["h"]
            assert not stream.read(1)
    return server.total


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("target", type=Path)
    parser.add_argument("previous", type=Path, nargs="*")
    args = parser.parse_args()
    for prior in [*args.previous, None]:
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "game"
            if prior:
                install(args.exe, prior, dest)
            save = dest / "Windows/OpenGoffstown/Saved/SaveGames/probe.sav"
            save.parent.mkdir(parents=True, exist_ok=True)
            save.write_bytes(b"preserve")
            install(args.exe, args.target, dest)
            assert save.read_bytes() == b"preserve"
            assert install(args.exe, args.target, dest) == 0
            archive = max(dest.rglob("*.ucas"), key=lambda p: p.stat().st_size)
            with archive.open("r+b") as f:
                f.seek(100000)
                value = f.read(1)[0]
                f.seek(100000)
                f.write(bytes([value ^ 1]))
            install(args.exe, args.target, dest, corrupt=True)
            install(args.exe, args.target, dest, interrupt=True)
            with archive.open("rb") as f:
                f.seek(100000)
                assert f.read(1) == bytes([value ^ 1])
            assert 0 < install(args.exe, args.target, dest) < 5_000_000
            assert save.read_bytes() == b"preserve"


if __name__ == "__main__":
    main()
