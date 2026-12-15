# Comparative Analysis of TCP and UDP Traffic

**Course:** SWE309 — Computer Networks  
**Project Option:** Project 13 — Comparative Analysis of TCP and UDP Traffic  
**Date:** December 14, 2026  

**Group Members:**
- **B251202350 — Ayşe Dönmez** *(Member 1: TCP Client/Server Implementation & Protocol Behavior)*
- **B231202067 — Nurgül Dinçer** *(Member 2: UDP Client/Server Implementation, Sequence Numbering & Metrics)*
- **B241202351 — Ümit Ak & B261202801 — Altin Tefiki** *(Members 3 & 4 — Joint: Test Scenarios, Wireshark Analysis, Findings, Report & Presentation)*

---

## 1. Objective and Scope

### 1.1 Problem Statement
Transmission Control Protocol (TCP) and User Datagram Protocol (UDP) represent two fundamentally different transport-layer philosophies in the TCP/IP protocol suite. TCP provides a connection-oriented, reliable, ordered byte stream equipped with flow control, error recovery, and congestion control. UDP provides a lightweight, connectionless, best-effort datagram service without built-in delivery guarantees or ordering.

In practice, superficial comparisons often oversimplify the trade-off into blanket statements such as *"UDP is always faster than TCP."* The objective of this project is to implement an identical application-level data transfer scenario over both TCP and UDP using raw POSIX C sockets, capture the resulting traffic at the packet level with Wireshark, and empirically compare both protocols under lossless, lossy, high-rate, and error conditions.

### 1.2 Implemented Scope
The project implements the following core capabilities without using any third-party networking frameworks:
1. **Identical Application Workload:** Custom TCP (`tcp_client.c`, `tcp_server.c`) and UDP (`udp_client.c`, `udp_server.c`) applications transmitting the same configurable payload volume (default `1,000,000` bytes).
2. **UDP Application-Level Sequence Numbering:** A 4-byte sequence number prepended to each `1,000`-byte UDP payload chunk so the receiver can count unique, missing, duplicate, and invalid datagrams.
3. **Configurable Transmission Rates:** Application-level pacing (`rate_mbps`) enabling controlled comparisons across `1 Mbps`, `5 Mbps`, `10 Mbps`, and `Unlimited (0)` transmission modes.
4. **Packet-Level Capture & Overhead Separation:** Wireshark and TShark inspection of 3-way handshake, cumulative/duplicate acknowledgments, fast retransmissions, connection teardown, and separate accounting of wire-level protocol overhead versus application payload.
5. **Multi-Environment Testing:** Cross-machine validation across two physical laptops over a Wi-Fi hotspot (`172.20.10.3 ↔ 172.20.10.2`), complemented by a reproducible WSL2 (`lo` + `tc netem`) test series covering exact `0%`, `5%`, and `10%` loss, rate scaling, and error conditions.

---

## 2. Design

### 2.1 System Architecture and Topology
Both protocols follow a client-server architecture built directly on the POSIX Socket API (`AF_INET`). Two complementary experimental topologies were used:

```text
[Two-PC Physical Topology — Wireless Hotspot]
  Client PC (172.20.10.3, WSL2 + Wireshark 5.0.0 + Clumsy 0.3)
        |  Wi-Fi (802.11 / MTU 1500)
        v
  Mobile Hotspot AP (172.20.10.1)
        |  Wi-Fi
        v
  Server PC (172.20.10.2, Windows 11 WSL2 Mirrored Mode)

[Controlled Loopback Topology — WSL2 Linux Kernel]
  Client Process (127.0.0.1) ---> lo + tc netem (0%, 5%, 10% loss) ---> Server Process (127.0.0.1)
                                         |
                                    tcpdump (.pcap)
```

- **TCP Path (`SOCK_STREAM`, default port `5001`):** A passive server binds and listens (`listen(..., 5)`), accepts a single client connection, reads the byte stream until EOF, and reports received bytes, missing bytes, and duration.
- **UDP Path (`SOCK_DGRAM`, default port `5002`):** A connectionless server binds to port `5002`, pre-allocates a sequence tracking array, and collects datagrams via `recvfrom()` until all expected packets arrive or a 2-second receive timeout expires.

### 2.2 Application-Level Message Formats
Because TCP exposes an unstructured byte stream whereas UDP preserves datagram boundaries, each protocol formats the `1,000,000`-byte payload differently:

- **TCP Stream Format:** The client writes `1,000`-byte chunks filled with ASCII `'A'` (`0x41`). The OS TCP stack buffers and segments the stream according to the link Maximum Segment Size (MSS = `1,460` bytes on Ethernet/Wi-Fi, `1,448` bytes payload with 12-byte TCP Timestamps option).
- **UDP Datagram Format (`1,004`-byte UDP payload):** Each `sendto()` call transmits a fixed `1,004`-byte application message:

| Offset | Size | Field | Description |
| :--- | :--- | :--- | :--- |
| Bytes `0–3` | `4 bytes` | `sequence_number` | `uint32_t` packet index (`0` to `999` for 1 MB) encoded in network byte order (`htonl`) |
| Bytes `4–1003` | `1,000 bytes` | `application_data` | Fixed payload chunk filled with ASCII `'A'` (`0x41`) |

For `1,000,000` application bytes, the UDP sender transmits $\lceil 1{,}000{,}000 / 1{,}000 \rceil = 1{,}000$ datagrams, adding `4,000` bytes of application-level sequence metadata.

### 2.3 Protocol Header Stack and Overhead Model
To satisfy separate accounting of header load versus application data, each captured frame on the `802.3`/Wi-Fi wire breaks down as follows:

- **TCP Wire Frame (Typical Data Segment):** Ethernet II (`14 B`) + IPv4 (`20 B`) + TCP (`20 B` base + `12 B` Timestamps = `32 B`) + TCP Payload (`1,448 B`) = `1,514 bytes` on wire, plus `74 B` `SYN`/`SYN-ACK` handshake frames and `66 B` pure `ACK`/`FIN` control frames.
- **UDP Wire Frame:** Ethernet II (`14 B`) + IPv4 (`20 B`) + UDP (`8 B`) + Custom Sequence Header (`4 B`) + Application Data (`1,000 B`) = **`1,046 bytes`** on wire (`46 bytes` of combined link/network/transport/sequence overhead per packet, or `4.40%`).

---

## 3. Implementation

### 3.1 TCP Client and Server (`tcp/tcp_client.c`, `tcp/tcp_server.c`)
- **Connection Establishment Timing:** `tcp_client.c` wraps `connect()` between `clock_gettime(CLOCK_MONOTONIC, ...)` calls to measure 3-way handshake latency independently of data transfer.
- **Rate Pacing:** When `rate_mbps > 0`, the client calculates the cumulative target deadline after each chunk as `delay_ns = total_sent * 8000 / rate_mbps` and sleeps with `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &deadline, NULL)`, preventing drift across iterations.
- **Error Handling & Diagnostics:** `send()` uses `MSG_NOSIGNAL` so an abrupt server termination returns `EPIPE` (`Send failed: Broken pipe`) rather than terminating the process via `SIGPIPE`. On the server side, `tcp_server.c` compares `total_received` against `expected_data` and classifies the run as `COMPLETE`, `INCOMPLETE`, `UNEXPECTED DATA SIZE`, or `FAILED`.

### 3.2 UDP Client and Server (`udp/udp_client.c`, `udp/udp_server.c`)
- **Sequence Numbering:** `udp_client.c` increments `packets_sent` for every chunk, converts it via `htonl((uint32_t)packets_sent)`, copies the 4 bytes into `buffer[0..3]`, and sends `payload_size + 4` bytes via `sendto()`.
- **Loss & Duplicate Tracking:** `udp_server.c` computes `expected_packets = (expected_data + DATA_SIZE - 1) / DATA_SIZE` and allocates a byte array `received_sequence` via `calloc()`. On receiving a datagram, it verifies `bytes_received >= 4`, decodes `ntohl()`, rejects out-of-range sequence numbers (`invalid_packets`), counts repeats (`duplicate_packets`), and marks unique arrivals.
- **Receive Timeout (`SO_RCVTIMEO`):** Because UDP has no `FIN` signal to mark stream completion when packets are lost, `udp_server.c` configures a `2`-second socket receive timeout (`SO_RCVTIMEO`). Once 2 seconds pass without incoming datagrams, `recvfrom()` returns `-1` with `EAGAIN`/`EWOULDBLOCK`, allowing the server to print final loss statistics and terminate.

### 3.3 Key Design Decisions
1. **`1,000`-Byte Application Chunks:** Chosen to remain well below the `1,500`-byte Ethernet MTU (`1,004 + 20 + 8 = 1,032 B` IP datagram), preventing IP-layer fragmentation so that every UDP packet loss corresponds cleanly to one application chunk.
2. **Application-Byte Pacing:** Rate limiting is computed on application payload bytes (`total_sent`) rather than wire bytes, allowing the network-layer overhead difference between TCP and UDP to be observed directly in Wireshark.
3. **Zero External Frameworks:** All socket logic, timing, and sequence tracking are written directly against standard Linux/POSIX headers.

---

## 4. Test Methodology

### 4.1 Experimental Environment and Tools
- **Hardware & OS:** Two Windows 11 laptops running WSL2 (Ubuntu, `gcc` with `-Wall -Wextra`). For cross-machine runs, the server laptop (`172.20.10.2`) used WSL2 `networkingMode=mirrored` with Windows/Hyper-V firewall rules allowing inbound TCP `5001` and UDP `5002`, while the client laptop (`172.20.10.3`) connected over a shared Wi-Fi hotspot (`MTU 1500`).
- **Capture & Emulation Tools:**
  - **Wireshark 5.0.0 (Npcap 1.89) & TShark 5.0.0:** Live packet capture on the Wi-Fi adapter (`tcp_0loss_5mbps.pcapng`, `udp_0loss_5mbps_clean.pcapng`, `tcp_10loss_5mbps.pcapng`) and offline analysis of `.pcap` files.
  - **Clumsy 0.3 (WinDivert):** Injected `10%` outbound drop (`outbound and ...`) during the two-PC TCP lossy validation run.
  - **`tc netem` & `tcpdump` (WSL2):** Used on the loopback interface (`lo`) to execute a strictly reproducible `0%`, `5%`, and `10%` packet-loss matrix, rate-scaling tests (`1`, `5`, `10 Mbps`, and `Unlimited`), and error tests (`evidence_local/`).
- **Wireshark Display Filters & Rationale:**
  - `ip.addr == 172.20.10.2 and tcp.port == 5001` — isolates two-PC TCP test frames from background OS/TLS traffic.
  - `ip.addr == 172.20.10.2 and udp.port == 5002` — isolates two-PC UDP test datagrams.
  - `tcp.analysis.retransmission || tcp.analysis.fast_retransmission || tcp.analysis.duplicate_ack` — isolates TCP loss-recovery mechanisms.
  - `tcp.flags.reset == 1 || icmp` — isolates connection refusals (`RST`) and unreachable-port responses (`ICMP Type 3 Code 3`).

### 4.2 Test Scenarios (Initial Conditions, Steps, Expected vs. Observed Results)

#### Scenario 1 — Normal Operation (Lossless Baseline, 5 Mbps, 1,000,000 Bytes)
- **Initial Conditions:** Server listening on port `5001` (TCP) / `5002` (UDP); `0%` artificial loss; executed both across two physical PCs (`172.20.10.3 ↔ 172.20.10.2`) and on WSL2 `lo`.
- **Steps Taken:** Start Wireshark/`tcpdump`, launch server with `1000000` expected bytes, run client with rate `5`, record outputs and wire statistics.
- **Expected Results:** Both TCP and UDP complete near `1.60 s` (`1,000,000 B × 8 / 5 Mbps`). TCP delivers `100%` data with 3-way handshake and ACKs; UDP delivers `1,000` packets in lossless `lo`, and any wireless drops remain unrecovered.
- **Observed Results:** On `lo`, both delivered `1,000,000 B` (`0.00%` loss). On the real two-PC Wi-Fi hotspot, TCP delivered `1,000,000 B` (`0.00%` loss, `775` wire packets, `1,051,166 B`), whereas UDP lost `4` out of `1,000` packets (`0.40%` natural wireless loss, `996,000 B` received, `INCOMPLETE`).

#### Scenario 2 — Artificial Packet Loss (`5%` and `10%` Loss, 5 Mbps, 1,000,000 Bytes)
- **Initial Conditions:** Controlled `tc netem` loss (`5%`, `10%`) on WSL2 `lo`, plus two-PC Clumsy `10%` TCP validation (`tcp_10loss_5mbps.pcapng`).
- **Steps Taken:** Apply `tc qdisc replace dev lo root netem loss 5%` (and `10%`), run TCP and UDP transfers, capture packets, remove `tc` rule afterward.
- **Expected Results:** TCP detects drops via duplicate ACKs / timeouts and retransmits until all `1,000,000 B` arrive; UDP suffers ~`5%` and ~`10%` permanent packet and byte loss without retransmissions.
- **Observed Results:** TCP achieved `0.00%` missing data in all lossy runs (with `6` Retx / `6` Dup ACKs at `5%` `tc netem`, `3` Retx at `10%` `tc netem`, and `16` Retx / `3` Fast Retx / `5` Dup ACKs in two-PC Clumsy `10%`). UDP permanently lost `42` packets (`4.20%`) at `5%` loss and `108` packets (`10.80%`) at `10%` loss.

#### Scenario 3 — Load / Scale Variation (Increasing Send Rates: 1, 5, 10 Mbps & Unlimited `0`)
- **Initial Conditions:** `0%` artificial loss on WSL2 `lo`; payload `1,000,000 B` (plus a `5,000,000 B` unlimited burst).
- **Steps Taken:** Run TCP and UDP clients with `rate_mbps` = `1`, `5`, `10`, and `0` (unlimited).
- **Expected Results:** Transfer duration scales inversely with target rate (`~8.0 s`, `~1.6 s`, `~0.8 s`). At unlimited speed, protocol and system-call overheads dominate.
- **Observed Results:** At `1`, `5`, and `10 Mbps`, TCP and UDP completed in `7.992s / 8.000s`, `1.599s / 1.600s`, and `0.799s / 0.800s` respectively (`0%` loss). At `Unlimited (0)`, TCP finished `1 MB` in `0.001707 s` and `5 MB` in `0.006493 s`, outperforming UDP (`0.007570 s` and `0.031737 s`) due to kernel TCP segment coalescing versus per-datagram `sendto()`/`recvfrom()` system calls.

#### Scenario 4 — Error Conditions (Unreachable Server & Mid-Transfer Termination)
- **Initial Conditions:** (A) No server listening on target ports; (B) Server running at `1 Mbps` and killed via `SIGKILL` (`kill -9`) after `2 seconds`.
- **Steps Taken:** Launch TCP and UDP clients under both conditions while capturing traffic.
- **Expected Results:** TCP immediately rejects connection (`RST`) or aborts mid-stream (`Broken pipe`); UDP transmits blindly without application-level failure notification.
- **Observed Results:** Under (A), TCP immediately printed `Connection failed: Connection refused` (`SYN` → `RST, ACK` in `0.000021 s`), whereas UDP transmitted all `1,000` packets (`1.600095 s`) despite receiving `1,000` kernel `ICMP Port Unreachable` (`590 B`) errors. Under (B), TCP halted with `Send failed: Broken pipe` (`RST` at `2.0088 s`), while UDP kept sending for the full `8.0001 s`.

### 4.3 Measurement Method Notes
In `udp_server.c`, `clock_gettime()` starts immediately before `recvfrom()` blocks rather than upon arrival of the first packet, and the loop exits only after the `2`-second `SO_RCVTIMEO` expires whenever any packet is missing. Consequently, raw UDP server `Reception duration` includes startup wait plus `2.0 s` tail latency on lossy runs. To ensure fair comparison, both **Client Send Duration** / **Wireshark First-to-Last Packet Duration** and **Server Reception Duration** are reported explicitly.

---

## 5. Findings

### 5.1 Quantitative Measurement Tables

#### Table 1: Two-Physical-PC Wireless Hotspot Validation (`172.20.10.3 ↔ 172.20.10.2`, 1,000,000 App Bytes @ 5 Mbps)
| Test Run | App Bytes Received | Missing Packets / Bytes | Wire Packets (C→S / S→C) | Total Wire Bytes | Overhead (Bytes / %) | Wireshark Duration (s) | Client Send Duration (s) | Observed TCP Recovery |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| **TCP 0% Loss** | 1,000,000 | 0 / 0 B (0.00%) | 775 (663 / 112) | 1,051,166 | 51,166 B (4.87%) | 2.0300 | 1.5985 | 0 Retx, 0 Dup ACK |
| **UDP 0% Loss (Wi-Fi)** | 996,000 | 4 / 4,000 B (0.40%) | 1,000 (1,000 / 0) | 1,046,000 | 46,000 B (4.40%) | 1.5982 | 1.6002 | N/A (Unrecovered Wi-Fi loss) |
| **TCP 10% Clumsy Loss** | 1,000,000 | 0 / 0 B (0.00%) | 1,081 (768 / 313) | 1,094,490 | 94,490 B (8.63%) | 1.6475 | 1.6025 | **16 Retx, 3 Fast Retx, 5 Dup ACK** |

#### Table 2: Controlled WSL2 Loss Matrix (`lo + tc netem`, 1,000,000 App Bytes @ 5 Mbps)
| Protocol | Artificial Loss | App Bytes Received | Missing Packets | Missing Data (%) | Client Send Duration (s) | Server Receive Duration (s) | Status | Observed `.pcap` Recovery / Behavior |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :--- | :--- |
| **TCP** | 0% | 1,000,000 | 0 | 0.00% | 1.5986 | 1.5986 | COMPLETE | 0 Retx, 0 Dup ACK |
| **UDP** | 0% | 1,000,000 | 0 | 0.00% | 1.6001 | 1.7527 | COMPLETE | All 1,000 datagrams delivered |
| **TCP** | 5% | 1,000,000 | 0 | 0.00% | 1.5985 | 1.6628 | COMPLETE | 6 Retx, 5 Fast Retx, 6 Dup ACK |
| **UDP** | 5% | 958,000 | 42 | **4.20%** | 1.6002 | 3.7621 *(incl. 2s timeout)* | INCOMPLETE | 958 UDP packets captured on wire |
| **TCP** | 10% | 1,000,000 | 0 | 0.00% | 1.5985 | 1.6316 | COMPLETE | 3 Retx, 3 Fast Retx, 3 Dup ACK |
| **UDP** | 10% | 892,000 | 108 | **10.80%** | 1.6002 | 3.7703 *(incl. 2s timeout)* | INCOMPLETE | 892 UDP packets captured on wire |

#### Table 3: Increasing Transmission Rates Comparison (Lossless WSL2 `lo`, 0% Loss)
| Target Rate | Payload Size | TCP Send / Recv (s) | TCP Recv Goodput (Mbps) | UDP Send / Recv (s) | UDP Send Goodput (Mbps) | Missing Data (TCP / UDP) |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: |
| **1 Mbps** | 1,000,000 B | 7.9924 / 7.9923 | 1.001 | 8.0001 / 8.1465 | 1.000 | 0.00% / 0.00% |
| **5 Mbps** | 1,000,000 B | 1.5986 / 1.5986 | 5.004 | 1.6001 / 1.7527 | 5.000 | 0.00% / 0.00% |
| **10 Mbps** | 1,000,000 B | 0.7993 / 0.7994 | 10.008 | 0.8001 / 0.9534 | 9.999 | 0.00% / 0.00% |
| **Unlimited (0)** | 1,000,000 B | 0.001707 / 0.001759 | 4,548.0 | 0.007570 / 0.1622 | 1,056.8 | 0.00% / 0.00% |
| **Unlimited (0)** | 5,000,000 B | 0.006493 / 0.006487 | 6,166.2 | 0.031737 / 0.1853 | 1,260.4 | 0.00% / 0.00% |

#### Table 4: Separate Protocol Overhead Accounting (Two-PC Captures, 1,000,000 App Bytes)
| Capture Scenario | Total Wire Bytes | App Payload Sent | Link/Net/Transport + App Seq Overhead | Overhead Share of Wire Traffic | Breakdown |
| :--- | :---: | :---: | :---: | :---: | :--- |
| **UDP 0% Loss (2-PC)** | 1,046,000 B | 1,000,000 B | **46,000 B** | **4.40%** | `1,000 × (14 B Eth + 20 B IP + 8 B UDP)` = `42,000 B` network headers + `4,000 B` custom 4-byte sequence headers |
| **TCP 0% Loss (2-PC)** | 1,051,166 B | 1,000,000 B | **51,166 B** | **4.87%** | `663` outbound segments (`SYN`, `ACK`, `1,448 B` MSS data) + `112` `66 B` pure ACK/`FIN` frames (`7,400 B`) |
| **TCP 10% Loss (2-PC)** | 1,094,490 B | 1,000,000 B | **94,490 B** | **8.63%** | Extra `16` retransmitted segments + `313` ACK/SACK frames (`20,762 B` S→C) nearly doubled control/header overhead |

### 5.2 Performance Visualizations

![Chart 1: Application Data Loss vs. Network Packet Loss](report_assets/charts/chart1_loss_vs_dataloss.png)

![Chart 2: Transmission & Reception Duration Under Packet Loss](report_assets/charts/chart2_loss_vs_duration.png)

![Chart 3: Transfer Duration Across Increasing Target Send Rates](report_assets/charts/chart3_rate_scaling.png)

![Chart 4: Wire Overhead vs. Application Payload (2-PC Wi-Fi Hotspot)](report_assets/charts/chart4_overhead_breakdown.png)

### 5.3 Two-PC Terminal Evidence Screenshots
Below are the live terminal outputs captured across the two physical laptops (`172.20.10.3` and `172.20.10.2`), demonstrating zero-loss TCP delivery alongside `0.40%` natural wireless UDP packet loss under identical hotspot conditions:

![Two-PC TCP 0% Loss Client](report_assets/evidence_2pc/tcp_0loss_client.jpeg)
![Two-PC TCP 0% Loss Server](report_assets/evidence_2pc/tcp_0loss_server.jpeg)
![Two-PC UDP 0% Loss Client](report_assets/evidence_2pc/udp_0loss_client.jpeg)
![Two-PC UDP 0% Loss Server](report_assets/evidence_2pc/udp_0loss_server.jpeg)

### 5.4 Annotated Packet Logs (Wireshark / TShark Evidence)

#### A. Two-PC TCP Connection Establishment, Data Transfer, and Teardown (`tcp_0loss_5mbps.pcapng`)
```text
Frame  Time(s)    Src -> Dst                  Len  Info / Annotation
94     30.290333  172.20.10.3 -> 172.20.10.2  74   51910 -> 5001 [SYN] Seq=0 MSS=1460 SACK_PERM WS=1024
                                                   ^ Step 1 of 3-way handshake; negotiates MSS=1460 & SACK
95     30.355993  172.20.10.2 -> 172.20.10.3  74   5001 -> 51910 [SYN, ACK] Seq=0 Ack=1 MSS=1460 SACK_PERM
                                                   ^ Step 2 (~65.7 ms RTT); server acknowledges client SYN
96     30.356414  172.20.10.3 -> 172.20.10.2  66   51910 -> 5001 [ACK] Seq=1 Ack=1 Win=64512 Len=0
                                                   ^ Step 3; connection ESTABLISHED
97     30.356476  172.20.10.3 -> 172.20.10.2  1066 51910 -> 5001 [PSH, ACK] Seq=1 Len=1000
                                                   ^ First 1000-byte send() chunk + 66 B Eth/IP/TCP headers
98     30.359749  172.20.10.3 -> 172.20.10.2  1514 51910 -> 5001 [ACK] Seq=1001 Len=1448
                                                   ^ TCP coalesces stream chunks up to MSS (1448 B + 66 B hdr)
...
887    32.320014  172.20.10.2 -> 172.20.10.3  66   5001 -> 51910 [ACK] Seq=1 Ack=1000002
                                                   ^ Cumulative ACK confirming all 1,000,000 bytes + FIN
888    32.320015  172.20.10.2 -> 172.20.10.3  66   5001 -> 51910 [FIN, ACK] Seq=1 Ack=1000002
889    32.320357  172.20.10.3 -> 172.20.10.2  66   51910 -> 5001 [ACK] Seq=1000002 Ack=2  (Teardown complete)
```

#### B. Two-PC TCP Loss Recovery: Duplicate ACKs, SACK, and Fast Retransmission (`tcp_10loss_5mbps.pcapng`)
```text
Frame  Time(s)    Src -> Dst                  Len   Info / Annotation
169    3.945240   172.20.10.2 -> 172.20.10.3  66    5001 -> 51872 [ACK] Seq=1 Ack=119689
                                                    ^ Last in-order byte acknowledged = 119688
172    3.949129   172.20.10.2 -> 172.20.10.3  78    [TCP Dup ACK 169#1] Ack=119689 SLE=142721 SRE=145617
                                                    ^ Server receives out-of-order data; SACK reports gap
173    3.949381   172.20.10.3 -> 172.20.10.2  1378  [TCP Retransmission] Seq=119689 Len=1312
174    3.949412   172.20.10.3 -> 172.20.10.2  1514  [TCP Retransmission] Seq=121001 Len=1448
                                                    ^ Client retransmits missing segments from Seq=119689
175    3.949438   172.20.10.2 -> 172.20.10.3  78    [TCP Dup ACK 169#2] Ack=119689 SLE=142721 SRE=147065
176    3.949634   172.20.10.3 -> 172.20.10.2  1514  [TCP Fast Retransmission] Seq=122449 Len=1448
177    3.954065   172.20.10.2 -> 172.20.10.3  78    [TCP Dup ACK 169#3] Ack=119689 SLE=142721 SRE=148513
179    3.954651   172.20.10.3 -> 172.20.10.2  1514  [TCP Fast Retransmission] Seq=123897 Len=1448
                                                    ^ SACK + Dup ACKs trigger immediate Fast Retransmission
```

#### C. UDP Datagram Sequence Header & Unrecovered Loss (`udp_0loss_5mbps_clean.pcapng` & `local_udp_10loss_5mbps.pcap`)
```text
[2-PC UDP Packet Format — udp_0loss_5mbps_clean.pcapng]
Frame 1 | t=0.000000s | 172.20.10.3 -> 172.20.10.2 | Wire=1046 B | UDP Len=1012 (8B hdr + 1004B payload)
  Hex[0..15]: 00 00 00 00  41 41 41 41  41 41 41 41  41 41 41 41
              |_________|  |__________________________________|
              Seq = 0      ASCII 'A' application payload (1000 B)
Frame 2 | t=0.001481s | Wire=1046 B | Hex[0..7]: 00 00 00 01 41 41 41 41  (Seq = 1)

[Unrecovered Packet Gap Under 10% tc netem Loss — local_udp_10loss_5mbps.pcap]
Frame 7  | t=0.009698s | Wire=1046 B | seqHex=00000006 (Seq = 6)
Frame 8  | t=0.011302s | Wire=1046 B | seqHex=00000007 (Seq = 7)
  --> MISSING PACKET: Seq = 8 dropped by tc netem; NO Dup ACK, NO Retransmission!
Frame 9  | t=0.014479s | Wire=1046 B | seqHex=00000009 (Seq = 9)
```

#### D. Error Condition Trace (`local_error_unreachable.pcap`)
```text
Frame  Time(s)    Proto  Len   Info / Annotation
1      0.000000   TCP    74    32942 -> 5009 [SYN] Seq=0          (TCP client attempts connect)
2      0.000021   TCP    54    5009 -> 32942 [RST, ACK]           (Immediate Connection refused; client exits)
3      0.011444   UDP    1046  47077 -> 5002 Len=1004             (UDP client sends packet 0 blindly)
4      0.011510   ICMP   590   Destination unreachable (Port unreachable)
5..2002           UDP/ICMP     Client sends all 1000 datagrams despite 1000 ICMP Port Unreachable errors
```

---

## 6. Evaluation

### 6.1 Condition-Based Analysis (Avoiding Blanket Generalizations)
The experimental data demonstrates that performance superiority between TCP and UDP depends strictly on **network conditions, pacing, and application requirements**, rather than a universal rule such as *"UDP is always faster"*:

1. **Lossless, Paced Conditions (`1`, `5`, `10 Mbps`):**
   When an application enforces a target rate (e.g., `5 Mbps`), both TCP and UDP finish sending `1,000,000` bytes in virtually identical durations (`1.599 s` vs. `1.600 s` on `lo`; `1.599 s` vs. `1.600 s` on Wi-Fi client). However, TCP still incurs a `0.066 s` initial 3-way handshake over Wi-Fi (`SYN`, `SYN-ACK`, `ACK`) and `2.030 s` total wire duration until final `ACK`/`FIN` teardown, whereas UDP completes wire transmission in `1.598 s` without setup or teardown handshakes.
2. **Unlimited / High-Rate Loopback Conditions (`Unlimited 0`):**
   Contrary to the cliché *"UDP is always faster"*, under unlimited rate on loopback (`lo`, `MTU 65535`), **TCP outperformed UDP by ~4.4× on `1 MB` (`0.0017 s` vs. `0.0076 s`) and ~4.9× on `5 MB` (`0.0065 s` vs. `0.0317 s`)**. Because TCP is a byte stream, the kernel coalesced consecutive `1,000`-byte `send()` calls into large segments (up to `65 KB` on `lo` and `1,448 B` MSS on Wi-Fi), minimizing per-packet syscall and header processing overhead. UDP had to preserve datagram boundaries, forcing `1,000` (or `5,000`) separate `sendto()`/`recvfrom()` operations.
3. **Lossy Conditions (`0.40%` Natural Wi-Fi Loss; `5%` & `10%` `tc netem`; `10%` Clumsy):**
   - **Data Integrity:** TCP recovered `100%` of the `1,000,000` bytes across every lossy test via Duplicate ACKs, SACK blocks, and Fast Retransmissions. UDP suffered `0.40%` unrecovered loss even on a "lossless" Wi-Fi hotspot (`4/1,000` packets), `4.20%` (`42/1,000`) at `5%` `tc netem`, and `10.80%` (`108/1,000`) at `10%` `tc netem`. Because UDP lacks sequence recovery and retransmission, lost datagrams are permanently missing from the receiver unless reliability is built at Layer 7.
   - **Overhead Trade-off:** Under `0%` loss on Wi-Fi, TCP's wire overhead (`4.87%` / `51,166 B`) was only slightly higher than UDP's (`4.40%` / `46,000 B`, which includes `4,000 B` of custom sequence headers). Under `10%` packet loss, however, TCP's overhead nearly doubled to **`8.63%` (`94,490 B`)** due to `16` retransmissions and `313` ACK/SACK frames (`20,762 B` return traffic).
4. **Error & Failure Handling:**
   TCP provides immediate connection-state feedback (`RST` on closed ports, `EPIPE` on mid-transfer crashes). UDP's connectionless `sendto()` continues transmitting all `1,000` packets even when the server is dead and the kernel returns `1,000` `ICMP Port Unreachable` errors, requiring explicit application-layer heartbeats or timeouts (like `udp_server.c`'s `2`-second `SO_RCVTIMEO`) to detect failures.

### 6.2 Limitations and Remaining Work
- **UDP Server Timer Behavior (`udp_server.c`):** The server starts its timer before the first datagram arrives and waits for the `2`-second `SO_RCVTIMEO` whenever any packet is lost, inflating raw `Reception duration` by startup wait + `2.0 s` on lossy runs. Future revisions should start the timer on the first valid packet and record `last_packet_time` before the timeout wait.
- **Single-Client TCP Server & `SO_REUSEADDR`:** `tcp_server.c` accepts one client per execution and does not set `SO_REUSEADDR`, requiring port rotation or waiting for `TIME_WAIT` expiry between consecutive runs.
- **Scope of Emulation:** The full `0%`/`5%`/`10%` matrix, rate scaling, and error tests were executed over WSL2 `lo` + `tc netem`, while two-PC physical validation was performed over a single-hop Wi-Fi hotspot rather than a multi-hop WAN. Future work could add an application-level Selective Repeat / Stop-and-Wait ACK layer on top of UDP to quantify the exact latency cost of custom reliability.

---

## 7. Contributions and Resources

### 7.1 Group Member Contributions
| Student ID & Name | Role & Tasks Undertaken |
| :--- | :--- |
| **B251202350 — Ayşe Dönmez** *(Member 1)* | Implemented `tcp/tcp_client.c`, `tcp/tcp_server.c`, and `tcp/README.md` with configurable rate pacing and connection timing; documented TCP design/implementation and prepared the TCP demo portion. |
| **B231202067 — Nurgül Dinçer** *(Member 2)* | Created the GitHub repository (`nurguld/tcp-udp-traffic-analysis`), implemented `udp/udp_client.c` and `udp/udp_server.c` with 4-byte sequence numbering, duplicate/missing counters, and `SO_RCVTIMEO` handling; documented UDP implementation and prepared the UDP demo portion. |
| **B241202351 — Ümit Ak**<br>**B261202801 — Altin Tefiki**<br>*(Members 3 & 4 — Joint)* | Jointly executed all testing and reporting tasks: configured the 2-PC Wi-Fi hotspot (WSL2 mirrored mode, firewall rules, Wireshark 5.0.0, Clumsy 0.3) and controlled WSL2 (`tc netem`, `tcpdump`) test environments; ran all lossless, lossy, rate-scaling, and error experiments; extracted and annotated packet logs; generated performance charts; wrote Objective/Scope, Test Methodology, Findings, condition-based Evaluation, Limitations, and Operational Instructions; and assembled the final report and 10–15 minute presentation. |

### 7.2 Libraries, Tools, and External Support
- **Programming Language & System APIs:** C compiled with GCC (`-Wall -Wextra`) using standard POSIX libraries (`sys/socket.h`, `arpa/inet.h`, `netinet/in.h`, `unistd.h`, `time.h`, `errno.h`, `stdint.h`). No external third-party networking frameworks were used.
- **Measurement & Emulation Tools:** Wireshark 5.0.0 (Npcap 1.89), TShark 5.0.0, Clumsy 0.3, `iproute2` (`tc netem`), `tcpdump`, and PowerShell (`System.Drawing` for chart generation).
- **Course Materials:** SWE309 Computer Networks lecture notes (Weeks 1, 2, 4, 6, 9, and 10).
- **AI-Assisted Tools Disclosure:** An AI coding assistant (Antigravity / Gemini) was used to assist with WSL2 mirrored-network/firewall troubleshooting, automating the local `tc netem` test script (`run_local_tests.sh`), extracting `tshark` summary metrics from captured `.pcap`/`.pcapng` files, generating PNG charts from measured data, and structuring/editing the final report draft. All measurements, packet captures, and source code behavior were verified directly by the group members.
