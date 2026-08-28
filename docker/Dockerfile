# ARTH platform — single image: C++ engine + Python research/ops.
# Postgres accounting lives in docker/docker-compose.yml (separate service).
FROM ubuntu:24.04 AS base
RUN apt-get update && apt-get install -y --no-install-recommends \
    g++ clang make python3 python3-venv python3-pip ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app

# C++ engine (compiled with the repo Makefile)
COPY cpp cpp
COPY Makefile ./ 2>/dev/null || true
WORKDIR /app/cpp
RUN make -j"$(nproc)" bin/backtest bin/gen-market-data
WORKDIR /app

# Python research/ops tier
COPY python python
COPY config config
RUN python3 -m venv python/.venv \
    && python/.venv/bin/pip install --no-cache-dir numpy pandas pyyaml websockets

COPY scripts scripts
COPY sql sql
COPY docker/docker-compose.yml docker/

ENV PATH="/app/cpp/bin:${PATH}"
CMD ["/bin/bash"]
