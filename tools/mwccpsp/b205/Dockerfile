# Builds the native mwccpsp 3.0.1 build 205.
#
#   docker build -f tools/mwccpsp/b205/Dockerfile -t mwccpsp-b205 .
#   docker run --rm -v "$PWD/build:/out" mwccpsp-b205
FROM ubuntu:24.04

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        ca-certificates clang lld python3 \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
# the original, for the glue's data: decomp.me's public image, checked by digest
COPY tools/mwccpsp/b205/get_orig.py tools/mwccpsp/b205/get_orig.py
RUN python3 tools/mwccpsp/b205/get_orig.py && test -f orig/PSP_3_0_1_b205/mwccpsp.exe

COPY config config
COPY include include
COPY src src
COPY tools/mwccpsp tools/mwccpsp
# the address map reader (native_glue.py)
COPY tools/mwccps2/ps2_map.py tools/mwccps2/ps2_map.py
ARG JOBS
RUN python3 tools/mwccpsp/b205/native_b205.py -j "${JOBS:-$(nproc)}" -o /mwccpsp

CMD ["cp", "/mwccpsp", "/out/mwccpsp"]
