#include "transport.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>

static udp_plus_conn_t *g_conn = NULL;

void signal_handler(int sig __attribute__((unused))) {
    if (g_conn) {
        udp_plus_close(g_conn);
        udp_plus_cleanup(g_conn);
    }
    exit(0);
}

int main(int argc, char *argv[]) {
    if (argc < 3) {
        fprintf(stderr, "Usage: %s <server|client> <host> <port>\n", argv[0]);
        fprintf(stderr, "  Example: %s server 0.0.0.0 8080\n", argv[0]);
        fprintf(stderr, "  Example: %s client 127.0.0.1 8080\n", argv[0]);
        return 1;
    }
    
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    const char *mode = argv[1];
    const char *host = argv[2];
    int port = atoi(argv[3]);
    
    udp_plus_conn_t conn;
    g_conn = &conn;
    
    if (strcmp(mode, "server") == 0) {
        printf("Starting UDP Plus server on %s:%d\n", host, port);
        
        if (udp_plus_init(&conn, NULL, 0) < 0) {
            perror("Failed to initialize");
            return 1;
        }
        
        // Bind to port
        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = htons(port);
        
        if (bind(conn.sockfd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
            perror("Failed to bind");
            udp_plus_cleanup(&conn);
            return 1;
        }
        
        printf("Server listening...\n");
        
        // Simple echo server
        char buffer[4096];
        while (conn.running) {
            ssize_t recvd = udp_plus_recv(&conn, buffer, sizeof(buffer));
            if (recvd > 0) {
                printf("Received %zd bytes\n", recvd);
                udp_plus_send(&conn, buffer, recvd);
            }
        }
        
    } else if (strcmp(mode, "client") == 0) {
        printf("Connecting to UDP Plus server at %s:%d\n", host, port);
        
        if (udp_plus_connect(&conn, host, port) < 0) {
            perror("Failed to connect");
            return 1;
        }
        
        printf("Connected! Sending test data...\n");
        
        const char *test_data = "Hello, UDP Plus!";
        ssize_t sent = udp_plus_send(&conn, test_data, strlen(test_data));
        printf("Sent %zd bytes\n", sent);
        
        char buffer[4096];
        ssize_t recvd = udp_plus_recv(&conn, buffer, sizeof(buffer));
        if (recvd > 0) {
            buffer[recvd] = '\0';
            printf("Received: %s\n", buffer);
        }
        
        // Print statistics
        conn_stats_t stats;
        udp_plus_get_stats(&conn, &stats);
        printf("\nStatistics:\n");
        printf("  Packets sent: %lu\n", stats.packets_sent);
        printf("  Packets received: %lu\n", stats.packets_received);
        printf("  Packets retransmitted: %lu\n", stats.packets_retransmitted);
        printf("  Smoothed RTT: %.2f ms\n", stats.smoothed_rtt);
        
    } else {
        fprintf(stderr, "Invalid mode: %s\n", mode);
        return 1;
    }
    
    udp_plus_cleanup(&conn);
    return 0;
}

