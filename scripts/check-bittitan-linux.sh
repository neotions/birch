#!/usr/bin/env bash
set -euo pipefail
build="$PWD/build/linux-dedicated"
grep -Eq '^BIRCH_SCOPE:STRING=(bt|active)$' "$build/CMakeCache.txt" || {
  echo "Configure the dedicated build with -DBIRCH_SCOPE=bt" >&2
  exit 1
}
cmake --build "$build" --parallel 4 --target bittitan_host
export BITTITAN_TEST_NATIVE_HOST="$build/bittitan_host"
version=$("$BITTITAN_TEST_NATIVE_HOST" --version)
"$BITTITAN_TEST_NATIVE_HOST" --assault-network-check
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+(\.[0-9]+)?$ ]]
(cd services/dcaccounts && go test -mod=vendor -tags bittitan -count=1 "-ldflags=-X main.gameVersion=$version" ./...)
cmake --install "$build" --component BitTitanHost --prefix "$build/image"
engine=$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$build/CMakeCache.txt")
[[ $engine =~ ^[0-9]+[.][0-9]+[.][0-9]+$ ]]
docker build --build-arg "ENGINE_VERSION=$engine" --build-arg "GAME_VERSION=$version" --label "org.opencontainers.image.revision=$GITHUB_SHA" \
  --label "org.opencontainers.image.source=https://github.com/$GITHUB_REPOSITORY" \
  -f replicas/bit-titan/Dockerfile -t bittitan:tested "$build/image"

# Run both production entry points in one disposable network namespace.
docker run --rm --network none --tmpfs /data:uid=10001,gid=10001,mode=0700 \
  --entrypoint /bin/bash bittitan:tested -ec '
  test -s third_party/go/github.com/tetratelabs/wazero/NOTICE
  config=/data/bittitan-multiplayer.json
  ./bittitan_accounts setup --address 127.0.0.1:38121 --profile-dir /data/private --config "$config"
  ./bittitan_accounts server --headless --profile-dir /data/private --config "$config" &
  pid=$!
  for i in {1..60}; do
    kill -0 "$pid"
    if ./bittitan_accounts gateway-status --local --config "$config" &&
       ./bittitan_accounts domination-status --local --config "$config" &&
       ./bittitan_accounts assault-status --local --config "$config"; then exit 0; fi
    sleep 1
  done
  exit 1'
