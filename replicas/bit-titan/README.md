# Bit Titans on a single K3s node

Coordinate [itch.io patch notes](../../docs/PATCH_NOTES.md) with the public client and server checks. Record which modes are ready before announcing them.

Use [DEPLOY.md](DEPLOY.md) to upgrade rehearsal and production on patelserver.
The [0.22.0 installation](RELEASE_0_22.md) is historical.

## Historical 0.21.0 lab

**[Historical lab deployment](LAB_0_21.md)** covers the existing City Roam host, the 0.21.0 baseline and the later 0.21.1 update test.

**[Start K3s and play from Windows](PLAY_K3S.md)** covers setup, resuming a host, the SSH tunnel, client settings, and troubleshooting.

Pick one starter for a private practice host. Each runs the same [account service](../../services/dcaccounts/host.go), which launches both rooms. The selected room determines the readiness check. Applying the entire directory starts two complete hosts.

| File | Room checked | Local TCP port | Status command |
| --- | --- | --- | --- |
| `domination.yaml` | Domination | 38122 | `domination-status` |
| `new-eden.yaml` | Featured 24/7, defaulting to Olympus | 38123 | `featured-status` |

The featured starter preserves its previous filename and volume identity. Set `--featured` in its argument list to change maps.

The [existing Domination manifest](../../manifests/bit-titans/domination.yaml) is an identical copy. Apply either path in the same namespace.

## Run the 0.21.0 baseline

Use the [play guide](PLAY_K3S.md) for the build, import, deployment, client setup and baseline checks. The image tag is `bittitan:0.21.0`. Commit `d738111` reports `0.20.5` in its executables. The guide renders the local starter with matching image tags and readiness version. Applying the raw starter directly would select the old image.

Both containers use `imagePullPolicy: Never`. The image needs matching `/app/bittitan_accounts` and `/app/bittitan_host` binaries, runtime dependencies, CA certificates, `/bin/sh` for the probe and `cat` for export. The manifests use K3s local-path storage and run as UID 10001. Keep the image and private profile for the future 0.21.1 test.

## Pause and resume

Scale the whole host between zero and one. A shared profile lock prevents concurrent writers. Stopping ends live matches. The volume preserves the server identity. Restart the port-forward after resuming.

```sh
kubectl -n bittitan-lab scale deployment/bittitan-domination --replicas=0
kubectl -n bittitan-lab scale deployment/bittitan-domination --replicas=1
```

Deleting the manifest with `kubectl delete -f` also deletes its volume claim and can permanently remove the host identity. Back up the private profile first if you intend to reuse it.
