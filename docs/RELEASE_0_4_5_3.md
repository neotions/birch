# Birch 0.4.5.3 Alpha: builds and prereleases

No gameplay changes. GitHub builds Windows x64 (MSVC 2022) and Linux x86-64 (Ubuntu 24.04). Both jobs must pass native CTest and relocated package checks before the publisher creates a prerelease for the exact commit pushed to main. Pull requests produce temporary test artifacts, never GitHub Releases. Superseded PR checks are canceled; main pushes are not. GitHub may skip Actions for commits marked to skip or for pushes made with a workflow's own GITHUB_TOKEN.

Download the ZIP or tarball and its SHA-256 sidecar from Releases. Unpack the whole archive and open world_playtest.exe (Windows) or ./world_playtest (Linux). The existing Fabric launcher is still included. Windows packages are unsigned; Linux support outside the build baseline is unverified. A working graphics driver is required for interactive play. The archive checks run Fabric headlessly and verify the World Playtest version and assets after extraction; they do not certify live graphics or audio.

Only the publisher has a write token. It checks both archives against their sidecars without executing contents. It does not set the latest stable release or overwrite published assets. If an interrupted publication leaves a draft, review that draft before manually removing or completing it; the workflow will not replace it.

The old Native checks workflow is unchanged. No personal or self-hosted runner is used. For local packaging, bootstrap then run python scripts/package.py --preset windows-release on Windows or python scripts/package.py --preset release on Linux.

The Linux release job keeps existing conversion, extra, shadow and subobject-linkage warnings visible but non-fatal, pending cleanup. This does not waive compiler errors or CTest failures. Windows and the local compiler policies are unchanged.
