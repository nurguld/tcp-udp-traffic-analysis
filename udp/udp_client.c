
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <time.h>
#include <errno.h>
#include <stdint.h>

#define SERVER_IP "127.0.0.1"
#define PORT 5002
#define DATA_SIZE 1000
#define TOTAL_DATA 1000000
#define PACKET_SIZE (DATA_SIZE + 4)

int main(int argc, char *argv[])
{
    int sock_fd;
    struct sockaddr_in server_addr;

    unsigned char buffer[PACKET_SIZE];

    double rate_mbps = 0.0;
    char *server_ip = SERVER_IP;
    long port = PORT;
    size_t total_data = TOTAL_DATA;

    size_t total_sent = 0;
    size_t packets_sent = 0;

    struct timespec start_time, end_time, deadline;
    double duration;

    if (argc > 5) {
        fprintf(stderr,
                "Usage: %s [rate_mbps] [server_ip] [port] [total_bytes]\n",
                argv[0]);
        return EXIT_FAILURE;
    }

    if (argc >= 2) {
        char *end;
        errno = 0;
        rate_mbps = strtod(argv[1], &end);

        if (errno != 0 || end == argv[1] ||
            *end != '\0' || rate_mbps < 0.0) {
            fprintf(stderr, "Invalid transmission rate.\n");
            return EXIT_FAILURE;
        }
    }

    if (argc >= 3) {
        server_ip = argv[2];
    }

    if (argc >= 4) {
        char *end;
        errno = 0;
        port = strtol(argv[3], &end, 10);

        if (errno != 0 || end == argv[3] ||
            *end != '\0' || port < 1 || port > 65535) {
            fprintf(stderr, "Invalid port number.\n");
            return EXIT_FAILURE;
        }
    }

    if (argc >= 5) {
        char *end;
        errno = 0;
        long value = strtol(argv[4], &end, 10);

        if (errno != 0 || end == argv[4] ||
            *end != '\0' || value < 1 ||
            value > 1000000000L) {
            fprintf(stderr, "Invalid total data size.\n");
            return EXIT_FAILURE;
        }

        total_data = (size_t)value;
    }

    sock_fd = socket(AF_INET, SOCK_DGRAM, 0);

    if (sock_fd == -1) {
        perror("Socket creation failed");
        return EXIT_FAILURE;
    }

    memset(&server_addr, 0, sizeof(server_addr));

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons((unsigned short)port);

    if (inet_pton(AF_INET, server_ip,
                  &server_addr.sin_addr) != 1) {
        fprintf(stderr, "Invalid server IP address.\n");
        close(sock_fd);
        return EXIT_FAILURE;
    }

    memset(buffer + 4, 'A', DATA_SIZE);

    size_t expected_packets =
        (total_data + DATA_SIZE - 1) / DATA_SIZE;

    printf("UDP client started.\n");
    printf("Server: %s:%ld\n", server_ip, port);
    printf("Application data: %zu bytes\n", total_data);
    printf("Expected packets: %zu\n", expected_packets);
    printf("Target rate: %.2f Mbps\n", rate_mbps);

    clock_gettime(CLOCK_MONOTONIC, &start_time);

    while (total_sent < total_data) {
        size_t remaining = total_data - total_sent;

        size_t payload_size =
            remaining < DATA_SIZE ? remaining : DATA_SIZE;

        uint32_t sequence_number = htonl((uint32_t)packets_sent);

        memcpy(buffer, &sequence_number, sizeof(sequence_number));

        ssize_t bytes_sent = sendto(
            sock_fd,
            buffer,
            payload_size + 4,
            0,
            (struct sockaddr *)&server_addr,
            sizeof(server_addr)
        );

        if (bytes_sent == -1) {
            perror("Send failed");
            close(sock_fd);
            return EXIT_FAILURE;
        }

        if ((size_t)bytes_sent != payload_size + 4) {
            fprintf(stderr, "Incomplete UDP datagram send.\n");
            close(sock_fd);
            return EXIT_FAILURE;
        }

        total_sent += payload_size;
        packets_sent++;

        if (rate_mbps > 0.0) {
            double target_seconds =
                (double)total_sent * 8.0 /
                (rate_mbps * 1000000.0);

            long target_ns = (long)(target_seconds * 1e9);

            deadline = start_time;

            deadline.tv_sec += target_ns / 1000000000L;
            deadline.tv_nsec += target_ns % 1000000000L;

            if (deadline.tv_nsec >= 1000000000L) {
                deadline.tv_sec++;
                deadline.tv_nsec -= 1000000000L;
            }

            clock_nanosleep(
                CLOCK_MONOTONIC,
                TIMER_ABSTIME,
                &deadline,
                NULL
            );
        }
    }

    clock_gettime(CLOCK_MONOTONIC, &end_time);

    duration = (end_time.tv_sec - start_time.tv_sec)
             + (end_time.tv_nsec - start_time.tv_nsec) / 1e9;

    printf("\n--- UDP CLIENT RESULTS ---\n");
    printf("Total application data sent: %zu bytes\n", total_sent);
    printf("Total packets sent: %zu\n", packets_sent);
    printf("Sending duration: %.6f seconds\n", duration);

    close(sock_fd);

    return EXIT_SUCCESS;
}
