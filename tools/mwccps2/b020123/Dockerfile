# Builds the native mwccps2 3.0.1 020123.
#
#   docker build -f tools/mwccps2/b020123/Dockerfile -t mwccps2-b020123 .
#   docker run --rm -v "$PWD/build:/out" mwccps2-b020123
FROM ubuntu:24.04

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        ca-certificates clang lld python3 \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
# the originals, for the glue's data: decomp.me's public images, checked by digest
COPY tools/mwccps2/b020123/get_orig.py tools/mwccps2/b020123/get_orig.py
RUN python3 tools/mwccps2/b020123/get_orig.py && test -f orig/PS2_3_0_1_020123/mwccps2.exe \
    && test -f orig/PS2_3_0_1_b145/mwccps2.exe

COPY include include
COPY src src
COPY tools/mwccpsp tools/mwccpsp
COPY tools/mwccps2/native_core.py tools/mwccps2/native_core.py
COPY tools/mwccps2/b020123 tools/mwccps2/b020123
ARG JOBS
RUN python3 tools/mwccps2/b020123/native_b020123.py -j "${JOBS:-$(nproc)}" -o /mwccps2-b020123

CMD ["cp", "/mwccps2-b020123", "/out/mwccps2-b020123"]
