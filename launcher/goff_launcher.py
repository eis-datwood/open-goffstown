"""Open Goffstown launcher: checks GitHub for the newest release, downloads only the chunks
that changed, verifies them, then starts the game (or the dedicated server with --server).

  python goff_launcher.py                 # update and play
  python goff_launcher.py --server        # update and run the dedicated server
  python goff_launcher.py --check         # only report whether an update exists
  python goff_launcher.py --args "-log"   # extra arguments for the game
Installed files go in ./game next to this script. --server runs the same build headless.
"""
import argparse, hashlib, json, os, subprocess, sys, urllib.request, zlib
from pathlib import Path

REPO = "eis-datwood/open-goffstown"
HOME = Path(__file__).resolve().parent
UA = {"User-Agent": "open-goffstown-launcher"}


def get(url, headers=None):
    req = urllib.request.Request(url, headers={**UA, **(headers or {})})
    return urllib.request.urlopen(req, timeout=60)


def chunk_hashes(path, sizes):
    """Hashes of the chunks of an existing file, so unchanged parts are kept."""
    out = []
    try:
        with open(path, "rb") as f:
            for n in sizes:
                data = f.read(n)
                out.append(hashlib.sha256(data).hexdigest() if len(data) == n else None)
    except OSError:
        out = [None] * len(sizes)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--server", action="store_true")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--no-launch", action="store_true")
    ap.add_argument("--args", default="")
    a = ap.parse_args()
    kind = "client"   # the server is the same build, run headless
    dest = HOME / "game"

    try:
        rel = json.load(get(f"https://api.github.com/repos/{REPO}/releases/latest"))
        asset = next(x for x in rel["assets"] if x["name"] == f"manifest-{kind}.json")
        man = json.load(get(asset["browser_download_url"]))
    except Exception as e:
        print("Could not check for updates (", e, "). Starting the installed version.")
        man = None
    stamp = dest / ".version"
    have = stamp.read_text().strip() if stamp.exists() else None
    if man:
        print(f"Latest: {man['version']}   Installed: {have or 'none'}")
        if a.check:
            return
        if have != man["version"]:
            update(man, dest)
            stamp.write_text(man["version"])
        run = man["run"]
        (dest / ".run").write_text(run)
    elif (dest / ".run").exists():
        run = (dest / ".run").read_text()
    else:
        sys.exit("Nothing installed and no connection to GitHub.")
    if a.no_launch:
        return
    exe = dest / run
    print("Starting", exe)
    cmd = [str(exe), *a.args.split()]
    if a.server:
        cmd += ["/Game/OpenGoffstown/LocalGIS/AleneTown?listen","-nullrhi","-nosound","-log","-goffserver"]
    subprocess.Popen(cmd, cwd=exe.parent)


def update(man, dest):
    todo, total, got = [], 0, 0
    for fe in man["files"]:
        path = dest / fe["path"]
        have = chunk_hashes(path, [c["n"] for c in fe["chunks"]]) if path.exists() else [None] * len(fe["chunks"])
        need = [i for i, c in enumerate(fe["chunks"]) if have[i] != c["h"]]
        total += sum(fe["chunks"][i]["loc"]["len"] for i in need)
        if need or not path.exists() or path.stat().st_size != fe["size"]:
            todo.append((fe, need))
    print(f"Downloading {total/1e6:.1f} MB for {len(todo)} file(s)")
    for fe, need in todo:
        path = dest / fe["path"]
        path.parent.mkdir(parents=True, exist_ok=True)
        tmp = path.with_suffix(path.suffix + ".part")
        if path.exists():
            os.replace(path, tmp)
        else:
            tmp.touch()
        old = open(tmp, "rb")
        with open(path, "wb") as out:
            offs = 0
            for i, c in enumerate(fe["chunks"]):
                if i in need:
                    blob = fetch(c)
                    data = zlib.decompress(blob) if c["loc"].get("z") else blob
                    got += len(blob)
                    print(f"\r{got/max(total,1)*100:5.1f}%  {fe['path'][-50:]:50}", end="", flush=True)
                else:
                    old.seek(offs); data = old.read(c["n"])
                if hashlib.sha256(data).hexdigest() != c["h"]:
                    old.close(); sys.exit(f"\nCorrupt download in {fe['path']}; run again.")
                out.write(data)
                offs += c["n"]
        old.close()
        tmp.unlink(missing_ok=True)
    keep = {fe["path"] for fe in man["files"]}
    for p in dest.rglob("*"):
        if p.is_file() and p.name not in (".version", ".run") and p.relative_to(dest).as_posix() not in keep:
            p.unlink()
    print("\nUp to date.")


def fetch(c):
    loc = c["loc"]
    url = f"https://github.com/{REPO}/releases/download/{loc['tag']}/{loc['asset']}"
    rng = {"Range": f"bytes={loc['off']}-{loc['off']+loc['len']-1}"}
    for attempt in range(4):
        try:
            data = get(url, rng).read()
            if len(data) == loc["len"]:
                return data
        except Exception:
            pass
    sys.exit("\nDownload failed.")


if __name__ == "__main__":
    main()
