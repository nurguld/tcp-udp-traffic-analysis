
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <time.h>
#include <errno.h>
#include <sys/time.h>
#include <stdint.h>

#define PORT 5002
#define BUFFER_SIZE 1004
#define DATA_SIZE 1000
#define TOTAL_DATA 1000000

int main(int argc, char *argv[])
{
    int server_fd;
    struct sockaddr_in server_addr, client_addr;
    socklen_t client_len = sizeof(client_addr);

    unsigned char buffer[BUFFER_SIZE];
    ssize_t bytes_received;

    size_t expected_data = TOTAL_DATA;
    size_t total_received = 0;
    size_t packets_received = 0;
    size_t duplicate_packets = 0;
    size_t invalid_packets = 0;
    size_t expected_packets;

    unsigned char *received_sequence;

    struct timespec start_time, end_time;
    double duration;

    long port = PORT;

    if (argc > 3) {
        fprintf(stderr, "Usage: %s [port] [expected_bytes]\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (argc >= 2) {
        char *end;
        errno = 0;
        port = strtol(argv[1], &end, 10);

        if (errno != 0 || end == argv[1] ||
            *end != '\0' || port < 1 || port > 65535) {
            fprintf(stderr, "Invalid port number.\n");
            return EXIT_FAILURE;
        }
    }

    if (argc >= 3) {
        char *end;
        errno = 0;
        long value = strtol(argv[2], &end, 10);

        if (errno != 0 || end == argv[2] ||
            *end != '\0' || value < 1 ||
            value > 1000000000L) {
            fprintf(stderr, "Invalid expected data size.\n");
            return EXIT_FAILURE;
        }

        expected_data = (size_t)value;
    }

    expected_packets =
        (expected_data + DATA_SIZE - 1) / DATA_SIZE;

    received_sequence = calloc(expected_packets, sizeof(unsigned char));

    if (received_sequence == NULL) {
        perror("Memory allocation failed");
        return EXIT_FAILURE;
    }

    server_fd = socket(AF_INET, SOCK_DGRAM, 0);

    if (server_fd == -1) {
        perror("Socket creation failed");
        free(received_sequence);
        return EXIT_FAILURE;
    }

    memset(&server_addr, 0, sizeof(server_addr));

    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    server_addr.sin_port = htons((unsigned short)port);

    if (bind(server_fd, (struct sockaddr *)&server_addr,
             sizeof(server_addr)) == -1) {
        perror("Bind failed");
        close(server_fd);
        free(received_sequence);
        return EXIT_FAILURE;
    }

    // Stop waiting after 2 seconds without receiving a packet.
    struct timeval timeout;
    timeout.tv_sec = 2;
    timeout.tv_usec = 0;

    if (setsockopt(server_fd, SOL_SOCKET, SO_RCVTIMEO,
                   &timeout, sizeof(timeout)) == -1) {
        perror("Receive timeout configuration failed");
        close(server_fd);
        free(received_sequence);
        return EXIT_FAILURE;
    }

    printf("UDP server listening on port %ld...\n", port);
    printf("Expected application data: %zu bytes\n", expected_data);
    printf("Expected packets: %zu\n", expected_packets);

    clock_gettime(CLOCK_MONOTONIC, &start_time);

    while (packets_received < expected_packets) {
        client_len = sizeof(client_addr);

        bytes_received = recvfrom(
            server_fd,
            buffer,
            sizeof(buffer),
            0,
            (struct sockaddr *)&client_addr,
            &client_len
        );

        if (bytes_received == -1) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                printf("Receive timeout reached.\n");
                break;
            }

            perror("Receive failed");
            close(server_fd);
            free(received_sequence);
            return EXIT_FAILURE;
        }

        if (bytes_received < 4) {
            invalid_packets++;
            continue;
        }

        uint32_t network_sequence;
        memcpy(&network_sequence, buffer, sizeof(network_sequence));

        uint32_t sequence_number = ntohl(network_sequence);

        size_t payload_size = (size_t)bytes_received - 4;

        if (sequence_number >= expected_packets) {
            invalid_packets++;
            continue;
        }

        if (received_sequence[sequence_number]) {
            duplicate_packets++;
            continue;
        }

        received_sequence[sequence_number] = 1;

        total_received += payload_size;
        packets_received++;
    }

    clock_gettime(CLOCK_MONOTONIC, &end_time);

    duration = (end_time.tv_sec - start_time.tv_sec)
             + (end_time.tv_nsec - start_time.tv_nsec) / 1e9;

    size_t missing_packets = expected_packets - packets_received;

    size_t missing_data = 0;

    if (total_received < expected_data) {
        missing_data = expected_data - total_received;
    }

    double missing_rate =
        (double)missing_data / expected_data * 100.0;

    printf("\n--- UDP SERVER RESULTS ---\n");
    printf("Expected data: %zu bytes\n", expected_data);
    printf("Total received application data: %zu bytes\n", total_received);
    printf("Expected packets: %zu\n", expected_packets);
    printf("Unique received packets: %zu\n", packets_received);
    printf("Missing packets: %zu\n", missing_packets);
    printf("Duplicate packets: %zu\n", duplicate_packets);
    printf("Invalid packets: %zu\n", invalid_packets);
    printf("Missing data: %zu bytes\n", missing_data);
    printf("Missing data rate: %.2f%%\n", missing_rate);
    printf("Reception duration: %.6f seconds\n", duration);

    if (missing_packets > 0 || total_received < expected_data) {
        printf("Transfer status: INCOMPLETE\n");
    } else {
        printf("Transfer status: COMPLETE\n");
    }

    close(server_fd);
    free(received_sequence);

    return EXIT_SUCCESS;
}
