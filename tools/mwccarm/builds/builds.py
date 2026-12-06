"""The mwccarm 3.0 builds next to b137 that this tree builds as deltas on b137 (tools/mwccarm/b137):
each one's decomp.me image and the files taken from it (get_orig.py), and what it is called.

Every one is b137's sources with -DMWCCARM_BUILD=<n> (include/compiler/mwcc_core.h: ARM_SINCE,
ARM_BEFORE), its own original in orig/<name>/, and b137's map moved to it in
config/<name>/ (gen_config.py), <name> being ARM_3_0_b<n> or, for the 2.0 line, ARM_2_0_b<n>.
"""

# the license manager DLL and license file are the same in every image
LMGR = {
    "LMGR8C.dll": "5e675fab488177d5e285d2033d09db9e144f5a50cfb78aed176c5b1715e5afd9",
    "license.dat": "c41e6078f59e1fe6f26859fc786176d9379f369574fddae14ffc721b6ddf1478",
}

# build: (date, community name and user, image layer digest, mwccarm.exe SHA-256); 2.0 builds
# (2.0.0.N, CodeWarrior for DS 1.2) are numbered below 100, 3.0 builds (3.0.0.N) from 114
BUILDS = {
    72: (
        "2005-05-13",
        "1.2base",
        "sha256:15c3558047ad1bbccf2ed4c020be8c3838171a512d3c34b9c39f0734f4b6640e",
        "87b4f748825ded418355e4ae35e032ce8b27c083cc4c60598ce2a75d346e4399",
    ),
    82: (
        "2005-10-11",
        "1.2sp2p3",
        "sha256:1f515ec88a465bc27b906ed60bde40fdd87590bc2f881320e397dfc4f2284b9f",
        "a0db9f5dd49ceb619dbc64993660b39f96cca10821a698a9859824e2d4ae2a81",
    ),
    87: (
        "2006-04-07",
        "1.2sp4",
        "sha256:52adebd011a46dd5f5859ce68d3cefb00fc2118804b480288e9bedb8776c00ae",
        "875edcddbc579a41625ac2fb7398520f9e4698301f6876e3141cea0ee9f3024d",
    ),
    114: (
        "2006-03-30",
        "2.0base",
        "sha256:65a4b363bb5fb3c86b3201b61403aa4a73fcf9fc95a2e9096c2e6a4e2528c82a",
        "7150fa4fe4cb6db6867ac530ec1a0754f6ca4df92868d963a7875196f9222880",
    ),
    126: (
        "2006-10-13",
        "2.0sp1p2",
        "sha256:6634c5e75cc240bb422533b1bc57d2d583d47005d84ce54e678a1b6ef04d25e3",
        "e66b7495f596d18f8fcc82cdfc3a4af77f15790d96f1aace93e4502ff439a87a",
    ),
    131: (
        "2007-04-03",
        "2.0sp1p5, Sonic Rush Adventure",
        "sha256:9a8b068776d6c70ca7a174f89ee13cf01d2496267371d48c312fd57ce9191574",
        "89b2fc16c7f1f29ede1e52bdee5bc8ae4d63fe7e50d8074354dfd92c43d47aca",
    ),
    136: (
        "2007-10-01",
        "2.0sp2",
        "sha256:066d7f89b2274353396dbbb546556ea281fbd437f1d86c64a2351971bfa6c9d8",
        "3d97f6ed0a43d131173fc3b15cd3442f38d85fc6059b3fa709139be70fe8532e",
    ),
    138: (
        "2008-04-07",
        "2.0sp2p3",
        "sha256:722b62dcc4a48d3e274bd8749c519e6a55176d96d265f8844886c08947b004bb",
        "900e6b2ce072b5c178e98d47468f83caa8156eda7fb2e1efa786535b73cf86f2",
    ),
    139: (
        "2009-05-29",
        "2.0sp2p4",
        "sha256:e6fdbbb26fd58cbb366a4c1b89c1bf1665d51161edf38752761068c0d8ca98fc",
        "6026d180647c2edce21901135e638960567277f615db318ec461be7e2d23c914",
    ),
}
NEIGHBOURS = tuple(BUILDS)


# files an image has in place of the usual ones
OWN = {87: {"LMGR8C.dll": "996041141858fd4724ec36add0913755a0067498b93271d7d26e4a1bfa04a561"}}


def line(n):
    """2 for a 2.0.0.N build, 3 for a 3.0.0.N one"""
    return 2 if n < 100 else 3


def name(n):
    """the build's directory under orig/, config/ and build/: ARM_3_0_b137, ARM_2_0_b87"""
    return f"ARM_{line(n)}_0_b{n}"


def image(n):
    """its decomp.me compiler id: mwcc_30_137, mwcc_20_87"""
    return f"mwcc_{line(n)}0_{n}"


def files(n):
    """{file name: SHA-256} of what get_orig.py takes from build n's image"""
    return {"mwccarm.exe": BUILDS[n][3], **LMGR, **OWN.get(n, {})}
