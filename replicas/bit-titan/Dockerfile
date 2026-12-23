# Build context: build/linux-dedicated on the Ubuntu host.
FROM ubuntu:24.04
RUN apt-get update \
    && apt-get install -y --no-install-recommends ca-certificates libstdc++6 \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY bittitan_accounts bittitan_host ./
RUN chmod 0755 bittitan_accounts bittitan_host
USER 10001:10001
ENTRYPOINT ["/app/bittitan_accounts"]
CMD ["server", "--headless", "--profile-dir", "/data/private", "--config", "/data/bittitan-multiplayer.json"]
