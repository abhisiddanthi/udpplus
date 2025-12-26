#ifndef TRANSPORT_H
#define TRANSPORT_H

#include "protocol.h"
#include <sys/epoll.h>
#include <pthread.h>

// Connection structure
typedef struct {
    int sockfd;
    struct sockaddr_in peer_addr;
    socklen_t peer_addr_len;
    
    // Sequence numbers
    uint32_t next_seq_num;
    uint32_t expected_seq_num;
    uint32_t last_ack_received;
    
    // Flow control
    uint16_t send_window;
    uint16_t recv_window;
    uint16_t congestion_window;
    uint16_t ssthresh;  // Slow start threshold
    
    // Retransmission
    uint64_t rto;  // Retransmission timeout in microseconds
    uint64_t srtt; // Smoothed RTT
    uint64_t rttvar; // RTT variance
    
    // Buffers
    packet_entry_t *send_buffer;  // Packets waiting for ACK
    packet_entry_t *send_buffer_tail;
    recv_entry_t *recv_buffer;    // Out-of-order received packets
    recv_entry_t *recv_buffer_tail;
    
    // SACK state
    sack_block_t sack_blocks[MAX_SACK_BLOCKS];
    int num_sack_blocks;
    
    // State
    conn_state_t state;
    conn_stats_t stats;
    
    // Threading
    pthread_mutex_t mutex;
    pthread_cond_t cond;
    bool running;
    
    // epoll
    int epoll_fd;
    
    // Zero-copy buffers
    void *send_buf_pool;
    void *recv_buf_pool;
    size_t buf_pool_size;
} udp_plus_conn_t;

// Initialize connection
int udp_plus_init(udp_plus_conn_t *conn, const char *host, int port);

// Connect to remote host
int udp_plus_connect(udp_plus_conn_t *conn, const char *host, int port);

// Listen for incoming connections
int udp_plus_listen(udp_plus_conn_t *conn, int port);

// Accept incoming connection
int udp_plus_accept(udp_plus_conn_t *conn, udp_plus_conn_t *new_conn);

// Send data
ssize_t udp_plus_send(udp_plus_conn_t *conn, const void *data, size_t len);

// Receive data
ssize_t udp_plus_recv(udp_plus_conn_t *conn, void *data, size_t len);

// Close connection
int udp_plus_close(udp_plus_conn_t *conn);

// Cleanup
void udp_plus_cleanup(udp_plus_conn_t *conn);

// Get connection statistics
void udp_plus_get_stats(udp_plus_conn_t *conn, conn_stats_t *stats);

#endif // TRANSPORT_H





