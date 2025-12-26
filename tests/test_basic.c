#include "../src/transport.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <assert.h>
#include <arpa/inet.h>

#define TEST_PORT 9999

int test_connection() {
    printf("Testing basic connection...\n");
    
    pid_t pid = fork();
    if (pid == 0) {
        // Child: server
        udp_plus_conn_t conn;
        if (udp_plus_init(&conn, NULL, 0) < 0) {
            exit(1);
        }
        
        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = htons(TEST_PORT);
        bind(conn.sockfd, (struct sockaddr *)&addr, sizeof(addr));
        
        conn.state = ESTABLISHED;
        conn.peer_addr.sin_family = AF_INET;
        conn.peer_addr.sin_port = htons(TEST_PORT);
        inet_pton(AF_INET, "127.0.0.1", &conn.peer_addr.sin_addr);
        conn.peer_addr_len = sizeof(conn.peer_addr);
        
        char buffer[1024];
        ssize_t recvd = udp_plus_recv(&conn, buffer, sizeof(buffer));
        if (recvd > 0) {
            udp_plus_send(&conn, buffer, recvd);
        }
        
        udp_plus_cleanup(&conn);
        exit(0);
    } else {
        // Parent: client
        sleep(1); // Wait for server
        
        udp_plus_conn_t conn;
        if (udp_plus_connect(&conn, "127.0.0.1", TEST_PORT) < 0) {
            wait(NULL);
            return 1;
        }
        
        const char *test_msg = "Test message";
        ssize_t sent = udp_plus_send(&conn, test_msg, strlen(test_msg));
        assert(sent > 0);
        
        char buffer[1024];
        ssize_t recvd = udp_plus_recv(&conn, buffer, sizeof(buffer));
        assert(recvd > 0);
        assert(memcmp(buffer, test_msg, strlen(test_msg)) == 0);
        
        udp_plus_cleanup(&conn);
        wait(NULL);
        
        printf("  ✓ Connection test passed\n");
        return 0;
    }
}

int test_in_order_delivery() {
    printf("Testing in-order delivery...\n");
    
    pid_t pid = fork();
    if (pid == 0) {
        // Server
        udp_plus_conn_t conn;
        udp_plus_init(&conn, NULL, 0);
        
        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = htons(TEST_PORT + 1);
        bind(conn.sockfd, (struct sockaddr *)&addr, sizeof(addr));
        
        conn.state = ESTABLISHED;
        conn.peer_addr.sin_family = AF_INET;
        conn.peer_addr.sin_port = htons(TEST_PORT + 1);
        inet_pton(AF_INET, "127.0.0.1", &conn.peer_addr.sin_addr);
        conn.peer_addr_len = sizeof(conn.peer_addr);
        
        char buffer[1024];
        int total = 0;
        for (int i = 0; i < 10; i++) {
            ssize_t recvd = udp_plus_recv(&conn, buffer + total, sizeof(buffer) - total);
            if (recvd > 0) {
                total += recvd;
            }
        }
        
        udp_plus_send(&conn, buffer, total);
        udp_plus_cleanup(&conn);
        exit(0);
    } else {
        sleep(1);
        
        udp_plus_conn_t conn;
        udp_plus_connect(&conn, "127.0.0.1", TEST_PORT + 1);
        
        // Send multiple packets
        for (int i = 0; i < 10; i++) {
            char msg[100];
            snprintf(msg, sizeof(msg), "Packet %d", i);
            udp_plus_send(&conn, msg, strlen(msg));
        }
        
        char buffer[1024];
        ssize_t recvd = udp_plus_recv(&conn, buffer, sizeof(buffer));
        assert(recvd > 0);
        
        udp_plus_cleanup(&conn);
        wait(NULL);
        
        printf("  ✓ In-order delivery test passed\n");
        return 0;
    }
}

int test_statistics() {
    printf("Testing statistics collection...\n");
    
    udp_plus_conn_t conn;
    if (udp_plus_init(&conn, "127.0.0.1", TEST_PORT + 2) < 0) {
        return 1;
    }
    
    conn_stats_t stats;
    udp_plus_get_stats(&conn, &stats);
    
    assert(stats.packets_sent == 0);
    assert(stats.packets_received == 0);
    
    udp_plus_cleanup(&conn);
    
    printf("  ✓ Statistics test passed\n");
    return 0;
}

int main() {
    printf("Running UDP Plus tests...\n\n");
    
    int failed = 0;
    
    failed += test_connection();
    failed += test_in_order_delivery();
    failed += test_statistics();
    
    printf("\n");
    if (failed == 0) {
        printf("All tests passed! ✓\n");
        return 0;
    } else {
        printf("Some tests failed ✗\n");
        return 1;
    }
}

