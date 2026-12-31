# Build context: the installed BitTitanHost component on Ubuntu.
FROM ubuntu:24.04
ARG GAME_VERSION=0.23.4
ARG ENGINE_VERSION=0.8.1
LABEL org.opencontainers.image.version="$GAME_VERSION" org.birch.engine.version="$ENGINE_VERSION"
RUN apt-get update \
    && apt-get install -y --no-install-recommends ca-certificates libstdc++6 \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY bittitan_accounts bittitan_host ./
COPY LICENSE THIRD_PARTY_NOTICES.md ./
COPY third_party/ ./third_party/
RUN chmod 0755 bittitan_accounts bittitan_host
RUN for binary in ./bittitan_accounts ./bittitan_host; do \
        test "$("$binary" --game-id)" = bittitan && test "$("$binary" --version)" = "$GAME_VERSION" || exit 1; \
    done
USER 10001:10001
ENTRYPOINT ["/app/bittitan_accounts"]
CMD ["server", "--headless", "--profile-dir", "/data/private", "--config", "/data/bittitan-multiplayer.json"]
