
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <time.h>
#include <errno.h>

#define SERVER_IP "127.0.0.1"
#define PORT 5001
#define BUFFER_SIZE 1000
#define TOTAL_DATA 1000000

int main(int argc, char *argv[])
{
    int client_fd;
    struct sockaddr_in server_addr;

    char buffer[BUFFER_SIZE];
    size_t total_sent = 0;
    ssize_t bytes_sent;
    struct timespec start_time, end_time;
    double duration;
    long rate_mbps = 0;
        const char *server_ip = SERVER_IP;
    long port = PORT;
    size_t total_data = TOTAL_DATA;

    // Read target transmission rate
    
    // Read command-line arguments
    if (argc > 5) {
        fprintf(stderr,
                "Usage: %s [rate_mbps] [server_ip] [port] [total_bytes]\n",
                argv[0]);
        return EXIT_FAILURE;
    }

    if (argc >= 2) {
        char *end;

        errno = 0;
        rate_mbps = strtol(argv[1], &end, 10);

        if (errno != 0 || end == argv[1] ||
            *end != '\0' || rate_mbps < 0) {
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
            fprintf(stderr, "Invalid data size.\n");
            return EXIT_FAILURE;
        }

        total_data = (size_t)value;
    }


    // Prepare application data
    memset(buffer, 'A', sizeof(buffer));

    // Create TCP socket
    client_fd = socket(AF_INET, SOCK_STREAM, 0);

    if (client_fd == -1) {
        perror("Socket creation failed");
        return EXIT_FAILURE;
    }

    printf("TCP socket created successfully.\n");

    // Configure server address
    memset(&server_addr, 0, sizeof(server_addr));

    server_addr.sin_family = AF_INET;
server_addr.sin_port = htons((unsigned short)port);
if (inet_pton(AF_INET, server_ip,                  &server_addr.sin_addr) != 1) {
        fprintf(stderr, "Invalid server IP address.\n");
        close(client_fd);
        return EXIT_FAILURE;
    }

    // Connect to TCP server
   
    // Measure TCP connection establishment time
    struct timespec connect_start, connect_end;

    clock_gettime(CLOCK_MONOTONIC, &connect_start);

    if (connect(client_fd,
                (struct sockaddr *)&server_addr,
                sizeof(server_addr)) == -1) {
        perror("Connection failed");
        close(client_fd);
        return EXIT_FAILURE;
    }

    clock_gettime(CLOCK_MONOTONIC, &connect_end);

    double connection_duration =
        (connect_end.tv_sec - connect_start.tv_sec)
        + (connect_end.tv_nsec - connect_start.tv_nsec) / 1e9;

    printf("Connected to TCP server.\n");
    printf("Connection establishment duration: %.6f seconds\n",
           connection_duration);


    
    // Send application data
    if (rate_mbps == 0) {
        printf("Target rate: Unlimited\n");
    } else {
        printf("Target rate: %ld Mbps\n", rate_mbps);
    }

    clock_gettime(CLOCK_MONOTONIC, &start_time);

   while (total_sent < total_data) {

        size_t remaining = total_data - total_sent;
        size_t chunk_size = remaining < BUFFER_SIZE
                            ? remaining : BUFFER_SIZE;

        bytes_sent = send(client_fd, buffer,
                          chunk_size, MSG_NOSIGNAL);

        if (bytes_sent <= 0) {
            perror("Send failed");
            close(client_fd);
            return EXIT_FAILURE;
        }

        total_sent += (size_t)bytes_sent;

        // Control application transmission rate
if (rate_mbps > 0 && total_sent < total_data){
            long long delay_ns =
                (long long)total_sent * 8000LL / rate_mbps;

            struct timespec deadline = start_time;

            deadline.tv_sec += delay_ns / 1000000000LL;
            deadline.tv_nsec += delay_ns % 1000000000LL;

            if (deadline.tv_nsec >= 1000000000L) {
                deadline.tv_sec++;
                deadline.tv_nsec -= 1000000000L;
            }

            int result;

            do {
                result = clock_nanosleep(
                    CLOCK_MONOTONIC,
                    TIMER_ABSTIME,
                    &deadline,
                    NULL
                );
            } while (result == EINTR);

            if (result != 0) {
                fprintf(stderr, "Timing failed: %s\n",
                        strerror(result));
                close(client_fd);
                return EXIT_FAILURE;
            }
        }
    }

    clock_gettime(CLOCK_MONOTONIC, &end_time);

    duration = (end_time.tv_sec - start_time.tv_sec)
             + (end_time.tv_nsec - start_time.tv_nsec) / 1e9;

    printf("Data transmission completed.\n");
    printf("Total sent data: %zu bytes\n", total_sent);
    printf("Sending duration: %.6f seconds\n", duration);


    


    // Close TCP connection
    close(client_fd);

    printf("TCP connection closed.\n");

    return EXIT_SUCCESS;
}
