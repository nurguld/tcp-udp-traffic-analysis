# Operational Instructions — Project 13 (Comparative Analysis of TCP and UDP Traffic)

## 1. Prerequisites & Required Tools
- **Operating System:** Linux or Windows 11 with **WSL2 (Ubuntu)**
- **Compiler:** `gcc` (`sudo apt update && sudo apt install -y build-essential`)
- **Packet Capture & Analysis:** **Wireshark 5.0.0** (with Npcap 1.89) and/or `tcpdump` (`sudo apt install -y tcpdump`)
- **Packet Loss Emulation:**
  - Linux / WSL2 `tc netem` (`iproute2`) for controlled loopback/interface loss, **or**
  - **Clumsy 0.3** (Windows) for two-PC cross-machine artificial drop

---

## 2. Compilation
From the `tcp-udp-traffic-analysis/` repository root inside WSL/Linux:
```bash
gcc -Wall -Wextra tcp/tcp_server.c -o /tmp/tcp_server
gcc -Wall -Wextra tcp/tcp_client.c -o /tmp/tcp_client
gcc -Wall -Wextra udp/udp_server.c -o /tmp/udp_server
gcc -Wall -Wextra udp/udp_client.c -o /tmp/udp_client
```

---

## 3. Running Single-Machine / Local Tests (`127.0.0.1`)
### Automated Full Test Suite
From the `Project/` root directory:
```bash
sed -i 's/\r$//' run_local_tests.sh
sudo bash run_local_tests.sh
```
This runs lossless (`0%`), `tc netem` (`5%`, `10%`), increasing rates (`1`, `5`, `10`, `Unlimited`), and error conditions, saving logs to `evidence_local/results.log` and packet captures to `evidence_local/*.pcap`.

### Manual Sample Commands
**TCP (5 Mbps, 1,000,000 bytes):**
```bash
/tmp/tcp_server 5001 1000000
/tmp/tcp_client 5 127.0.0.1 5001 1000000
```

**UDP (5 Mbps, 1,000,000 bytes):**
```bash
/tmp/udp_server 5002 1000000
/tmp/udp_client 5 127.0.0.1 5002 1000000
```

**Adding / Removing 5% or 10% Artificial Loss (`tc netem`):**
```bash
sudo tc qdisc replace dev lo root netem loss 5%
sudo tc qdisc replace dev lo root netem loss 10%
sudo tc qdisc del dev lo root   # Always run to restore 0% loss
```

---

## 4. Running Two-PC Tests Across a Shared Wi-Fi / Hotspot
1. Connect both laptops to the same hotspot/LAN. Find the Server PC's Wi-Fi IPv4 address (`ipconfig`, e.g., `172.20.10.2`).
2. On a Windows 11 WSL2 Server PC, enable mirrored networking in `%USERPROFILE%\.wslconfig`:
   ```ini
   [wsl2]
   networkingMode=mirrored
   ```
   Restart WSL (`wsl --shutdown`) and allow inbound TCP port `5001` and UDP port `5002` in Windows/Hyper-V firewall.
3. On the Client PC, open **Wireshark** on the `Wi-Fi` interface with display filter:
   ```text
   ip.addr == <SERVER_IP> and (tcp.port == 5001 || udp.port == 5002)
   ```
4. Launch the server first on PC 1, then run the client on PC 2:
   ```bash
   # PC 1 (Server)
   /tmp/tcp_server 5001 1000000
   /tmp/udp_server 5002 1000000

   # PC 2 (Client)
   /tmp/tcp_client 5 <SERVER_IP> 5001 1000000
   /tmp/udp_client 5 <SERVER_IP> 5002 1000000
   ```
   *(Note: `udp_server` uses a 2-second `SO_RCVTIMEO`, so start `udp_client` immediately after `udp_server` begins listening.)*
5. To simulate packet loss in Clumsy on the Client PC, set Filter to `outbound and (tcp.DstPort == 5001 or udp.DstPort == 5002)`, check **Drop**, set Chance (`5.0` or `10.0`), and click **Start**.
