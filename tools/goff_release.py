"""Turns dist/client and dist/server into a GitHub release the launcher can update from.

Each build is cut into 4 MiB chunks identified by SHA-256. Only chunks that earlier releases
do not already hold are uploaded (as "packs" under GitHub's 2 GB asset limit). The manifest
says where every chunk lives, so a player downloads just the chunks they are missing, using
HTTP range requests. Needs: python 3.9+, the GitHub CLI (gh) logged in.

  python tools/goff_release.py            # version from the VERSION file, publishes a release
  python tools/goff_release.py --dry-run  # build manifests and packs, upload nothing
"""
import argparse, hashlib, json, os, subprocess, sys, zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CHUNK = 4 * 1024 * 1024
PACK_LIMIT = 1_900_000_000
REPO = "eis-datwood/open-goffstown"
BUILDS = {"client": ("OpenGoffstown.exe", ROOT / "dist/client"), "server": ("OpenGoffstownServer.exe", ROOT / "dist/server")}


def sh(*cmd, check=True, capture=False):
    return subprocess.run(cmd, check=check, capture_output=capture, text=True)


def known_chunks(tag_filter=None):
    """Chunks already stored in earlier releases: hash -> location. Read from their manifests."""
    known = {}
    out = sh("gh", "release", "list", "--repo", REPO, "--json", "tagName", "--limit", "100", check=False, capture=True)
    if out.returncode:
        return known
    tmp = ROOT / "dist/_old"
    tmp.mkdir(parents=True, exist_ok=True)
    for rel in json.loads(out.stdout or "[]"):
        for name in BUILDS:
            f = tmp / f"{rel['tagName']}-{name}.json"
            if not f.exists():
                sh("gh", "release", "download", rel["tagName"], "--repo", REPO, "--pattern", f"manifest-{name}.json", "--output", str(f), check=False, capture=True)
            if f.exists() and f.stat().st_size:
                for fe in json.loads(f.read_text())["files"]:
                    for c in fe["chunks"]:
                        known.setdefault(c["h"], c["loc"])
    return known


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--notes", default="")
    ap.add_argument("--prerelease", action="store_true", help="mark the release as a pre-release")
    ap.add_argument("--client", help="build folder to publish instead of dist/client (for tests)")
    ap.add_argument("--out", help="folder for the generated assets instead of dist/release (for tests)")
    args = ap.parse_args()
    if args.client:
        BUILDS["client"] = (BUILDS["client"][0], Path(args.client).resolve())
        BUILDS.pop("server", None)
    version = (ROOT / "VERSION").read_text().strip()
    tag = f"v{version}"
    known = {} if args.dry_run and args.client else known_chunks()
    work = Path(args.out).resolve() if args.out else ROOT / "dist/release"
    work.mkdir(parents=True, exist_ok=True)
    for old in work.glob("*"):
        old.unlink()

    pack_no, pack, pack_size = 0, None, 0
    new_packs, assets = [], []

    def put(blob):
        nonlocal pack_no, pack, pack_size
        if pack is None or pack_size + len(blob) > PACK_LIMIT:
            if pack: pack.close()
            pack_no += 1
            name = f"pack-{version}-{pack_no:02d}.bin"
            pack, pack_size = open(work / name, "wb"), 0
            new_packs.append(name)
        offset = pack_size
        pack.write(blob)
        pack_size += len(blob)
        return {"tag": tag, "asset": new_packs[-1], "off": offset, "len": len(blob)}

    for name, (exe, folder) in BUILDS.items():
        if not folder.exists():
            print(f"skip {name}: {folder} not built"); continue
        files, fresh = [], 0
        for path in sorted(p for p in folder.rglob("*") if p.is_file()):
            rel = path.relative_to(folder).as_posix()
            # Local play creates logs, settings, crash reports and saves alongside the game.
            if "saved" in rel.lower().split("/") or path.suffix.lower() in {".pdb", ".log", ".dmp"}:
                continue
            if path.name.startswith("Manifest_") and path.suffix == ".txt":
                continue
            chunks = []
            with open(path, "rb") as f:
                while data := f.read(CHUNK):
                    h = hashlib.sha256(data).hexdigest()
                    if h not in known:
                        z = zlib.compress(data, 6)
                        raw = len(z) >= len(data)
                        loc = put(data if raw else z)
                        loc["z"] = 0 if raw else 1
                        known[h] = loc
                        fresh += len(data)
                    chunks.append({"h": h, "n": len(data), "loc": known[h]})
            files.append({"path": rel, "size": path.stat().st_size, "chunks": chunks})
        run = next((f["path"] for f in files if f["path"].endswith(exe)), exe)
        (work / f"manifest-{name}.json").write_text(json.dumps({"version": version, "run": run, "files": files}, separators=(",", ":")))
        print(f"{name}: {len(files)} files, {fresh/1e6:.1f} MB new data")
    if pack: pack.close()
    assets = sorted(work.glob("*"))
    print("assets:", ", ".join(f"{a.name} ({a.stat().st_size/1e6:.1f} MB)" for a in assets))
    if args.dry_run:
        return
    sh("git", "tag", tag, check=False)
    sh("git", "push", "origin", tag, check=False)
    sh("gh", "release", "create", tag, "--repo", REPO, "--title", f"Open Goffstown {version}", *(["--prerelease"] if args.prerelease else []), "--notes", args.notes or f"Build {version}", *map(str, assets))
    print("Published", tag)


if __name__ == "__main__":
    sys.exit(main())
