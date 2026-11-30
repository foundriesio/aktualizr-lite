FROM golang:1.27.3-bookworm AS build
# release-1.0 tip (f0e62f4) has no tag/release binary yet, so build fioserver from source.
ARG UPDATE_SERVER_COMMIT=f0e62f4cd04051019ad58d8c330b82a4fad7e598
# The server embeds UI assets tracked in Git LFS, so fetch them before building.
RUN apt-get update && apt-get install -y --no-install-recommends git-lfs && rm -rf /var/lib/apt/lists/*
RUN git clone https://github.com/foundriesio/update-server.git /src \
    && git -C /src checkout ${UPDATE_SERVER_COMMIT} \
    && git -C /src lfs pull \
    && cd /src && go build -ldflags "-X=github.com/foundriesio/update-server/version.Version=${UPDATE_SERVER_COMMIT}" \
        -o /usr/local/bin/fioserver github.com/foundriesio/update-server/cmd/server

FROM debian:bookworm-slim

RUN apt-get update && apt-get install -y --no-install-recommends \
        ca-certificates \
        curl \
        openssl \
    && rm -rf /var/lib/apt/lists/*

COPY --from=build /usr/local/bin/fioserver /usr/local/bin/fioserver

COPY entrypoint.sh /entrypoint.sh
RUN chmod +x /entrypoint.sh

# 8080: web UI + user-facing management API. 8443: mTLS device gateway API.
EXPOSE 8080 8443

ENTRYPOINT ["/entrypoint.sh"]
