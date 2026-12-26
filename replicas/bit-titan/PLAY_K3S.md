# Play Bit Titan 0.21.0 on K3s from Windows

Already connected to patelserver over SSH? Use the [server deployment runbook](DEPLOY.md) for Ubuntu-only commands.

**Baseline for the next upgrade test** · Commit `d73811144a07c7f060c968f041712172978b3b9f` is labeled **0.21.0**. Its binaries still report **0.20.5**. Use `bittitan:0.21.0` for the container and `0.20.5` for this commit’s readiness probe and status commands. Keep the 0.21.1 work in progress out of this build.

Use this for a private session on one Ubuntu K3s server. The commands use **two PowerShell windows**. Window A opens an SSH session to Ubuntu and keeps the game tunnel open. Window B runs the Windows client. No public game port or Windows Kubernetes context is needed.

**Already deployed on the 0.21.0 image?** Run steps 1, 2, 4 and 5. If the deployment is missing, use step 3. If the image is missing, use [Build the local image](#build-the-local-image) first.

**Starting on patelserver from `9099cce` with only `bittitan:0.20.3` installed?** Leave the existing City Roam pod and its volume running on 38121. First [transfer the baseline](#get-the-baseline-source), then [build and import the image](#build-the-local-image). Follow steps 1–5 on 38122. The old image serves 24-seat Domination too, but it cannot run the new 32-seat build. The two deployments use separate storage.

| Setting | Value for this walkthrough |
| --- | --- |
| Ubuntu SSH target | Replace `your-user@patelserver` with your SSH login or alias in both windows |
| Ubuntu checkout | `~/birch` (change this if needed) |
| Namespace | `bittitan-lab` |
| Deployment | `bittitan-domination`, one replica |
| Windows → SSH → Ubuntu → pod | TCP `127.0.0.1:38122` at every step |
| Persistent claim | `bittitan-domination-state` |
| Image | `bittitan:0.21.0` built from `d738111` |
| Client, host and helper version output | `0.20.5` |

**Use just one starter.** In this checkout the account helper starts two 32-seat rooms in the same pod. Domination rotates Downtown, New Eden and Olympus. Featured 24/7 defaults to Olympus and alternates Domination and Team Deathmatch. The filename selects the readiness check. Applying both YAML files creates two complete hosts with separate identities. The planned three-server layout is a later change.

## 1. Open the tunnel

**Window A · Windows PowerShell.** Use the normal SSH hostname, LAN IP, or configured alias for your Ubuntu machine. Keep this session open through the game.

```powershell
$Server = 'your-user@patelserver'
ssh -o ExitOnForwardFailure=yes -L 127.0.0.1:38122:127.0.0.1:38122 $Server
```

**Window A · Ubuntu Bash from here on.** Start in the checkout root. Confirm the machine, checkout, and available K3s command before continuing.

```bash
hostname
cd ~/birch
git status -sb
git rev-parse --short HEAD
git cat-file -t d73811144a07c7f060c968f041712172978b3b9f || echo 'Baseline commit missing here. Check the local image in step 2.'
grep 'set(BITTITAN_VERSION' games/bittitan/CMakeLists.txt
grep -E 'image:|domination-status' replicas/bit-titan/domination.yaml
command -v k3s
```

For a new build, the Git object check must print `commit`. If the revision is missing, see [Get the baseline source](#get-the-baseline-source). You can resume an existing baseline pod without a source checkout. If K3s is missing, see [First-time setup](#first-time-setup). An existing server needs no reinstall.

## 2. Start K3s and find the host

```bash
sudo systemctl start k3s
sudo systemctl is-active k3s
sudo k3s kubectl get nodes -o wide
sudo k3s kubectl get storageclass
sudo k3s kubectl get deployments,pods,pvc -A | grep -E 'NAMESPACE|bittitan'
sudo k3s crictl images | grep bittitan
```

Wait for the node to say **Ready** and check that `local-path` exists. If the API is still starting, repeat the node check. If an existing Bit Titan host uses a different namespace, check its manifest, port and volume before starting another host.

Define this shortcut once per SSH session. It uses the server's K3s credentials locally.

```bash
bt() { sudo k3s kubectl -n bittitan-lab "$@"; }
```

If you see only **bittitan-city-roam**, the older practice host is still running. Its name identifies the deployment even when it serves other rooms. Check it before deciding whether to start the 0.21.0 baseline.

```bash
bt get deployments -o wide
bt exec deployment/bittitan-city-roam -c accounts -- /app/bittitan_accounts --version
bt exec deployment/bittitan-city-roam -c accounts -- /app/bittitan_accounts domination-status
sudo k3s crictl images | grep bittitan
```

If the older room reports `ONLINE`, you can use it with its matching client. For that session only, use `bittitan-city-roam` as the deployment in the export and forward commands, use the port printed in the status address (normally `38121`) throughout both windows, and pass the older helper version to the Windows status check. Do not run the 0.21.0 baseline checks against it. Leave `bittitan-city-roam-state` intact. The new deployment has its own empty profile and does not migrate the old one.

Check both images on the baseline deployment. No output means it has not been created yet.

```bash
bt get deployment bittitan-domination --ignore-not-found -o jsonpath='{.spec.template.spec.initContainers[0].image}{" "}{.spec.template.spec.containers[0].image}{"\n"}'
```

- **Both images are `bittitan:0.21.0`** and one replica is ready? Go to step 4.
- **Older deployment**? Back up the private profile while stopped, import the baseline image, and apply step 3 during downtime.
- **Stopped** with zero replicas? Run the following command, then step 4. If the image is missing, build and import it first.
- **No deployment**? Continue to step 3.

```bash
bt scale deployment/bittitan-domination --replicas=1
```

## 3. Apply the 0.21.0 baseline

Check for the exact image tag in step 2. Both containers use `imagePullPolicy: Never`. Docker and K3s have separate image stores. If needed, [build and import the image](#build-the-local-image), then return here.

Use the starter on disk in `~/birch`. This works with the older 0.20.3 starter as well as 0.20.5, even if the server lacks the Windows Git commit. The commands write a separate rendered file and check both image tags and the readiness probe. The deployment uses Recreate, so applying a changed pod template disconnects its players. Keep the namespace and claims intact.

```bash
(
  set -euo pipefail
  cd ~/birch
  sudo k3s crictl images | awk '$1 ~ /(^|\/)bittitan$/ && $2 == "0.21.0" {ok=1} END {exit !ok}' ||
    { echo 'Missing bittitan:0.21.0 in K3s. Build and import it before deploying.'; exit 1; }
  mkdir -p "$HOME/.cache/bittitan-lab"
  file="$HOME/.cache/bittitan-lab/domination-0.21.0.yaml"
  sed -E 's/\r$//; s/image: bittitan:0\.20\.[345]$/image: bittitan:0.21.0/; s/domination-status 0\.20\.[345]/domination-status 0.20.5/' replicas/bit-titan/domination.yaml > "$file"
  test "$(grep -c 'image: bittitan:0[.]21[.]0$' "$file")" = 2 &&
    grep -Fq 'domination-status 0.20.5' "$file" &&
    grep -Fq 'claimName: bittitan-domination-state' "$file" ||
    { echo 'Unexpected starter. Check the YAML before applying.'; exit 1; }
  sudo k3s kubectl create namespace bittitan-lab --dry-run=client -o yaml | sudo k3s kubectl apply -f -
  bt apply -f "$file"
  bt get deployment bittitan-domination
)
```

Continue only when the final command lists `bittitan-domination`. If the image is missing and Ubuntu does not have the baseline commit, follow [Get the baseline source](#get-the-baseline-source), then [Build the local image](#build-the-local-image).

## 4. Verify the rooms and forward the port

```bash
bt rollout status deployment/bittitan-domination --timeout=180s
bt get pods,pvc -o wide
bt exec deployment/bittitan-domination -c accounts -- /app/bittitan_accounts domination-status 0.20.5
bt exec deployment/bittitan-domination -c accounts -- /app/bittitan_accounts featured-status 0.20.5
```

Expect **1/1 Ready**, a **Bound** claim, and `ONLINE` for Domination. Both room checks should show 32 seats. The featured response should also name Olympus. An `OFFLINE` response can have a successful exit code. Check the actual text.

Export **only the public connection file**. Leave the private key, database and all of `/data/private` on the server. The last command stays in the foreground. Wait for `Forwarding from 127.0.0.1:38122`.

```bash
mkdir -p "$HOME/.cache/bittitan-lab"
bt exec deployment/bittitan-domination -c accounts -- cat /app/bittitan-multiplayer.json > "$HOME/.cache/bittitan-lab/public.json" &&
  grep -F '127.0.0.1:38122' "$HOME/.cache/bittitan-lab/public.json" &&
  bt port-forward --address 127.0.0.1 deployment/bittitan-domination 38122:38122
```

## 5. Connect and play

**Window B · Windows PowerShell.** Close the local game first. Use a client built from the same sources as the Linux server. Two builds can share the same version string while their room protocols differ. Adjust the checkout path and SSH login below.

```powershell
$Server = 'your-user@patelserver'
Set-Location "$HOME\Documents\birch"
git rev-parse --short HEAD
Set-Location .\build\windows-release\Release
.\bittitan.exe --version
.\bittitan_accounts.exe --version
```

Expect `Bit Titans 0.20.5` and `0.20.5`. Use the saved Windows build from `d738111` if the checkout now contains 0.21.1 edits. A matching version string alone cannot verify the build. If needed, [rebuild the Windows client](#rebuild-the-windows-client) first. The next block copies the public settings into a temporary directory, checks the destination, saves any existing settings, and runs the game. Keep Window B open so it can restore your original settings when the game closes.

```powershell
& {
    $ErrorActionPreference = 'Stop'
    if (Get-Process -Name bittitan -ErrorAction SilentlyContinue) { throw 'Close Bit Titan first.' }
    $work = New-Item -ItemType Directory -Path (Join-Path $env:TEMP ([guid]::NewGuid().ToString()))
    $incoming = Join-Path $work.FullName 'public.json'
    $original = Join-Path $work.FullName 'original.json'
    $config = Join-Path $PWD 'bittitan-multiplayer.json'
    scp "${Server}:.cache/bittitan-lab/public.json" $incoming
    if ($LASTEXITCODE -ne 0) { throw 'Could not copy the settings. Check SSH and step 4.' }
    $settings = Get-Content -LiteralPath $incoming -Raw | ConvertFrom-Json
    if ($settings.address -ne '127.0.0.1:38122' -or !$settings.fingerprint -or !$settings.client_id) {
        throw 'Unexpected connection settings. Check the export in step 4.'
    }
    $hadConfig = Test-Path -LiteralPath $config
    if ($hadConfig) {
        Copy-Item -LiteralPath $config -Destination $original
        Write-Host "Original settings saved to $original"
    }
    try {
        Copy-Item -LiteralPath $incoming -Destination $config -Force
        $status = .\bittitan_accounts.exe domination-status 0.20.5
        Write-Host $status
        if ($status -notmatch '^ONLINE ') { throw 'Check both forwards and the game version.' }
        $game = Start-Process -FilePath .\bittitan.exe -PassThru
        $game.WaitForExit()
    } finally {
        if ($hadConfig) { Copy-Item -LiteralPath $original -Destination $config -Force }
        elseif (Test-Path -LiteralPath $config) { Remove-Item -LiteralPath $config }
    }
}
```

In the current menu, choose **Online** for Domination or **Olympus 24/7** for the default featured map. Choose your pilot name before the first competitive sign-in on account-enabled builds. Complete Discord sign-in in your browser, return to the game, choose a kit and deploy.

If Window B closes unexpectedly, restore the saved file from the printed path with `Copy-Item -LiteralPath 'PASTE_ORIGINAL_PATH' -Destination .\bittitan-multiplayer.json -Force` in the Release directory. If you started without a settings file, move the lab JSON out of that directory.

## 6. Stop or resume

After your first session, [record the baseline](#record-the-baseline-for-the-0211-test) before scaling down. Exit the game first. In Window A press **Ctrl+C** to end the port-forward. The pod continues to run. To pause it after everyone has left, run the following in the same Ubuntu shell.

```bash
bt scale deployment/bittitan-domination --replicas=0
bt get deployments,pods,pvc
```

Keep the claim. Deleting the manifest or namespace can erase the server identity and account data. Use only zero or one replica per profile. Leave K3s running for other workloads. On a dedicated lab node only, `sudo systemctl stop k3s` stops the K3s service. Scale down first.

Next time, repeat steps 1 and 2, scale to one, then repeat steps 4 and 5. Restart forwarding after every pod replacement.

## First-time setup

Only for a **fresh Ubuntu server** you intend to run as the single K3s node. Skip this on an existing cluster. Review the [K3s requirements](https://docs.k3s.io/installation/requirements) and [installation guide](https://docs.k3s.io/quick-start) first. The installer runs as root and installs a system service.

```bash
sudo apt-get update
sudo apt-get install -y ca-certificates curl git
installer=$(mktemp)
curl -fsSL https://get.k3s.io -o "$installer" && less "$installer"
sudo sh "$installer"
sudo k3s kubectl get nodes
```

## Get the baseline source

Use an existing matching Birch checkout. If you need a fresh checkout and have repository access, run `git clone https://github.com/neotions/birch.git ~/birch` once. Check out the same published revision as the Windows build. Unpushed changes on Windows will not be in a fresh clone.

If the commit exists only on Windows, send a Git bundle of committed history to the Ubuntu checkout. This does not include uncommitted 0.21.1 edits. Run from Window B in the Birch root. This incremental bundle requires the Ubuntu repository to already contain `9099cce`.

```powershell
$Server = 'your-user@patelserver'
Set-Location "$HOME\Documents\birch"
$bundle = '.\build\k3s\bittitan-0.21.0.bundle'
if (!(Test-Path -LiteralPath $bundle)) {
    if ((git rev-parse codex/bittitan-accounts) -ne 'd73811144a07c7f060c968f041712172978b3b9f') {
        throw 'The branch moved. Use the saved 0.21.0 bundle.'
    }
    New-Item -ItemType Directory -Force .\build\k3s | Out-Null
    git bundle create $bundle codex/bittitan-accounts '^9099cce'
}
git bundle verify $bundle
if ($LASTEXITCODE -ne 0) { throw 'Bundle verification failed.' }
scp $bundle "${Server}:bittitan-0.21.0.bundle"
```

In Window A, import the objects. Only switch revisions in a clean Ubuntu checkout dedicated to the host. Skip the bundle commands if the commit is already available.

```bash
(
  set -euo pipefail
  cd ~/birch
  bundle="$HOME/bittitan-0.21.0.bundle"
  base=d73811144a07c7f060c968f041712172978b3b9f
  git bundle verify "$bundle"
  git fetch "$bundle" refs/heads/codex/bittitan-accounts
  test "$(git rev-parse FETCH_HEAD)" = "$base" || { echo 'Wrong bundle revision.'; exit 1; }
  test -z "$(git status --porcelain)" || { git status -sb; echo 'Stop. Preserve local edits first.'; exit 1; }
  git switch --detach "$base"
  git log -1 --oneline
)
```

Expect `d738111 0.21.0`. This leaves the Ubuntu main branch unchanged. Keep this guide open on Windows. The older copy at that revision predates these instructions.

## Build the local image

**Window A · Ubuntu, from the checkout root.** Skip this if K3s already lists the matching image. The native build requires C++20, CMake 3.25+, Ninja, Go 1.24+ and Docker. On a fresh Ubuntu 24.04 system without Docker, install the build tools below. Keep an existing Docker installation. If Go is missing, one option on a snap-enabled Ubuntu host is `sudo snap install go --classic`.

```bash
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build docker.io
sudo systemctl start docker
cmake --version
go version
sudo docker version
```

Use the [dedicated build](../../docs/DEVELOPMENT.md#linux-bit-titans-host). Stop at the first failed command. The image needs both executables in the build directory.

```bash
(
  set -euo pipefail
  cd ~/birch
  base=d73811144a07c7f060c968f041712172978b3b9f
  test "$(git rev-parse HEAD)" = "$base" && test -z "$(git status --porcelain)" ||
    { echo 'Stop. Use the clean 0.21.0 source revision.'; exit 1; }
  cmake -S . -B build/linux-dedicated -G Ninja -DBIRCH_DEDICATED_SERVER=ON -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
  cmake --build build/linux-dedicated --parallel 4 --target bittitan_host
  test "$(build/linux-dedicated/bittitan_host --version)" = 0.20.5
  test "$(build/linux-dedicated/bittitan_accounts --version)" = 0.20.5
  sudo docker build --label "org.opencontainers.image.revision=$base" -f replicas/bit-titan/Dockerfile -t bittitan:0.21.0 build/linux-dedicated
  sudo docker save bittitan:0.21.0 | sudo k3s ctr images import -
  sudo k3s crictl images | grep bittitan
)
```

Return to step 2. Reserve this tag for the baseline. Give the next build its own tag.

## Rebuild the Windows client

Use Window B with the [Windows build tools](../../docs/DEVELOPMENT.md) already installed. Close the game first and confirm the sources match Ubuntu. Return to step 5 after a successful build.

```powershell
Set-Location "$HOME\Documents\birch"
if ((git rev-parse HEAD) -ne 'd73811144a07c7f060c968f041712172978b3b9f' -or (git status --porcelain)) {
    throw 'Use the saved baseline client. Do not replace it with a build containing 0.21.1 work.'
}
py -3 scripts/native_env.py -- cmake --preset windows-release
py -3 scripts/native_env.py -- cmake --build --preset windows-release --target bittitan
```

## Record the baseline for the 0.21.1 test

While 0.21.0 is healthy, stop the port-forward with Ctrl+C after playing or use another Ubuntu SSH shell with the `bt` shortcut from step 2. These checks read the deployed state without changing it.

```bash
(
  set -euo pipefail
  mkdir -p "$HOME/.cache/bittitan-lab"
  {
    bt get pods -l app=bittitan-domination -o jsonpath='{.items[0].status.containerStatuses[0].imageID}{"\n"}'
    bt get pvc bittitan-domination-state -o jsonpath='{.metadata.uid}{" "}{.spec.volumeName}{"\n"}'
    bt exec deployment/bittitan-domination -c accounts -- cat /app/bittitan-multiplayer.json | sha256sum
    bt exec deployment/bittitan-domination -c accounts -- /app/bittitan_accounts domination-status 0.20.5
    bt exec deployment/bittitan-domination -c accounts -- /app/bittitan_accounts featured-status 0.20.5
  } | tee "$HOME/.cache/bittitan-lab/baseline-0.21.0.txt"
)
```

Keep the baseline image, rendered manifest, matching Windows client and a record of the test username. The text file is evidence only. Back up the stopped private profile before a future update.

**Stop here for now.** Once 0.21.1 is ready, test a new image on the same deployment and PVC. Change both container tags and match the readiness check to the new helper. Verify a different image ID, unchanged claim UID and server settings hash, both rooms online, and the same username after signing back in. Check database compatibility before rolling back. Restart the forward after any pod replacement.

## Troubleshooting

Run these from Ubuntu after defining `bt` in step 2. If the forwarding command is active, open another SSH session without `-L` or stop the forward first.

```bash
sudo systemctl status k3s --no-pager
sudo journalctl -u k3s -n 60 --no-pager
bt get deployments,pods,pvc -o wide
bt describe pods -l app=bittitan-domination
bt logs deployment/bittitan-domination -c setup --tail=80
bt logs deployment/bittitan-domination -c accounts --tail=80
bt get events --sort-by=.metadata.creationTimestamp
```

| Symptom | What to check |
| --- | --- |
| `ErrImageNeverPull` | Import the exact tag on the K3s node. A Docker image alone is insufficient. |
| PVC pending or setup fails | Check the local-path provisioner, free disk space and volume permissions for UID 10001. Preserve the existing claim and private key. |
| Address already in use | Check `ss -ltnp | grep 38122` on Ubuntu and `Get-NetTCPConnection -LocalPort 38122 -State Listen` on Windows. One SSH forward and one kubectl forward are expected during play. |
| `OFFLINE` | Check the in-pod status first. Re-export the JSON and restart both forwards. The address and fingerprint must come from this host. |
| `MISMATCH` or `HELPER` | Match the client, helper and Linux host builds. Check the version strings and source revisions. |
| Discord fails | The Windows browser needs its local callback port 51234 available. The pod needs outbound access to Discord. Never copy the private profile to Windows. |

For another practice host, see the [starter comparison](README.md). The [Kubernetes port-forward reference](https://kubernetes.io/docs/reference/kubectl/generated/kubectl_port-forward/) covers the loopback binding and reconnection behavior.
