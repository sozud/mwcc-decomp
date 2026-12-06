#!/usr/bin/env python3
"""Download the original Nintendo DS ARM compiler 3.0 build 137 (mwccarm.exe, 2008-01-26; the
community calls it "2.0sp2p2", Pokemon HeartGold/SoulSilver) into orig/ARM_3_0_b137/.

    get_orig.py [-o DIR]

decomp.me publishes its compilers as public container images (github.com/decompme/compilers,
ghcr.io/decompme/compilers/nds_arm9/mwcc_30_137). The image has a single layer, a tarball holding
compilers/nds_arm9/mwcc_30_137/; this fetches that layer by its digest (content-addressed, so the
image tag moving doesn't change what is fetched), checks it, and takes mwccarm.exe, the license
manager DLL it imports, and the license file shipped with it.
"""

import argparse
import hashlib
import io
import json
import os
import tarfile
import urllib.request

REGISTRY = "https://ghcr.io"
IMAGE = "decompme/compilers/nds_arm9/mwcc_30_137"
LAYER = "sha256:694496ead61a4f79446bd7140f1d4df099655f7dc9fcc1fee669aa1d5029d858"
PREFIX = "compilers/nds_arm9/mwcc_30_137/"
FILES = {
    "mwccarm.exe": "b1da5a2f191d1cdea3fd078cedc9c504de46609642ae8e44c015014cef5419a7",
    "LMGR8C.dll": "5e675fab488177d5e285d2033d09db9e144f5a50cfb78aed176c5b1715e5afd9",
    "license.dat": "c41e6078f59e1fe6f26859fc786176d9379f369574fddae14ffc721b6ddf1478",
}

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))


def get(url, headers=None):
    with urllib.request.urlopen(urllib.request.Request(url, headers=headers or {}), timeout=120) as r:
        return r.read()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-o", "--out", default=os.path.join(REPO, "orig", "ARM_3_0_b137"))
    a = ap.parse_args()
    if all(os.path.exists(os.path.join(a.out, f)) for f in FILES):
        have = {f: hashlib.sha256(open(os.path.join(a.out, f), "rb").read()).hexdigest() for f in FILES}
        if have == FILES:
            print(f"{a.out}: already there")
            return
    token = json.loads(get(f"{REGISTRY}/token?scope=repository:{IMAGE}:pull"))["token"]
    blob = get(f"{REGISTRY}/v2/{IMAGE}/blobs/{LAYER}", {"Authorization": f"Bearer {token}"})
    if "sha256:" + hashlib.sha256(blob).hexdigest() != LAYER:
        raise SystemExit(f"{IMAGE}: the layer doesn't match {LAYER}")
    os.makedirs(a.out, exist_ok=True)
    with tarfile.open(fileobj=io.BytesIO(blob), mode="r:*") as tar:
        for name, sha in FILES.items():
            data = tar.extractfile(PREFIX + name).read()
            if hashlib.sha256(data).hexdigest() != sha:
                raise SystemExit(f"{name}: SHA-256 mismatch")
            open(os.path.join(a.out, name), "wb").write(data)
    print(f"{a.out}: " + ", ".join(FILES))


if __name__ == "__main__":
    main()
