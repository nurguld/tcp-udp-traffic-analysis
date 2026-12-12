
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <time.h>
#include <errno.h>

#define PORT 5001
#define BUFFER_SIZE 1000
#define TOTAL_DATA 1000000

int main(int argc, char *argv[])
{
    int server_fd, client_fd;
    struct sockaddr_in server_addr, client_addr;
    socklen_t client_len = sizeof(client_addr);

    char buffer[BUFFER_SIZE];
    ssize_t bytes_received;
    size_t total_received = 0;

    struct timespec start_time, end_time;
    double duration;

    long port = PORT;
    size_t expected_data = TOTAL_DATA;

    // Read command-line arguments
    if (argc > 3) {
        fprintf(stderr,
                "Usage: %s [port] [expected_bytes]\n",
                argv[0]);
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

    // Create TCP socket
    server_fd = socket(AF_INET, SOCK_STREAM, 0);

    if (server_fd == -1) {
        perror("Socket creation failed");
        return EXIT_FAILURE;
    }

    printf("TCP socket created successfully.\n");

    // Configure server address
    memset(&server_addr, 0, sizeof(server_addr));

    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    server_addr.sin_port = htons((unsigned short)port);

    // Bind socket to IP address and port
    if (bind(server_fd, (struct sockaddr *)&server_addr,
             sizeof(server_addr)) == -1) {
        perror("Bind failed");
        close(server_fd);
        return EXIT_FAILURE;
    }

    // Listen for incoming connections
    if (listen(server_fd, 5) == -1) {
        perror("Listen failed");
        close(server_fd);
        return EXIT_FAILURE;
    }

    printf("TCP server listening on port %ld...\n", port);

    // Accept client connection
    client_fd = accept(server_fd,
                       (struct sockaddr *)&client_addr,
                       &client_len);

    if (client_fd == -1) {
        perror("Accept failed");
        close(server_fd);
        return EXIT_FAILURE;
    }

    printf("Client connected: %s:%d\n",
           inet_ntoa(client_addr.sin_addr),
           ntohs(client_addr.sin_port));

    // Receive application data
    clock_gettime(CLOCK_MONOTONIC, &start_time);

    while ((bytes_received = recv(client_fd, buffer,
                                  sizeof(buffer), 0)) > 0) {
        total_received += (size_t)bytes_received;
    }

    clock_gettime(CLOCK_MONOTONIC, &end_time);

    duration = (end_time.tv_sec - start_time.tv_sec)
             + (end_time.tv_nsec - start_time.tv_nsec) / 1e9;

    if (bytes_received == -1) {
        perror("Receive failed");
    }

    // Calculate missing application data
    size_t missing_data = 0;

    if (total_received < expected_data) {
        missing_data = expected_data - total_received;
    }

    double missing_rate =
        (double)missing_data / expected_data * 100.0;

    // Display measurement results
    printf("Expected data: %zu bytes\n", expected_data);
    printf("Total received data: %zu bytes\n", total_received);
    printf("Missing data: %zu bytes\n", missing_data);
    printf("Missing data rate: %.2f%%\n", missing_rate);
    printf("Reception duration: %.6f seconds\n", duration);

    // Determine transfer status
    int status = EXIT_SUCCESS;

    if (bytes_received == -1) {
        printf("Transfer status: FAILED\n");
        status = EXIT_FAILURE;
    } else if (total_received < expected_data) {
        printf("Transfer status: INCOMPLETE\n");
        status = EXIT_FAILURE;
    } else if (total_received > expected_data) {
        printf("Transfer status: UNEXPECTED DATA SIZE\n");
        status = EXIT_FAILURE;
    } else {
        printf("Transfer status: COMPLETE\n");
    }

    // Close sockets
    close(client_fd);
    close(server_fd);

    printf("TCP connection closed.\n");

    return status;
}
