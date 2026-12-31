---
name: birch-deploy
description: Plan or carry out an authorized Bit Titans or Dangerous Cavern release, Windows client publication, or server rollout. Excludes in-game Titan deployment and local compilation.
---

# Deploy a Birch game

Read root AGENTS.md, `docs/BUILD_SCOPES.md` and the relevant current runbook below. Treat versions, commits, hosts and paths in historical records as examples.

## Establish scope before changing anything

Identify game, client or server, environment, destination, exact revision or artifact, expected versions, and recovery point. For planning or review, return the proposed steps and stop before mutations. Immediately before publishing, pushing, restarting or switching traffic, verify the user's authorization covers that operation and target. Resolve missing scope first. A push to main can publish artifacts. Client publication and a server restart are separate actions.

## Follow the selected route

Follow `docs/PATCH_NOTES.md` for every player release. Check the draft against the exact candidate. Once the matching itch.io build and advertised services are live, publish the devlog with authorization and verify it. Report the post URL, channel and build ID, or identify the pending step.

### Bit Titans Windows client

Use `games/bittitan/ITCH.md`, `games/bittitan/HOSTING.md` and both `.github/workflows/bittitan-main.yml` and `.github/workflows/bittitan-windows.yml`.

1. Require a successful qualifying main run for the exact full SHA. Verify its prerelease ZIP, checksum, attested `bittitan-build.json`, game and engine versions, server digest and production settings. A DC-only commit has no BT candidate.
2. Confirm the extracted Windows client boots assets and works with the intended server. Verify the release branch can fast-forward to the tested SHA. Stop on mismatched provenance, incompatibility or divergent history.
3. For authorized publication, follow the exact-SHA push in ITCH.md to `Release/Bit-Titans/Windows`. Preserve the tested commit. Never force-push. Check both the itch.io Windows channel and GitHub Release. The workflows leave server rollout separate.

### Bit Titans host

Use the candidate verification and K3s instructions in `games/bittitan/HOSTING.md`. Record the current digest, namespace, identity fingerprint and backup. Rehearse the verified image by digest before production. Preserve the existing Service, selectors, identity and persistent volume. Coordinate session interruption. Check rollout health, version, login and a real client join. Historical fresh-install or teardown steps do not belong in an upgrade.

### Dangerous Cavern

For Windows follow the operational sections of `docs/DANGEROUS_CAVERNS_DEPLOYMENT.md`. Use the current DC scoped checks, `scripts/package-cavern-itch.ps1`, a fresh stage, Butler validation and dry run, and an extracted-client boot from an unrelated directory. Inspect public settings and assets. Publish only the validated client directory. Wait for the completed channel build, fetch it, compare file hashes and boot the fetched client.

For a host switch, follow the Windows guide or `games/dangerous_cavern/HOSTING_LINUX.md` as applicable. Check active players, downtime, save backups and version compatibility before switching. Verify service health and a client session afterward.

## Stop and report

Keep private operator files, keys, databases, diagnostics and backups out of client artifacts and logs. On failure or timeout, inspect actual channel and host state before any retry. If publication partly succeeded, record what is live and use the matching recovery instructions. Preserve the previous artifact and data. Execute rollback only within authorized scope.

Report the game, destination, SHA, versions, build ID or digest, observed checks, recovery point and anything pending or untouched.
