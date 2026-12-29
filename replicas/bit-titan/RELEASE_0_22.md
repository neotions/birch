# Bit Titans 0.22.0 on patelserver

You control the server. Work one section at a time. Start with the read-only
inventory and review the results before changing anything. The Windows
candidate, Linux image, private rehearsal and public launch are different
checkpoints of [one release](../../docs/RELEASE_0_8_0_PLAN.md).

## 1. Find out what is running

From Windows, connect with `ssh bit-titans@patelserver`. On that host run

```bash
hostname
whoami
id
pwd
sudo k3s kubectl config current-context
sudo k3s kubectl get nodes
sudo k3s kubectl get deploy,svc,pvc -A
sudo k3s kubectl get pv
sudo ss -ltnp | grep -E ':(38120|38121|38122|38123)\b'
```

Expect the intended server, the new operator and a Ready node. If the
K3s commands are denied, use the existing administrator for inventory
and set up access for the two new namespaces. Avoid copying John's
credentials or the cluster administrator's kubeconfig. The commands
below use an authorized administrator's `sudo k3s kubectl`. Where the
new operator already has scoped access, use `kubectl` instead.

Identify which workload actually answers on TCP 38121. Check the
namespace, image ID, storage and forwarding rules. A Kubernetes Service
may forward traffic even when no host process appears in `ss`. Check for
a direct Linux server or a user unit under `john` too. The [old lab](DEPLOY.md)
describes candidates, not a live inventory. Leave Cavern on 38120 alone.

## 2. Retire only John's Bit Titans installation

Verify an independent login as `bit-titans` before removing any old
access. On the old account check for local work in its project directory
with `git status -sb` and `git log -1 --oneline`. Preserve unpublished
source. Record the exact deployment name, image ID, claim, backing volume,
public fingerprint, service and route. Inspect the matching user service
and scheduled jobs. Do not paste private keys, database contents, login
tokens or kubeconfig files into chat.

Close the old Bit Titans route, let players leave, then stop the confirmed
workload. For a Deployment use the observed namespace and name with
`kubectl -n NAMESPACE scale deploy/NAME --replicas=0`. For a user unit
use that owner's `systemctl --user stop UNIT`. Verify the old writer is
gone before taking a private recovery copy of its profile, key, settings,
database and deployment configuration. Prove the copy can start in
isolation. Retire the identified old launcher, service and old project
files after review. Keep the recovery copy inaccessible to the new pods.
Never remove the Linux account, unrelated data, the K3s installation
or a shared volume as a shortcut. Check the [volume reclaim policy](https://kubernetes.io/docs/concepts/storage/persistent-volumes/#reclaiming)
before retiring an old claim.

**Fresh start** means the two new namespaces get new empty volumes.
Do not import prior accounts, names, sessions, progress or a previous key.

## 3. Build the approved Linux image once

On Linux as `bit-titans`, use the approved clean checkout on `main`.
Compare the full revision with the Windows candidate. See the
[dedicated build prerequisites](../../docs/DEVELOPMENT.md#linux-bit-titans-host).
For the local-only candidate, use the self-contained bundle. In Windows
PowerShell, verify the recorded revision and transfer it to the new login.

```powershell
git rev-parse main
git bundle verify artifacts/bittitan-022/birch-main.bundle
Get-FileHash artifacts/bittitan-022/birch-main.bundle
scp artifacts/bittitan-022/birch-main.bundle bit-titans@patelserver:birch-main.bundle
```

Back on the server compare `sha256sum ~/birch-main.bundle` with Windows.
For a fresh login with no checkout use
`git clone --branch main ~/birch-main.bundle ~/birch`. Enter the project
with `cd ~/birch`. If a checkout exists, inspect its owner and pending
work before updating it. Stop if the revisions differ.

```bash
git status -sb
git rev-parse HEAD
cmake -S . -B build/linux-dedicated -G Ninja -DBIRCH_DEDICATED_SERVER=ON -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build/linux-dedicated --parallel 4 --target bittitan_host
for exe in bittitan_accounts bittitan_host; do
  "build/linux-dedicated/$exe" --game-id
  "build/linux-dedicated/$exe" --version
done
```

Each binary must report `bittitan` and `0.22.0`. The image build checks
both again. Use the authorized image builder on the target architecture.

```bash
cmake --install build/linux-dedicated --component BitTitanHost --prefix "$PWD/build/linux-dedicated/image"
sudo docker build --label "org.opencontainers.image.revision=$(git rev-parse HEAD)" -f replicas/bit-titan/Dockerfile -t bittitan:0.22.0 build/linux-dedicated/image
sudo docker save bittitan:0.22.0 -o "$HOME/bittitan-0.22.0.tar"
sudo k3s ctr images import "$HOME/bittitan-0.22.0.tar"
sudo k3s ctr images list | grep bittitan
```

K3s has its own [image store](https://docs.k3s.io/add-ons/import-images).
Record the manifest digest shown for the imported image. Ensure the
digest-qualified reference also resolves locally. If it does not, add the
reference with `sudo k3s ctr images tag docker.io/library/bittitan:0.22.0 "$image"`
after setting the variable below. Stop if the digest differs from the
tested image. Both setup and runtime use this one image.

## 4. Rehearse privately

Use Bash on the server. Substitute the recorded digest. The guard below
requires a complete reference. Create a new namespace and check that
it has no existing state. Stop on any error or existing namespace.

```bash
image='docker.io/library/bittitan@sha256:REPLACE_WITH_THE_64_HEX_DIGITS'
ns=bittitan-022-rehearsal
address=127.0.0.1:38122
```

Run this block once per new environment. A failed step stops the block.
A retry after partial setup needs review of what already exists.

```bash
(
  set -euo pipefail
  [[ "$image" =~ ^docker.io/library/bittitan@sha256:[a-f0-9]{64}$ ]]
  case "$ns/$address" in
    bittitan-022-rehearsal/127.0.0.1:38122|bittitan-022-production/bit-titans.squadserver.net:38121) ;;
    *) exit 1 ;;
  esac
  sudo k3s kubectl create namespace "$ns"
  sudo k3s kubectl -n "$ns" create configmap bittitan-endpoint --from-literal="address=$address"
  sudo k3s kubectl kustomize replicas/bit-titan/0.22.0 |
    sed "s|image: bittitan:0.22.0$|image: $image|" > "$HOME/$ns.yaml"
  test "$(grep -Fc "image: $image" "$HOME/$ns.yaml")" -eq 2
  sudo k3s kubectl -n "$ns" apply -f "$HOME/$ns.yaml"
  sudo k3s kubectl -n "$ns" rollout status deployment/bittitan --timeout=3m
)
```

The setup container creates one private key and public JSON on the
claim. On restart it validates the existing pair. A single Go process
owns the database and routes connections to two child processes.
[Recreate](https://kubernetes.io/docs/concepts/workloads/controllers/deployment/#recreate-deployment)
avoids overlapping deployments during upgrades. Keep one replica and
wait for the old process to exit before recovery. The pod becomes Ready
when the gateway responds. Inspect each room independently.

```bash
bt() { sudo k3s kubectl -n "$ns" "$@"; }
bt get pvc,pods -o wide
bt get pods -l app=bittitan -o jsonpath='{.items[0].status.initContainerStatuses[0].imageID}{"\n"}{.items[0].status.containerStatuses[0].imageID}{"\n"}'
probe() { bt exec deployment/bittitan -c accounts -- /app/bittitan_accounts "$@" --local --config /data/bittitan-multiplayer.json; }
probe gateway-status
probe domination-status 0.22.0
probe featured-status 0.22.0
```

Expect `READY bittitan 0.22.0` and two `ONLINE` replies. Review both
image IDs. For a failure inspect `bt describe pods` and `bt logs deployment/bittitan -c accounts`.
Keep the public route closed. Rehearse a Windows join through a temporary
tunnel using the rehearsal JSON in a private test installation. In the
server shell run `bt port-forward deployment/bittitan 38122:38122`.
In Windows PowerShell run `ssh -N -L 38122:127.0.0.1:38122 bit-titans@patelserver`.
Export only the public JSON with the command in section 5 using the
rehearsal namespace.

Sign in, save a named class, switch rooms, rename, and reconnect. Check
that an old name stays reserved through the last ticket and reconnect
window. Verify the saved class after a pod restart. Close both tunnels.

## 5. Create the fresh production identity

Keep public forwarding closed. Confirm the intended DNS name and TCP port.
Use the **same image digest**, change the two variables below and repeat
the guarded block and checks in section 4. The `bt` function reads the
current namespace at each call.

```bash
ns=bittitan-022-production
address=bit-titans.squadserver.net:38121
```

Check the production claim and volume IDs differ from both older
environments. Before allowing the first login, check the account count
on an isolated, consistent read-only database copy with
`SELECT COUNT(*) FROM accounts;`. Expect zero. Export only the public file.

```bash
bt exec deployment/bittitan -c accounts -- cat /data/bittitan-multiplayer.json > "$HOME/$ns-public.json"
```

On Windows copy the production JSON into the canonical Release folder
after preserving any older public settings. Compare the fingerprint with
the production export directly on the server. It must differ from both
older fingerprints. Do not use an old Windows archive as the source.

```powershell
$release = 'build/windows-release/Release'
scp bit-titans@patelserver:bittitan-022-production-public.json "$release/bittitan-multiplayer.json"
$pin = Read-Host 'Enter the verified production fingerprint'
./scripts/package-bittitan-itch.ps1 -ProductionFingerprint $pin
```

Check both ZIP hashes and public JSON files. A private server key must
never leave the host in an archive.

## 6. Enable the public route and test from outside

Keep access limited to the tester during this step. On the production
node verify [K3s ServiceLB](https://docs.k3s.io/networking/networking-services#service-load-balancer)
is enabled and port 38121 is available. Only then apply the separate Service.

```bash
sudo k3s kubectl apply -f replicas/bit-titan/0.22.0/public.yaml
sudo k3s kubectl -n bittitan-022-production get svc,endpointslices -o wide
```

Forward TCP 38121 to the verified node. With tunneling off, use the extracted
Windows client on a different network. Run `bittitan_accounts.exe domination-status 0.22.0`
and `bittitan_accounts.exe featured-status 0.22.0`. Read both replies. Require
`ONLINE`, then sign in through Discord and join each room. Check the pilot,
career, hero and saved class after a reconnect. Open normal access only
after these checks and the combined release review.

**Stop or recover.** Close public forwarding first. Scale the affected
deployment to zero, wait for the pod to terminate, preserve its volume,
and inspect the gateway log. Rehearse recovery with an isolated copy of
the matching database, key, configuration and exact image. Restoring the
previous installation also requires its previous client settings. Never
run two writers on a profile or attach the recovery volume to production.
