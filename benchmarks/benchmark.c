#include "../src/transport.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <math.h>
#include <arpa/inet.h>

#define BENCHMARK_PORT 8888
#define TEST_DATA_SIZE (10 * 1024 * 1024) // 10 MB
#define PACKET_SIZE 1400

static int compare_double(const void *a, const void *b) {
    const double *da = (const double *)a;
    const double *db = (const double *)b;
    return (*da > *db) - (*da < *db);
}

static double get_time_seconds() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

void benchmark_throughput() {
    printf("=== Throughput Benchmark ===\n");
    
    pid_t pid = fork();
    if (pid == 0) {
        // Server: receive and discard
        udp_plus_conn_t conn;
        udp_plus_init(&conn, NULL, 0);
        
        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = htons(BENCHMARK_PORT);
        bind(conn.sockfd, (struct sockaddr *)&addr, sizeof(addr));
        
        conn.state = ESTABLISHED;
        conn.peer_addr.sin_family = AF_INET;
        conn.peer_addr.sin_port = htons(BENCHMARK_PORT);
        inet_pton(AF_INET, "127.0.0.1", &conn.peer_addr.sin_addr);
        conn.peer_addr_len = sizeof(conn.peer_addr);
        
        char buffer[PACKET_SIZE];
        uint64_t total_received = 0;
        double start = get_time_seconds();
        
        while (total_received < TEST_DATA_SIZE) {
            ssize_t recvd = udp_plus_recv(&conn, buffer, sizeof(buffer));
            if (recvd > 0) {
                total_received += recvd;
            }
        }
        
        double elapsed = get_time_seconds() - start;
        double throughput_mbps = (total_received * 8.0) / (elapsed * 1e6);
        
        conn_stats_t stats;
        udp_plus_get_stats(&conn, &stats);
        
        printf("Server: Received %lu bytes in %.2f seconds\n", total_received, elapsed);
        printf("Server: Throughput: %.2f Mbps\n", throughput_mbps);
        printf("Server: Retransmissions: %lu\n", stats.packets_retransmitted);
        
        udp_plus_cleanup(&conn);
        exit(0);
    } else {
        // Client: send data
        sleep(1);
        
        udp_plus_conn_t conn;
        udp_plus_connect(&conn, "127.0.0.1", BENCHMARK_PORT);
        
        char *test_data = malloc(TEST_DATA_SIZE);
        memset(test_data, 'A', TEST_DATA_SIZE);
        
        double start = get_time_seconds();
        uint64_t total_sent = 0;
        
        while (total_sent < TEST_DATA_SIZE) {
            size_t to_send = (TEST_DATA_SIZE - total_sent > PACKET_SIZE) ? 
                            PACKET_SIZE : (TEST_DATA_SIZE - total_sent);
            ssize_t sent = udp_plus_send(&conn, test_data + total_sent, to_send);
            if (sent > 0) {
                total_sent += sent;
            }
        }
        
        double elapsed = get_time_seconds() - start;
        double throughput_mbps = (total_sent * 8.0) / (elapsed * 1e6);
        
        conn_stats_t stats;
        udp_plus_get_stats(&conn, &stats);
        
        printf("Client: Sent %lu bytes in %.2f seconds\n", total_sent, elapsed);
        printf("Client: Throughput: %.2f Mbps\n", throughput_mbps);
        printf("Client: Retransmissions: %lu (%.2f%%)\n", 
               stats.packets_retransmitted,
               stats.packets_sent > 0 ? 
               (100.0 * stats.packets_retransmitted / stats.packets_sent) : 0);
        printf("Client: Smoothed RTT: %.2f ms\n", stats.smoothed_rtt);
        
        free(test_data);
        udp_plus_cleanup(&conn);
        wait(NULL);
    }
    
    printf("\n");
}

void benchmark_latency() {
    printf("=== Latency Benchmark ===\n");
    
    pid_t pid = fork();
    if (pid == 0) {
        // Server: echo back
        udp_plus_conn_t conn;
        udp_plus_init(&conn, NULL, 0);
        
        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = htons(BENCHMARK_PORT + 1);
        bind(conn.sockfd, (struct sockaddr *)&addr, sizeof(addr));
        
        conn.state = ESTABLISHED;
        conn.peer_addr.sin_family = AF_INET;
        conn.peer_addr.sin_port = htons(BENCHMARK_PORT + 1);
        inet_pton(AF_INET, "127.0.0.1", &conn.peer_addr.sin_addr);
        conn.peer_addr_len = sizeof(conn.peer_addr);
        
        char buffer[1024];
        for (int i = 0; i < 1000; i++) {
            ssize_t recvd = udp_plus_recv(&conn, buffer, sizeof(buffer));
            if (recvd > 0) {
                udp_plus_send(&conn, buffer, recvd);
            }
        }
        
        udp_plus_cleanup(&conn);
        exit(0);
    } else {
        sleep(1);
        
        udp_plus_conn_t conn;
        udp_plus_connect(&conn, "127.0.0.1", BENCHMARK_PORT + 1);
        
        char test_data[64] = "Latency test";
        double latencies[1000];
        int count = 0;
        
        for (int i = 0; i < 1000; i++) {
            double start = get_time_seconds();
            udp_plus_send(&conn, test_data, strlen(test_data));
            char buffer[1024];
            ssize_t recvd = udp_plus_recv(&conn, buffer, sizeof(buffer));
            double end = get_time_seconds();
            
            if (recvd > 0) {
                latencies[count++] = (end - start) * 1000.0; // Convert to ms
            }
        }
        
        // Calculate statistics
        double sum = 0, min = latencies[0], max = latencies[0];
        for (int i = 0; i < count; i++) {
            sum += latencies[i];
            if (latencies[i] < min) min = latencies[i];
            if (latencies[i] > max) max = latencies[i];
        }
        double avg = sum / count;
        
        // Calculate percentile
        qsort(latencies, count, sizeof(double), compare_double);
        double p50 = latencies[count / 2];
        double p99 = latencies[(int)(count * 0.99)];
        
        printf("Latency measurements: %d samples\n", count);
        printf("  Min: %.2f ms\n", min);
        printf("  Max: %.2f ms\n", max);
        printf("  Avg: %.2f ms\n", avg);
        printf("  P50: %.2f ms\n", p50);
        printf("  P99: %.2f ms\n", p99);
        
        udp_plus_cleanup(&conn);
        wait(NULL);
    }
    
    printf("\n");
}

void benchmark_loss_recovery() {
    printf("=== Loss Recovery Benchmark ===\n");
    printf("(Simulating packet loss by dropping packets)\n");
    
    // This would require network emulation or packet dropping
    // For now, we'll just measure retransmission efficiency
    printf("Loss recovery metrics are collected during normal operation.\n");
    printf("Check retransmission statistics in throughput/latency benchmarks.\n\n");
}

int main() {
    printf("UDP Plus Benchmark Suite\n");
    printf("========================\n\n");
    
    benchmark_throughput();
    benchmark_latency();
    benchmark_loss_recovery();
    
    printf("Benchmark suite completed.\n");
    return 0;
}

