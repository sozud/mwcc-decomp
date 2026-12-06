#!/usr/bin/env python3
"""Download the original compilers the native 3.0.1 020123 build reads data from:
mwccps2.exe 3.0.1 020123 (2002-01-23) into orig/PS2_3_0_1_020123/ and mwccps2.exe
3.0.1 build 145 (2005-02-09; the copied back end's data tables are read from it)
into orig/PS2_3_0_1_b145/.

    get_orig.py [-o DIR]

As tools/mwccps2/get_orig.py: decomp.me publishes its compilers as public
container images (ghcr.io/decompme/compilers/ps2/...), each a single layer;
the layer is fetched by its digest, checked, and the files taken from it.
"""

import argparse
import hashlib
import io
import json
import os
import tarfile
import urllib.request

REGISTRY = "https://ghcr.io"
HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
COMPILERS = {
    "PS2_3_0_1_020123": {
        "image": "decompme/compilers/ps2/mwcps2-3.0.1-020123",
        "layer": "sha256:f018f15d08d7be259e336ae0a3a22b1ea59b2ee1d35afa7325016848c0b8ca23",
        "prefix": "compilers/ps2/mwcps2-3.0.1-020123/",
        "files": {
            "mwccps2.exe": "488675890770ef9940a0db12ae2181e729bad55bccd8991e0d370754e4a021b8",
            "LMGR326B.dll": "cf78f32244ad6b5a716589403663030de9cb604f4027d0a3da92de2a91506d83",
        },
    },
    "PS2_3_0_1_b145": {
        "image": "decompme/compilers/ps2/mwcps2-3.0.1b145-050209",
        "layer": "sha256:5d4efb590797c2c7122d3dd286c377be11917ee892978fb5d5e2c61ee5f34ccb",
        "prefix": "compilers/ps2/mwcps2-3.0.1b145-050209/",
        "files": {
            "mwccps2.exe": "c42c6cc4428435b8e4fda0dcdc45208c60f0a25cf0c7bfa73824e1496e8e544b",
        },
    },
}


def get(url, headers=None):
    with urllib.request.urlopen(urllib.request.Request(url, headers=headers or {}), timeout=60) as r:
        return r.read()


def fetch(out, c):
    files = c["files"]
    if all(os.path.exists(os.path.join(out, f)) for f in files):
        have = {f: hashlib.sha256(open(os.path.join(out, f), "rb").read()).hexdigest() for f in files}
        if have == files:
            print(f"{out}: already there")
            return
    image, layer = c["image"], c["layer"]
    token = json.loads(get(f"{REGISTRY}/token?scope=repository:{image}:pull"))["token"]
    blob = get(f"{REGISTRY}/v2/{image}/blobs/{layer}", {"Authorization": f"Bearer {token}"})
    if "sha256:" + hashlib.sha256(blob).hexdigest() != layer:
        raise SystemExit(f"{image}: the layer doesn't match {layer}")
    os.makedirs(out, exist_ok=True)
    with tarfile.open(fileobj=io.BytesIO(blob), mode="r:gz") as tar:
        names = {m.name.lower(): m.name for m in tar.getmembers()}
        for name, sha in files.items():
            member = names.get((c["prefix"] + name).lower())
            if member is None:
                raise SystemExit(f"{image}: no {c['prefix'] + name} in the layer")
            data = tar.extractfile(member).read()
            if hashlib.sha256(data).hexdigest() != sha:
                raise SystemExit(f"{name}: SHA-256 mismatch")
            open(os.path.join(out, name), "wb").write(data)
    print(f"{out}: " + ", ".join(files))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-o", "--out", default=os.path.join(REPO, "orig"), help="parent directory (default: orig/)")
    a = ap.parse_args()
    for d, c in COMPILERS.items():
        fetch(os.path.join(a.out, d), c)


if __name__ == "__main__":
    main()
