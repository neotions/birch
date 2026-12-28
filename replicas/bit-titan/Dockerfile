# Build context: build/linux-dedicated on the Ubuntu host.
FROM ubuntu:24.04
LABEL org.opencontainers.image.version="0.22.0" org.birch.engine.version="0.8.0"
RUN apt-get update \
    && apt-get install -y --no-install-recommends ca-certificates libstdc++6 \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY bittitan_accounts bittitan_host ./
RUN chmod 0755 bittitan_accounts bittitan_host
RUN for binary in ./bittitan_accounts ./bittitan_host; do \
        test "$("$binary" --game-id)" = bittitan && test "$("$binary" --version)" = 0.22.0 || exit 1; \
    done
USER 10001:10001
ENTRYPOINT ["/app/bittitan_accounts"]
CMD ["server", "--headless", "--profile-dir", "/data/private", "--config", "/data/bittitan-multiplayer.json"]
