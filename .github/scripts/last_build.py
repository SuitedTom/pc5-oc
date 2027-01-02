#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The build before this one, which the update zip is made against (tools/make-update.py).

    last_build.py REPO VERSION OUT.zip

Of REPO's releases (SuitedTom/pc5-oc), full releases and pre-releases alike, takes the newest one
older than VERSION with PC5 Private's own version ("v1.0.8", three numbers: its builds before it
had one were "v2.7.4.7", and its updater skips those too). Downloads its PPSA99018.zip to OUT.zip,
checks it against the SHA-256 GitHub lists, and prints its version, without the v. Prints nothing
when there is no such build.

GITHUB_TOKEN, when it is set, asks GitHub's API as the workflow, which may ask more often."""
import hashlib
import json
import os
import re
import sys
import urllib.request
from pathlib import Path

APP = "PPSA99018.zip"


def numbers(tag: str):
    """(1, 0, 8) for "v1.0.8" or "1.0.8"; None for anything else."""
    found = re.fullmatch(r"v?(\d+)\.(\d+)\.(\d+)", tag or "")
    return tuple(int(part) for part in found.groups()) if found else None


def before(releases: list, version: str):
    """The release to update from, and its app zip among its files: (release, asset), or None."""
    this, best = numbers(version), None
    for release in releases:
        its = numbers(release.get("tag_name"))
        if its is None or its >= this or release.get("draft"):
            continue
        app = next((asset for asset in release.get("assets") or [] if asset.get("name") == APP), None)
        if app and (best is None or its > numbers(best[0]["tag_name"])):
            best = release, app
    return best


def main(argv: list) -> int:
    repo, version, out = argv[1], argv[2], Path(argv[3])
    if numbers(version) is None:
        sys.exit(f"last_build: {version} isn't a version like 1.0.8")
    headers = {"Accept": "application/vnd.github+json", "User-Agent": "pc5-private-build", "X-GitHub-Api-Version": "2022-11-28"}
    if os.environ.get("GITHUB_TOKEN"):
        headers["Authorization"] = f"Bearer {os.environ['GITHUB_TOKEN']}"
    with urllib.request.urlopen(urllib.request.Request(f"https://api.github.com/repos/{repo}/releases?per_page=30", headers=headers),
                                timeout=60) as answer:
        found = before(json.load(answer), version)
    if not found:
        return 0
    release, app = found
    # Downloaded as anyone does, without the token: GitHub sends it on to a server of its own.
    digest, request = hashlib.sha256(), urllib.request.Request(app["browser_download_url"], headers={"User-Agent": "pc5-private-build"})
    with urllib.request.urlopen(request, timeout=300) as source, out.open("wb") as target:
        while chunk := source.read(1 << 20):
            digest.update(chunk)
            target.write(chunk)
    listed = app.get("digest") or ""
    if out.stat().st_size != app["size"] or (listed.startswith("sha256:") and listed != f"sha256:{digest.hexdigest()}"):
        sys.exit(f"last_build: {release['tag_name']}'s {APP} didn't come whole")
    print(release["tag_name"].lstrip("v"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
