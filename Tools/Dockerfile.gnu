# Build context may be empty: the image contains only the toolchain.
FROM ubuntu:24.04@sha256:b70dd3c4c01054b2d52f59986b17a9b070612a0a8eee1bc8a8dde885bd120e18

RUN apt-get update \
    && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        gcc-arm-none-eabi=15:13.2.rel1-2 \
        binutils-arm-none-eabi=2.42-1ubuntu1+23 \
        libnewlib-arm-none-eabi=4.4.0.20231231-2 \
        libnewlib-dev=4.4.0.20231231-2 \
        make=4.3-4.1build2 \
        python3=3.12.3-0ubuntu2.1 \
        python3.12=3.12.3-1ubuntu0.19 \
    && rm -rf /var/lib/apt/lists/*
