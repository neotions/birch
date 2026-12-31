# Upgrade Bit Titans on patelserver

**Run one block at a time.** Start in Bash as `bit-titans` on `patelserver`. Keep the same terminal open so it remembers your variables. If a command fails, stop at that step. Windows steps are marked separately.

| Environment | Namespace | Gateway |
| --- | --- | --- |
| Private test | `bittitan-rehearsal` | `127.0.0.1:38122` |
| Live players | `bittitan-production` | `bit-titans.squadserver.net:38121` |

Each namespace has its own `bittitan` Deployment and `bittitan-state` storage claim. The gateway runs Domination (16v16) and Olympus Assault (6v6) as separate processes. One ready container can host both rooms.

**Upgrading an existing installation?** Keep the namespace, Service, selector, claim and identity key. Deleting the claim can delete the data. Never start the retired `bittitan-022-*` deployments alongside the current ones.

## 1. Choose the build before downtime

Find the successful push to `main` in [Bit Titans main builds](https://github.com/neotions/birch/actions/workflows/bittitan-main.yml). Record the full commit, run number, game and engine versions. Follow [candidate verification](../../games/bittitan/HOSTING.md#verify-the-0231-candidate) in a fresh directory on a machine with `gh` and `jq`. Check the attestation and Windows ZIP hash. Use the verified record's `image` value on patelserver.

**Worked example only.** [Run 7](https://github.com/neotions/birch/actions/runs/52695749066) built [86d482c](https://github.com/neotions/birch/commit/86d482c1a10dbc6de32ebd08fd58bac29a30193e), Bit Titans 0.23.0 on Birch 0.8.1. The preceding build also reported 0.23.0. The digest distinguishes them. For a later release replace the entire image reference below.

```bash
image=ghcr.io/neotions/bittitan@sha256:82b8d2ba0831a9d0922a3b19af28becced968d0a53aed7896b008debbe309552
```

Check that the node is Ready.

```bash
./cluster.sh status
```

Download once on this single node. The pods use `imagePullPolicy: Never`, so K3s must already have the exact image in containerd.

```bash
sudo k3s ctr images pull "$image"
```

Wait for `Completed pull` and compare the full digest to the record. Keep the previous image for rollback.

## 2. Pick one environment

Start here for rehearsal.

```bash
ns=bittitan-rehearsal
```

**Production only**, after the rehearsal playtest in step 7. Keep the same verified image and repeat steps 2–6 with this selection instead.

```bash
ns=bittitan-production
```

Define a shortcut that prints the selected namespace before every command. `-n` selects the namespace. The shortcut follows the current value of `ns`. Redefine it after reconnecting.

```bash
bt() {
  echo "Target: ${ns:?Select an environment first}" >&2
  sudo k3s kubectl -n "$ns" "$@"
}
```

Check the target and save the current configuration for rollback. The file name includes the namespace and UTC time so repeated versions stay distinct.

```bash
run="$ns-$(date -u +%Y%m%dT%H%M%SZ)"
bt get deployment bittitan -o yaml > "$HOME/$run.yaml"
```

```bash
bt describe deployment bittitan
```

Record both `Image` lines and the `accounts` arguments. Record the public fingerprint for this environment.

```bash
bt exec deploy/bittitan -c accounts -- cat /data/bittitan-multiplayer.json
```

Check every enabled room before interrupting it. Here `--` separates kubectl options from the command inside the container.

```bash
room() {
  bt exec deploy/bittitan -c accounts -- ./bittitan_accounts "$1-status" --local --config /data/bittitan-multiplayer.json
}
```

```bash
room domination
```

If the current build supports Assault, also run

```bash
room assault
```

If the old arguments include `--featured`, also run

```bash
room featured
```

Expect `ONLINE` and a player count of zero for each enabled room. `0 32` means zero connected players out of 32. Missing output or `OFFLINE` does not confirm an empty room. Coordinate downtime if anyone is connected.

## 3. Locate storage, then stop the server

```bash
bt get pvc bittitan-state
```

Confirm `Bound`. Look up the volume dynamically because a migration changes its ID.

```bash
pv=$(bt get pvc bittitan-state -o jsonpath='{.spec.volumeName}')
```

```bash
sudo k3s kubectl describe pv "${pv:?Missing volume}"
```

The `Claim` must be the selected namespace followed by `/bittitan-state`. The volume belongs to the cluster, so this lookup omits `-n`.

```bash
data=$(sudo k3s kubectl get pv "$pv" -o jsonpath='{.spec.local.path}')
```

```bash
sudo ls -lad "${data:?Missing local volume path}"
```

Compare this with `Path` above. Stop if the path or namespace differs. **Downtime begins here.** Scaling to zero prevents Kubernetes from replacing the pod while you back up SQLite.

```bash
bt scale deployment bittitan --replicas=0
```

```bash
bt get pods
```

Wait for `No resources found`. Repeat if a pod is `Terminating`.

## 4. Back up the stopped server

```bash
sudo install -d -m 700 /root/bittitan-backups
```

```bash
backup="/root/bittitan-backups/${run:?Missing run name}.tar.gz"
echo "$backup"
```

Record this path with the previous digest. The final dot includes hidden files. Keep the archive private because it contains the server key.

```bash
sudo tar -czpf "$backup" -C "${data:?Missing volume path}" .
```

```bash
sudo tar -tzf "$backup"
```

Look for `./private/bittitan-accounts.sqlite`, `./private/server.ed25519` and `./bittitan-multiplayer.json`. Compare the archive with the stopped volume. Success is silent.

```bash
sudo tar -dzf "$backup" -C "$data"
```

## 5. Update the stopped Deployment

**Once per environment when retiring the old playlist**, remove `--featured` and its value `olympus`. Skip this edit if already absent. Assault starts automatically.

```bash
sudo KUBE_EDITOR=nano k3s kubectl -n "$ns" edit deployment bittitan
```

In Nano find the `accounts` container under `spec.template.spec.containers`. Use **Ctrl+W** to search. Ignore any copy in annotations. Cut the two argument lines with **Ctrl+K** twice. Keep the indentation. The resulting list should read

```yaml
args:
  - server
  - --headless
  - --profile-dir
  - /data/private
  - --config
  - /data/bittitan-multiplayer.json
```

For a version change, use this same edit to update both image references and the labels under **both** `metadata.labels` and `spec.template.metadata.labels` in one save. Keep `app: bittitan` on the pod template and leave the selector alone. Example labels for run 7 follow.

```yaml
app.kubernetes.io/version: "0.23.0"
birch.engine/version: "0.8.1"
```

Save with **Ctrl+O**, **Enter**, then **Ctrl+X**. Expect `deployment.apps/bittitan edited`.

**Same version, new digest**, as in the Assault rollout. Check that `setup` and `accounts` are the only containers. The quoted wildcard updates both. Preview first.

```bash
bt set image deployment/bittitan "*=${image:?Set the verified image}" --dry-run=server
```

```bash
bt set image deployment/bittitan "*=${image:?Set the verified image}"
```

```bash
bt describe deployment bittitan
```

Confirm both digests, arguments, labels, `Recreate` strategy, zero desired replicas and the original claim before starting.

## 6. Start and verify

```bash
bt scale deployment bittitan --replicas=1
```

```bash
bt rollout status deployment/bittitan --timeout=120s
```

```bash
bt get pods -L app.kubernetes.io/version,birch.engine/version
```

Expect `1/1 Running`. Investigate restarts. Verify both executables.

```bash
bt exec deploy/bittitan -c accounts -- ./bittitan_host --version
```

```bash
bt exec deploy/bittitan -c accounts -- ./bittitan_accounts --version
```

```bash
room gateway
```

Expect `READY bittitan` followed by the game version. **Gateway readiness can precede room readiness.**

```bash
room assault
```

```bash
room domination
```

An empty Assault room ends in `0 12` and Domination ends in `0 32`. Both should report `ONLINE` on the selected port. If Assault initially reports `OFFLINE`, wait about 20 seconds and repeat the probe. If it persists, inspect startup.

```bash
bt logs deployment/bittitan -c accounts --tail=30
```

Look for `--domination` and `--assault`. A startup message alone does not prove either room is ready. For an initialization failure use `bt logs deployment/bittitan -c setup`. For `ErrImageNeverPull` compare the pod image to `sudo k3s ctr images list`.

```bash
bt exec deploy/bittitan -c accounts -- cat /data/bittitan-multiplayer.json
```

Compare the address and fingerprint with this environment's pre-upgrade values. Stop on any identity change.

## 7. Join rehearsal from Windows

**Terminal 1 on patelserver.** Leave this running. Pod replacement or closing the terminal ends the forward.

```bash
sudo k3s kubectl -n bittitan-rehearsal port-forward --address 127.0.0.1 deployment/bittitan 38122:38122
```

**Terminal 2 in Windows PowerShell.** Leave this running too. A blank terminal after login is normal.

```powershell
ssh -N -o ExitOnForwardFailure=yes -L 127.0.0.1:38122:127.0.0.1:38122 bit-titans@patelserver
```

**Terminal 3 in Windows PowerShell.** Start in a fresh extraction of the verified ZIP reserved for rehearsal. Put the public JSON from step 6 beside `bittitan.exe` as `bittitan-multiplayer.json`. Use rehearsal's fingerprint and `127.0.0.1:38122`. Keep an untouched production extraction separate.

```powershell
Test-NetConnection 127.0.0.1 -Port 38122
```

`True` only confirms the SSH listener. Check the full connection with the actual helper.

```powershell
.\bittitan_accounts.exe assault-status 0.23.0
```

Replace `0.23.0` with the candidate version on future releases. If offline, check terminal 1 for a lost forward and compare the rehearsal settings again.

```powershell
.\bittitan.exe
```

Sign in and select **Multiplayer → Olympus Assault**. In another SSH terminal on patelserver, confirm the player count increases.

```bash
sudo k3s kubectl -n bittitan-rehearsal exec deploy/bittitan -c accounts -- ./bittitan_accounts assault-status --local --config /data/bittitan-multiplayer.json
```

Check movement, combat and objective progress. Join Domination as well. Disconnect and stop both forwards with **Ctrl+C**. Only then return to step 2 for production.

## 8. Verify production and publish the client separately

Keep the [itch.io patch notes](../../docs/PATCH_NOTES.md) in draft until the matching Windows build is available and both public rooms pass. Record the post URL alongside the channel build ID.

From the untouched production extraction on Windows, confirm the public address and production fingerprint. No forwarding is needed.

```powershell
.\bittitan_accounts.exe assault-status 0.23.0
```

```powershell
.\bittitan_accounts.exe domination-status 0.23.0
```

Expect `bit-titans.squadserver.net:38121` for both. Sign in and play through the public gateway. Save the working Deployment on patelserver for future comparison.

```bash
bt get deployment bittitan -o yaml > "$HOME/$run-live.yaml"
```

Manual itch publication is a separate decision. After approval, run this from the parent of the clean production `client` folder with Butler on PATH. Use the verified game version. Never upload the rehearsal copy, host or private data. This route uses no release branch.

```powershell
butler push .\client neotions/bit-titans:windows --userversion 0.23.0
```

```powershell
butler status neotions/bit-titans:windows
```

Record the completed build ID. Download the channel build and verify the public connection and multiplayer menu. When two releases share a version, compare the executable hash with the verified extraction.

## Recovery

If startup fails, save the logs and pause the affected Deployment using step 3. Keep the failed data for diagnosis. Inspect the saved configuration with

```bash
less "$HOME/$run.yaml"
```

If the database remains compatible, use the Nano edit in step 5 to restore both prior image references, arguments and labels. Confirm the old image is cached, then repeat step 6 with the rooms supported by that build. A single `rollout undo` may only reverse the image edit and leave the new arguments in place.

If stored data changed incompatibly, keep the pod stopped. Preserve the current volume separately before restoring the verified backup into an empty recovery location with original ownership. Confirm the database, key and fingerprint before resuming. Never delete the PVC to roll back.
