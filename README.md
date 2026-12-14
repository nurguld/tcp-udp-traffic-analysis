# Comparative Analysis of TCP and UDP Traffic (SWE309 — Project 13)

Comparative packet-level and empirical evaluation of TCP and UDP over POSIX C sockets across two physical PCs (Wi-Fi hotspot + Wireshark 5.0.0 + Clumsy 0.3) and a controlled WSL2 (`lo` + `tc netem`) test environment.

## Repository Structure
- `tcp/` — TCP client and server implementation (`tcp_client.c`, `tcp_server.c`, `README.md`)
- `udp/` — UDP client and server with 4-byte sequence numbering and loss counters (`udp_client.c`, `udp_server.c`)
- `Project_Report.pdf` — Final 8-page report (`Project_Report.md` and `Project_Report.html` sources included)
- `Operational_Instructions.md` — Prerequisites, build steps, and reproduction commands
- `run_local_tests.sh` — Automated WSL2/Linux test runner (`0%/5%/10%` loss, rate scaling, error scenarios)
- `report_assets/` — Performance charts (`charts/`) and validated 2-PC terminal screenshots + `.pcapng` traces (`evidence_2pc/`)
- `evidence_local/` — Controlled `tc netem` test logs (`results.log`) and `.pcap` captures

## Group Members
- **B251202350 — Ayşe Dönmez** *(Member 1: TCP Implementation)*
- **B231202067 — Nurgül Dinçer** *(Member 2: UDP Implementation)*
- **B241202351 — Ümit Ak & B261202801 — Altin Tefiki** *(Members 3 & 4 — Joint: Testing, Wireshark Analysis, Report & Presentation)*
