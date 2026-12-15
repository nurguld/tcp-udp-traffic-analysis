#!/usr/bin/env bash
set -u

SCRIPT_DIR="$(cd "$(dirname "REPO_DIR="$(cd "$(dirname "$0")/tcp-udp-traffic-analysis" && pwd)"")" && pwd)"
if [ -d "$SCRIPT_DIR/tcp" ] && [ -d "$SCRIPT_DIR/udp" ]; then REPO_DIR="$SCRIPT_DIR"; else REPO_DIR="$SCRIPT_DIR/tcp-udp-traffic-analysis"; fi
OUT_DIR="$(cd "$(dirname "$0")" && pwd)/evidence_local"
LOG_FILE="$OUT_DIR/results.log"

mkdir -p "$OUT_DIR"
: > "$LOG_FILE"

cleanup() {
    tc qdisc del dev lo root 2>/dev/null || true
}
trap cleanup EXIT

echo "=== Compiling C binaries into /tmp ===" | tee -a "$LOG_FILE"
gcc -Wall -Wextra "$REPO_DIR/tcp/tcp_server.c" -o /tmp/tcp_server
gcc -Wall -Wextra "$REPO_DIR/tcp/tcp_client.c" -o /tmp/tcp_client
gcc -Wall -Wextra "$REPO_DIR/udp/udp_server.c" -o /tmp/udp_server
gcc -Wall -Wextra "$REPO_DIR/udp/udp_client.c" -o /tmp/udp_client
echo "Compilation OK." | tee -a "$LOG_FILE"

run_tcp_test() {
    local label="$1"
    local port="$2"
    local rate="$3"
    local bytes="$4"
    local pcap="$OUT_DIR/${label}.pcap"

    echo "" | tee -a "$LOG_FILE"
    echo "========================================" | tee -a "$LOG_FILE"
    echo "TEST: $label (TCP port=$port rate=$rate bytes=$bytes)" | tee -a "$LOG_FILE"
    echo "========================================" | tee -a "$LOG_FILE"

    tcpdump -i lo -U -w "$pcap" "tcp port $port" >/dev/null 2>&1 &
    local dump_pid=$!
    sleep 0.3

    /tmp/tcp_server "$port" "$bytes" > /tmp/srv.out 2>&1 &
    local srv_pid=$!
    sleep 0.2

    /tmp/tcp_client "$rate" 127.0.0.1 "$port" "$bytes" > /tmp/cli.out 2>&1
    wait "$srv_pid" 2>/dev/null || true

    sleep 0.3
    kill -INT "$dump_pid" 2>/dev/null || true
    wait "$dump_pid" 2>/dev/null || true

    echo "--- CLIENT ---" | tee -a "$LOG_FILE"
    cat /tmp/cli.out | tee -a "$LOG_FILE"
    echo "--- SERVER ---" | tee -a "$LOG_FILE"
    cat /tmp/srv.out | tee -a "$LOG_FILE"
}

run_udp_test() {
    local label="$1"
    local port="$2"
    local rate="$3"
    local bytes="$4"
    local pcap="$OUT_DIR/${label}.pcap"

    echo "" | tee -a "$LOG_FILE"
    echo "========================================" | tee -a "$LOG_FILE"
    echo "TEST: $label (UDP port=$port rate=$rate bytes=$bytes)" | tee -a "$LOG_FILE"
    echo "========================================" | tee -a "$LOG_FILE"

    tcpdump -i lo -U -w "$pcap" "udp port $port or icmp" >/dev/null 2>&1 &
    local dump_pid=$!
    sleep 0.3

    /tmp/udp_server "$port" "$bytes" > /tmp/srv.out 2>&1 &
    local srv_pid=$!
    sleep 0.15

    /tmp/udp_client "$rate" 127.0.0.1 "$port" "$bytes" > /tmp/cli.out 2>&1
    wait "$srv_pid" 2>/dev/null || true

    sleep 0.3
    kill -INT "$dump_pid" 2>/dev/null || true
    wait "$dump_pid" 2>/dev/null || true

    echo "--- CLIENT ---" | tee -a "$LOG_FILE"
    cat /tmp/cli.out | tee -a "$LOG_FILE"
    echo "--- SERVER ---" | tee -a "$LOG_FILE"
    cat /tmp/srv.out | tee -a "$LOG_FILE"
}

# 1. Lossless (0% loss, 5 Mbps, 1 MB)
cleanup
run_tcp_test "local_tcp_0loss_5mbps" 5001 5 1000000
run_udp_test "local_udp_0loss_5mbps" 5002 5 1000000

# 2. Artificial Packet Loss: 5% (5 Mbps, 1 MB)
tc qdisc replace dev lo root netem loss 5%
run_tcp_test "local_tcp_5loss_5mbps" 5003 5 1000000
run_udp_test "local_udp_5loss_5mbps" 5002 5 1000000

# 3. Artificial Packet Loss: 10% (5 Mbps, 1 MB)
tc qdisc replace dev lo root netem loss 10%
run_tcp_test "local_tcp_10loss_5mbps" 5004 5 1000000
run_udp_test "local_udp_10loss_5mbps" 5002 5 1000000

# Remove artificial loss
cleanup

# 4. Increasing Transmission Rates (0% loss, 1 MB: 1 Mbps, 10 Mbps, Unlimited)
run_tcp_test "local_tcp_0loss_1mbps" 5005 1 1000000
run_udp_test "local_udp_0loss_1mbps" 5002 1 1000000

run_tcp_test "local_tcp_0loss_10mbps" 5006 10 1000000
run_udp_test "local_udp_0loss_10mbps" 5002 10 1000000

run_tcp_test "local_tcp_0loss_unlimited_1mb" 5007 0 1000000
run_udp_test "local_udp_0loss_unlimited_1mb" 5002 0 1000000

# Larger burst (5 MB unlimited) to observe buffer saturation
run_tcp_test "local_tcp_0loss_unlimited_5mb" 5008 0 5000000
run_udp_test "local_udp_0loss_unlimited_5mb" 5002 0 5000000

# 5. Error Condition A: Unreachable Server (no server listening)
echo "" | tee -a "$LOG_FILE"
echo "========================================" | tee -a "$LOG_FILE"
echo "TEST: error_unreachable_server" | tee -a "$LOG_FILE"
echo "========================================" | tee -a "$LOG_FILE"

tcpdump -i lo -U -w "$OUT_DIR/local_error_unreachable.pcap" "tcp port 5009 or udp port 5002 or icmp" >/dev/null 2>&1 &
dump_pid=$!
sleep 0.3
echo "--- TCP Client (Server Closed) ---" | tee -a "$LOG_FILE"
/tmp/tcp_client 5 127.0.0.1 5009 1000000 2>&1 | tee -a "$LOG_FILE" || true
echo "--- UDP Client (Server Closed) ---" | tee -a "$LOG_FILE"
/tmp/udp_client 5 127.0.0.1 5002 1000000 2>&1 | tee -a "$LOG_FILE" || true
sleep 0.3
kill -INT "$dump_pid" 2>/dev/null || true
wait "$dump_pid" 2>/dev/null || true

# 6. Error Condition B: Mid-Transfer Server Kill (at 1 Mbps, killed after 2s)
echo "" | tee -a "$LOG_FILE"
echo "========================================" | tee -a "$LOG_FILE"
echo "TEST: error_mid_transfer_disconnect" | tee -a "$LOG_FILE"
echo "========================================" | tee -a "$LOG_FILE"

tcpdump -i lo -U -w "$OUT_DIR/local_error_disconnect.pcap" "tcp port 5010 or udp port 5002 or icmp" >/dev/null 2>&1 &
dump_pid=$!
sleep 0.3

/tmp/tcp_server 5010 1000000 > /tmp/srv.out 2>&1 &
srv_pid=$!
sleep 0.2
/tmp/tcp_client 1 127.0.0.1 5010 1000000 > /tmp/cli.out 2>&1 &
cli_pid=$!
sleep 2
kill -9 "$srv_pid" 2>/dev/null || true
wait "$cli_pid" 2>/dev/null || true
echo "--- TCP Mid-Transfer Kill (Client) ---" | tee -a "$LOG_FILE"
cat /tmp/cli.out | tee -a "$LOG_FILE"

/tmp/udp_server 5002 1000000 > /tmp/srv.out 2>&1 &
srv_pid=$!
sleep 0.15
/tmp/udp_client 1 127.0.0.1 5002 1000000 > /tmp/cli.out 2>&1 &
cli_pid=$!
sleep 2
kill -9 "$srv_pid" 2>/dev/null || true
wait "$cli_pid" 2>/dev/null || true
echo "--- UDP Mid-Transfer Kill (Client) ---" | tee -a "$LOG_FILE"
cat /tmp/cli.out | tee -a "$LOG_FILE"

sleep 0.3
kill -INT "$dump_pid" 2>/dev/null || true
wait "$dump_pid" 2>/dev/null || true

echo "" | tee -a "$LOG_FILE"
echo "ALL LOCAL TESTS COMPLETED! Results saved to $OUT_DIR" | tee -a "$LOG_FILE"
