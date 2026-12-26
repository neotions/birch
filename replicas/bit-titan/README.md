# BitTitan on a single K3s node

**[Start K3s and play from Windows](PLAY_K3S.md)** covers setup, resuming a host, the SSH tunnel, client settings, and troubleshooting.

Pick one starter for a private practice host. Each runs the same [account service](../../services/dcaccounts/host.go), which launches both rooms. The selected room determines the readiness check. Applying the entire directory starts two complete hosts.

| File | Room checked | Local TCP port | Status command |
| --- | --- | --- | --- |
| `domination.yaml` | Domination | 38122 | `domination-status` |
| `new-eden.yaml` | Featured 24/7, defaulting to Olympus | 38123 | `featured-status` |

The featured starter preserves its previous filename and volume identity. Set `--featured` in its argument list to change maps.

The [existing Domination manifest](../../manifests/bit-titans/domination.yaml) is an identical copy. Apply either path in the same namespace.

## Prerequisites

Import the Linux image `bittitan:0.20.5` into K3s on the node first. Both containers use `imagePullPolicy: Never`. The image needs matching `/app/bittitan_accounts` and `/app/bittitan_host` binaries, their runtime dependencies, CA certificates, `/bin/sh` for the probe and `cat` for the export below. Use the BitTitan build of the account helper. The manifests use K3s local-path storage and run as UID 10001.

From the Ubuntu checkout root, build and import the local image. Use the dedicated build directory as the context. The Dockerfile copies only the two executables.

```bash
set -o pipefail
docker build -f replicas/bit-titan/Dockerfile -t bittitan:0.20.5 build/linux-dedicated &&
  docker save bittitan:0.20.5 | sudo k3s ctr images import -
sudo k3s crictl images | grep bittitan
```

## Try Domination

Run from the repo root. For another starter, substitute its filename, Deployment name and port throughout.

```sh
kubectl create namespace bittitan-lab
kubectl -n bittitan-lab apply -f replicas/bit-titan/domination.yaml
kubectl -n bittitan-lab rollout status deployment/bittitan-domination
client_dir=$(mktemp -d)
kubectl -n bittitan-lab exec deployment/bittitan-domination -c accounts -- \
  cat /app/bittitan-multiplayer.json > "$client_dir/bittitan-multiplayer.json"
echo "$client_dir/bittitan-multiplayer.json"
kubectl -n bittitan-lab port-forward deployment/bittitan-domination 38122:38122
```

Put only the exported public JSON beside a matching test client. Keep `/data/private` on the host. The address is loopback-only. For a Windows client with the port-forward running on Ubuntu, keep `ssh -N -L 38122:127.0.0.1:38122 user@server` open on Windows. Replace `user@server` with your Ubuntu SSH login. Join via Multiplayer → Domination / Discord.

## Pause and resume

Scale the whole host between zero and one. A shared profile lock prevents concurrent writers. Stopping ends live matches. The volume preserves the server identity. Restart the port-forward after resuming.

```sh
kubectl -n bittitan-lab scale deployment/bittitan-domination --replicas=0
kubectl -n bittitan-lab scale deployment/bittitan-domination --replicas=1
```

Deleting the manifest with `kubectl delete -f` also deletes its volume claim and can permanently remove the host identity. Back up the private profile first if you intend to reuse it.
