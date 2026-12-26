# Deploy Bit Titan on patelserver

Start in your existing SSH session on `patelserver`. This runbook covers the Ubuntu host, K3s, and release verification. The [play guide](PLAY_K3S.md) covers connecting a client.

The last server check showed `~/birch` at `9099cce` and only `bittitan:0.20.3` in K3s. Fetch `main` in step 2 and pin the build to `d738111` so the 0.21.1 work stays out of the 0.21.0 baseline.

## 1. Check what is running

```bash
cd ~/birch
bt() { sudo k3s kubectl -n bittitan-lab "$@"; }
git status -sb
git log -1 --oneline
git ls-remote origin refs/heads/main
sudo systemctl is-active k3s
sudo k3s kubectl get nodes
bt get deployments,pods,pvc -o wide
sudo k3s crictl images | grep bittitan
```

If K3s is stopped, run `sudo systemctl start k3s` and wait for the node to become Ready. The existing lab already has a namespace. Keep the City Roam deployment and its claim intact.

```mermaid
flowchart TB
    subgraph Node["patelserver · bittitan-lab"]
        direction LR
        subgraph Old["Already running · port 38121"]
            A["bittitan-city-roam<br/>image 0.20.3"] --> B["Domination · 24 seats"]
            A --> C[("bittitan-city-roam-state")]
        end
        subgraph New["New baseline · port 38122"]
            D["bittitan-domination<br/>image 0.21.0"] --> E["Domination · 32 seats"]
            D --> F["Featured · 32 seats<br/>Olympus by default"]
            D --> G[("bittitan-domination-state")]
        end
    end
```

The old deployment already serves Domination. Verify it with the command below. An online response on 38121 proves only the old host is healthy. A missing `bittitan-domination` is expected before step 4.

```bash
bt exec deployment/bittitan-city-roam -c accounts -- /app/bittitan_accounts domination-status
```

## 2. Get the exact source or image

| Item | Baseline |
| --- | --- |
| Release and image | 0.21.0 · `bittitan:0.21.0` |
| Git revision | `d73811144a07c7f060c968f041712172978b3b9f` |
| Actual host, helper, client and probe version | `0.20.5` as compiled by this commit |
| Future test | 0.21.1 is in development. Keep it out of the baseline. |

```mermaid
flowchart TD
    A{"Matching image in K3s?"} -->|Yes| E["Apply one starter"]
    A -->|No| B{"Commit available locally?"}
    B -->|Yes| D["Build host and helper<br/>Import image into K3s"]
    B -->|No| C{"Source available?"}
    C -->|Remote branch or bundle| F["Fetch and verify exact commit"]
    C -->|Neither| H["Stop here<br/>Existing server keeps running"]
    F --> D --> E
    E --> G["Check both rooms and save baseline"]
```

If you already have a verified 0.21.0 image in K3s, skip to step 4. If a trusted Linux image archive was delivered instead, import it with `sudo k3s ctr images import "$HOME/bittitan-0.21.0.tar"` and confirm its tag. Do not retag the 0.20.3 image.

Run this in the SSH session. It uses the local commit if available, then tries GitHub main. The optional fallback bundle requires `9099cce`. The block stops before switching revisions if the checkout contains edits.

```bash
(
  set -euo pipefail
  cd ~/birch
  base=d73811144a07c7f060c968f041712172978b3b9f
  bundle="$HOME/bittitan-0.21.0.bundle"
  if ! git cat-file -e "$base^{commit}" 2>/dev/null; then
    git fetch origin main || echo 'Fetch failed. Checking for a local bundle.'
  fi
  if ! git cat-file -e "$base^{commit}" 2>/dev/null; then
    if test -f "$bundle"; then
      git bundle verify "$bundle"
      git fetch "$bundle" refs/heads/codex/bittitan-accounts
    else
      echo 'STOP: need the published branch, a source bundle, or the 0.21.0 Linux image.'
      exit 1
    fi
  fi
  git cat-file -e "$base^{commit}"
  test -z "$(git status --porcelain)" || { git status -sb; echo 'Stop and preserve local edits.'; exit 1; }
  git switch --detach "$base"
  git log -1 --oneline
)
```

**Continue only after you see `d738111 0.21.0`.** Keep this guide open while building. The pinned revision predates the guide. Switching revisions leaves the running container unchanged.

## 3. Build and import the baseline

On the Ubuntu checkout, check for CMake 3.25+, Ninja, C++20, Go 1.24+ and Docker. See [build prerequisites](PLAY_K3S.md#build-the-local-image) for a fresh node.

```bash
(
  set -euo pipefail
  cd ~/birch
  base=d73811144a07c7f060c968f041712172978b3b9f
  test "$(git rev-parse HEAD)" = "$base"
  test -z "$(git status --porcelain)"
  cmake -S . -B build/linux-dedicated -G Ninja -DBIRCH_DEDICATED_SERVER=ON -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
  cmake --build build/linux-dedicated --parallel 4 --target bittitan_host
  for exe in bittitan_host bittitan_accounts; do
    version=$("build/linux-dedicated/$exe" --version)
    echo "$exe $version"
    test "$version" = 0.20.5
  done
  sudo docker build --label "org.opencontainers.image.revision=$base" -f replicas/bit-titan/Dockerfile -t bittitan:0.21.0 build/linux-dedicated
  sudo docker save bittitan:0.21.0 | sudo k3s ctr images import -
  sudo k3s crictl images | grep bittitan
)
```

K3s must list the new tag. Both containers use `imagePullPolicy: Never`. Building in Docker alone leaves the image unavailable to the pod.

## 4. Create the separate baseline deployment

Use the Domination starter only. The older checkout's manifest works after correcting both image tags and the probe. The rendered copy lives outside Git. If the deployment already exists, check for active players before changing it.

```bash
(
  set -euo pipefail
  cd ~/birch
  sudo k3s crictl images | awk '$1 ~ /(^|\/)bittitan$/ && $2 == "0.21.0" {ok=1} END {exit !ok}' ||
    { echo 'Missing 0.21.0 image in K3s. Stop at step 3.'; exit 1; }
  mkdir -p "$HOME/.cache/bittitan-lab"
  file="$HOME/.cache/bittitan-lab/domination-0.21.0.yaml"
  sed -E 's/\r$//; s/image: bittitan:0\.20\.[345]$/image: bittitan:0.21.0/; s/domination-status 0\.20\.[345]/domination-status 0.20.5/' replicas/bit-titan/domination.yaml > "$file"
  test "$(grep -c 'image: bittitan:0[.]21[.]0$' "$file")" = 2
  grep -F 'domination-status 0.20.5' "$file"
  grep -F 'claimName: bittitan-domination-state' "$file"
  bt apply -f "$file"
  bt rollout status deployment/bittitan-domination --timeout=180s
)
```

If the block fails, stop. Check `bt get deployments,pods,pvc -o wide` and the diagnostics below. Running status commands against an absent deployment will only repeat NotFound.

## 5. Verify and record the baseline

```bash
(
  set -euo pipefail
  dir="$HOME/.cache/bittitan-lab"
  mkdir -p "$dir"
  bt get deployments,pods,pvc -o wide
  {
    bt get pods -l app=bittitan-domination -o jsonpath='{.items[0].status.containerStatuses[0].imageID}{"\n"}'
    bt get pvc bittitan-domination-state -o jsonpath='{.metadata.uid}{" "}{.spec.volumeName}{"\n"}'
    bt exec deployment/bittitan-domination -c accounts -- cat /app/bittitan-multiplayer.json | sha256sum
    for room in domination-status featured-status; do
      reply=$(bt exec deployment/bittitan-domination -c accounts -- /app/bittitan_accounts "$room" 0.20.5)
      echo "$room $reply"
      [[ "$reply" == "ONLINE 127.0.0.1:38122 "* ]] || exit 1
    done
  } | tee "$dir/baseline-0.21.0.txt"
)
```

Expect one ready replica, a Bound claim, and both rooms reporting 32 seats. Confirm a test account can join and retain its chosen username after reconnecting. Record the name privately. The settings hash checks server identity separately from account persistence. The baseline text file is not a backup.

## 6. Operate the lab

```bash
bt get events --sort-by=.metadata.creationTimestamp
bt describe pods -l app=bittitan-domination
bt logs deployment/bittitan-domination -c setup --tail=80
bt logs deployment/bittitan-domination -c accounts --tail=80
```

Pause after players leave with `bt scale deployment/bittitan-domination --replicas=0`. Resume with `bt scale deployment/bittitan-domination --replicas=1` and repeat the rollout and room checks. Keep one writer per profile. Deleting the namespace or applying a delete to the combined manifest can destroy its claim.

## 7. Test 0.21.1 later

**Do not run an upgrade yet.** Record the new commit and its actual helper version once ready. Keep the 0.21.0 image, matching client and rendered manifest available. The [Recreate deployment strategy](https://kubernetes.io/docs/concepts/workloads/controllers/deployment/#recreate-deployment) interrupts matches. Schedule downtime.

```mermaid
flowchart TD
    A["Build and import a separate 0.21.1 image"] --> B["Drain matches and scale to zero"]
    B --> C["Back up stopped profile and public settings"]
    C --> D["Apply new image tags and probe<br/>Keep deployment and claim names"]
    D --> E{"New image, same account and volume,<br/>both rooms healthy?"}
    E -->|Yes| F["Record 0.21.1 evidence and resume play"]
    E -->|No| G["Stop the new pod and inspect logs"]
    G --> H{"Can the old build read the data?"}
    H -->|Yes| J["Reapply 0.21.0 manifest and verify"]
    H -->|No| I["Preserve failed state and restore verified backup"]
    I --> J
```

1. Build and import a distinct image. Confirm the new binary version rather than inferring it from the tag.
2. After scaling down, wait until no pod mounts the claim. Back up the entire stopped volume to protected storage and verify the backup is readable. The [K3s local-path volume](https://docs.k3s.io/storage) lives on this node. Preserve the server key, SQLite files and public JSON together.
3. Render a separate manifest for the candidate. Compare it with the baseline. Change the setup and accounts image tags and the probe version. Preserve port 38122, the namespace, deployment name, and claim.
4. Repeat step 5 with the candidate helper version and a **new evidence filename**. Require a changed image ID, the same PVC UID and volume, the same settings hash, and the same test account. Check both rooms with a matching client.
5. If validation fails, keep players out. Save logs and stop the candidate. Only after confirming database compatibility or restoring the verified backup, run `bt apply -f "$HOME/.cache/bittitan-lab/domination-0.21.0.yaml"` and repeat the baseline checks. Reapplying a manifest alone does not undo database changes.
