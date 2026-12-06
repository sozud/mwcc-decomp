# Builds the native mwccpsp 3.0.1 build 201.
#
#   docker build -f tools/mwccpsp/b201/Dockerfile -t mwccpsp-b201 .
#   docker run --rm -v "$PWD/build:/out" mwccpsp-b201
FROM ubuntu:24.04

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        ca-certificates clang lld python3 \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
# the original, for the glue's data: decomp.me's public image, checked by digest
COPY tools/mwccpsp/b201/get_orig.py tools/mwccpsp/b201/get_orig.py
RUN python3 tools/mwccpsp/b201/get_orig.py && test -f orig/PSP_3_0_1_b201/mwccpsp.exe

COPY config config
COPY include include
COPY src src
COPY tools/mwccpsp tools/mwccpsp
# the address map reader (native_glue.py)
COPY tools/mwccps2/ps2_map.py tools/mwccps2/ps2_map.py
ARG JOBS
RUN python3 tools/mwccpsp/b201/native_b201.py -j "${JOBS:-$(nproc)}" -o /mwccpsp

CMD ["cp", "/mwccpsp", "/out/mwccpsp"]
