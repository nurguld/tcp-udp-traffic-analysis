
# TCP Client/Server Implementation

## Project 13 - Comparative Analysis of TCP and UDP Traffic

### Description

This implementation provides a TCP client and server
using C socket programming.

The client sends a configurable amount of application
data at a configurable target transmission rate.
The server measures the received data, reception
duration, and missing application data.

### Requirements

- Linux or WSL Ubuntu
- GCC compiler

No additional external libraries are required.

### Compilation

Run from the repository root:

```bash
gcc -Wall -Wextra tcp/tcp_server.c -o /tmp/tcp_server
gcc -Wall -Wextra tcp/tcp_client.c -o /tmp/tcp_client
```

### Server Usage

```bash
/tmp/tcp_server [port] [expected_bytes]
```

Default values:

- Port: 5001
- Expected data: 1000000 bytes

### Client Usage

```bash
/tmp/tcp_client [rate_mbps] [server_ip] [port] [total_bytes]
```

Default values:

- Transmission rate: 0 (unlimited)
- Server IP: 127.0.0.1
- Port: 5001
- Total data: 1000000 bytes
- Application buffer size: 1000 bytes
- Application data: ASCII character A

### Example Test

The following commands run a local test at 5 Mbps
using a single terminal:

```bash
timeout 30s /tmp/tcp_server 5001 1000000 > /tmp/tcp_server.log 2>&1 &
server_pid=$!
sleep 1
/tmp/tcp_client 5 127.0.0.1 5001 1000000
wait "$server_pid"
cat /tmp/tcp_server.log
```

### Suggested Transmission Rates

- 1 Mbps
- 5 Mbps
- 10 Mbps

### Measurements

Client:

- Connection establishment duration
- Target transmission rate
- Total sent application bytes
- Sending duration

Server:

- Expected application bytes
- Total received application bytes
- Missing application bytes
- Missing data rate
- Reception duration
- Transfer status

### Measurement Notes

Sending duration measures the time required to submit
application data to the sender's socket.

Reception duration measures the server's receive loop
until the end of the TCP stream.

Missing application data is not equivalent to
network-level packet loss.

TCP acknowledgments, retransmissions, connection
establishment, and protocol header overhead are
analyzed separately using Wireshark.

The server handles one client connection per execution.
Restart the server before each independent experiment.
