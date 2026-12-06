#!/usr/bin/env python3
"""Download the original Nintendo DS ARM compilers next to 3.0 build 137 (builds.py: b114, b126,
b131, b136, b138, b139) into orig/ARM_3_0_b<N>/.

    get_orig.py [-o DIR] N [N ...]

decomp.me publishes its compilers as public container images (github.com/decompme/compilers,
ghcr.io/decompme/compilers/nds_arm9/mwcc_30_<N>). Each image has a single layer, a tarball holding
compilers/nds_arm9/mwcc_30_<N>/; this fetches that layer by its digest (content-addressed, so the
image tag moving doesn't change what is fetched), checks it, and takes mwccarm.exe, the license
manager DLL it imports, and the license file shipped with it.
"""

import argparse
import hashlib
import io
import json
import os
import sys
import tarfile
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
sys.path.insert(0, HERE)
import builds  # noqa: E402

REGISTRY = "https://ghcr.io"


def get(url, headers=None):
    with urllib.request.urlopen(urllib.request.Request(url, headers=headers or {}), timeout=120) as r:
        return r.read()


def fetch(n, out):
    want = builds.files(n)
    if all(os.path.exists(os.path.join(out, f)) for f in want):
        have = {f: hashlib.sha256(open(os.path.join(out, f), "rb").read()).hexdigest() for f in want}
        if have == want:
            print(f"{out}: already there")
            return
    image = f"decompme/compilers/nds_arm9/{builds.image(n)}"
    layer = builds.BUILDS[n][2]
    prefix = f"compilers/nds_arm9/{builds.image(n)}/"
    token = json.loads(get(f"{REGISTRY}/token?scope=repository:{image}:pull"))["token"]
    blob = get(f"{REGISTRY}/v2/{image}/blobs/{layer}", {"Authorization": f"Bearer {token}"})
    if "sha256:" + hashlib.sha256(blob).hexdigest() != layer:
        raise SystemExit(f"{image}: the layer doesn't match {layer}")
    os.makedirs(out, exist_ok=True)
    with tarfile.open(fileobj=io.BytesIO(blob), mode="r:*") as tar:
        for name, sha in want.items():
            data = tar.extractfile(prefix + name).read()
            if hashlib.sha256(data).hexdigest() != sha:
                raise SystemExit(f"{name}: SHA-256 mismatch")
            open(os.path.join(out, name), "wb").write(data)
    print(f"{out}: " + ", ".join(want))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-o", "--out", help="the directory (one build only; default orig/ARM_3_0_b<N>)")
    ap.add_argument("build", type=int, nargs="+", choices=builds.NEIGHBOURS)
    a = ap.parse_args()
    if a.out and len(a.build) > 1:
        ap.error("-o takes one build")
    for n in a.build:
        fetch(n, a.out or os.path.join(REPO, "orig", builds.name(n)))


if __name__ == "__main__":
    main()
