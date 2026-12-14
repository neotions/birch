# Optional playtest reports

This Go service is independent of Discord and the game host. A Windows
client keeps its last report locally. Players can preview and copy a
report without this service. Sending is a separate explicit action.

## Build and check

From the repository root in PowerShell with Go 1.24 or later installed,
use the existing Windows build tree.

```powershell
Set-Location services/dcreports
go test ./...
go build -trimpath -buildvcs=false -o ../../build/windows-release/Release/dangerous_cavern_reports.exe .
```

## Configure a private deployment

Give the collector a dedicated HTTPS hostname with a trusted certificate.
Use a private directory outside the game install and ZIP staging.
Keep the certificate key on the reporting host. The listener defaults to
loopback on 8443. A TLS reverse proxy can publish just POST /v1/reports
on port 443. Disable request body and address logging at the proxy.

```powershell
.\dangerous_cavern_reports.exe -listen 127.0.0.1:8443 -dir $reportDirectory -cert $certificateChain -key $certificateKey
```

To opt a playtest build in, place a file named `reports.host` beside
`dangerous_cavern.exe` containing only the lowercase DNS hostname.
A player can press S in the failure console or choose Send report after
previewing the report at next launch. Windows checks the HTTPS certificate.
The client refuses redirects. The multiplayer address is independent.

## Storage

The schema accepts reports from 0.4.2.1 and 0.4.3 with the previous packs, and 0.4.4, 0.4.5 and 0.4.5.1 with Brook 12 and Knockwater 6.
It rejects arbitrary text, profiles and dumps. Each file is at most
1,024 bytes. IDs sharing the first 12 hexadecimal characters have the
same build, exit code, exception, module category and fault offset.
An unknown offset can group unrelated exits. Compare the event histories.
The collector limits writes to 60 per minute and 4,096 files. Archive
reports privately and restart the collector to recount after cleanup.
Use the exact executable and private PDB from the reported build for analysis.
