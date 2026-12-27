#!/usr/bin/env python3
"""Packs built plugins and writes the repository file GMM reads.

make_repo.py --out DIR --base-url URL --commit SHA --build PLATFORM=DIR ...

A plugin is listed for every platform whose build folder holds its library.
"""
import argparse
import datetime
import hashlib
import json
import pathlib
import sys
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
SUFFIX = {"linux-x86_64": ".so", "windows-x86_64": ".dll"}


def pack(plugin, platform, build, out):
    library = plugin["library"] + SUFFIX[platform]
    found = sorted(p for p in build.rglob(library) if p.is_file())
    if not found:
        return None
    name = f"{plugin['id']}-{plugin['version']}-{platform}.zip"
    with zipfile.ZipFile(out / name, "w", zipfile.ZIP_DEFLATED) as archive:
        archive.write(found[0], library)
        for inside, source in plugin.get("data", {}).items():
            archive.write(ROOT / source, inside)
    return name


def make(index, builds, out, base_url, commit, today):
    out.mkdir(parents=True, exist_ok=True)
    plugins = []
    for plugin in index["plugins"]:
        files = []
        for platform, build in builds.items():
            name = pack(plugin, platform, build, out)
            if name:
                data = (out / name).read_bytes()
                files.append({"platform": platform, "url": f"{base_url}/{name}",
                              "sha256": hashlib.sha256(data).hexdigest(),
                              "size": len(data)})
        if not files:
            sys.exit(f"{plugin['id']}: no built library for any platform")
        entry = {k: v for k, v in plugin.items()
                 if k not in ("version", "requires", "library", "data")}
        entry["versions"] = [{"version": plugin["version"], "commit": commit,
                              "released": today, "requires": plugin["requires"],
                              "files": files}]
        plugins.append(entry)
    repo = {"schema": index["schema"], "name": index["name"], "plugins": plugins}
    (out / "repo.json").write_text(json.dumps(repo, indent=2) + "\n")
    return repo


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", type=pathlib.Path, required=True)
    parser.add_argument("--base-url", required=True)
    parser.add_argument("--commit", required=True)
    parser.add_argument("--build", action="append", required=True)
    args = parser.parse_args()
    builds = {}
    for item in args.build:
        platform, _, folder = item.partition("=")
        if platform not in SUFFIX:
            sys.exit(f"unknown platform {platform}")
        builds[platform] = pathlib.Path(folder)
    index = json.loads((ROOT / "repo/plugins.json").read_text())
    make(index, builds, args.out, args.base_url.rstrip("/"), args.commit,
         datetime.date.today().isoformat())


if __name__ == "__main__":
    main()
