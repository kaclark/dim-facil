FROM debian:bookworm-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends build-essential libsodium-dev libcurl4-openssl-dev libsqlite3-dev clang-15 lld-15 && rm -rf /var/lib/apt/lists/*
WORKDIR /build
COPY vendor vendor
COPY Makefile ./
COPY src/server.c src/library.h src/
RUN make server.o CC=clang-15
COPY src src/
RUN make dim CC=clang-15
RUN mkdir -p web && make web/app.wasm web/report.wasm
COPY web web
COPY tests tests
COPY docs/*.jpg docs/
COPY Dockerfile compose.yml compose.vaapi.yml LICENSE.md README.md restore.py .dockerignore ./
RUN tar -czf source.tar.gz src vendor Makefile tests docs web Dockerfile compose.yml compose.vaapi.yml LICENSE.md README.md restore.py .dockerignore && mv source.tar.gz web/

FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends ffmpeg libsqlite3-0 curl libsodium23 ca-certificates mesa-va-drivers intel-media-va-driver && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY --from=build /build/dim ./
COPY --from=build /build/web web
USER 1000:1000
EXPOSE 8000
HEALTHCHECK --interval=30s --start-period=5s --timeout=4s CMD curl -fsS http://127.0.0.1:8000/health || exit 1
CMD ["./dim"]
