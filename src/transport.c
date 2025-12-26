#define _POSIX_C_SOURCE 200809L
#include "transport.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <arpa/inet.h>
#include <sys/time.h>
#include <time.h>
#include <math.h>

// Helper: Get current time in microseconds
static uint64_t get_time_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000000ULL + ts.tv_nsec / 1000ULL;
}

// Helper: Update RTO based on RTT sample
static void update_rto(udp_plus_conn_t *conn, uint64_t rtt_sample) {
    if (conn->srtt == 0) {
        // First RTT sample
        conn->srtt = rtt_sample;
        conn->rttvar = rtt_sample / 2;
    } else {
        // Update smoothed RTT and variance
        int64_t err = (int64_t)rtt_sample - (int64_t)conn->srtt;
        int64_t abs_err = (err < 0) ? -err : err;
        conn->rttvar = (3 * conn->rttvar + abs_err) / 4;
        conn->srtt = (7 * conn->srtt + rtt_sample) / 8;
    }
    
    // Calculate RTO: srtt + 4 * rttvar
    conn->rto = conn->srtt + 4 * conn->rttvar;
    
    // Clamp RTO
    if (conn->rto < MIN_RTO_MS * 1000) {
        conn->rto = MIN_RTO_MS * 1000;
    }
    if (conn->rto > MAX_RTO_MS * 1000) {
        conn->rto = MAX_RTO_MS * 1000;
    }
    
    // Update stats
    if (conn->stats.rtt_sample_count < 10) {
        conn->stats.rtt_samples[conn->stats.rtt_sample_count++] = rtt_sample / 1000.0;
    }
    conn->stats.smoothed_rtt = conn->srtt / 1000.0;
    conn->stats.rtt_var = conn->rttvar / 1000.0;
}

// Helper: Send packet
static int send_packet(udp_plus_conn_t *conn, packet_t *packet) {
    packet->header.checksum = 0;
    packet->header.checksum = calculate_checksum(packet);
    
    ssize_t sent = sendto(conn->sockfd, packet, 
                         sizeof(packet_header_t) + packet->header.payload_len,
                         0, (struct sockaddr *)&conn->peer_addr, 
                         conn->peer_addr_len);
    
    if (sent > 0) {
        conn->stats.packets_sent++;
        conn->stats.bytes_sent += packet->header.payload_len;
    }
    
    return (sent > 0) ? 0 : -1;
}

// Helper: Process ACK
static void process_ack(udp_plus_conn_t *conn, uint32_t ack_num) {
    pthread_mutex_lock(&conn->mutex);
    
    // Update last ACK received
    if (ack_num > conn->last_ack_received) {
        uint64_t now = get_time_us();
        
        // Calculate RTT for acknowledged packets
        packet_entry_t *entry = conn->send_buffer;
        while (entry) {
            if (entry->seq_num < ack_num && !entry->acked) {
                uint64_t rtt = now - entry->send_time;
                if (rtt > 0 && rtt < 10000000) { // Sanity check: < 10 seconds
                    update_rto(conn, rtt);
                }
                entry->acked = true;
            }
            entry = entry->next;
        }
        
        conn->last_ack_received = ack_num;
        
        // Remove ACKed packets from send buffer
        packet_entry_t *prev = NULL;
        entry = conn->send_buffer;
        while (entry) {
            packet_entry_t *next = entry->next;
            if (entry->seq_num < ack_num && entry->acked) {
                if (prev) {
                    prev->next = next;
                } else {
                    conn->send_buffer = next;
                }
                if (entry == conn->send_buffer_tail) {
                    conn->send_buffer_tail = prev;
                }
                free(entry);
            } else {
                prev = entry;
            }
            entry = next;
        }
    } else if (ack_num == conn->last_ack_received) {
        // Duplicate ACK
        conn->stats.duplicate_acks++;
    }
    
    pthread_mutex_unlock(&conn->mutex);
}

// Helper: Process SACK blocks
static void process_sack(udp_plus_conn_t *conn, const sack_block_t *blocks, int num_blocks) {
    pthread_mutex_lock(&conn->mutex);
    
    uint64_t now = get_time_us();
    packet_entry_t *entry = conn->send_buffer;
    
    // Mark packets in SACK blocks as received (but not ACKed)
    while (entry) {
        for (int i = 0; i < num_blocks; i++) {
            if (entry->seq_num >= blocks[i].start_seq && 
                entry->seq_num < blocks[i].end_seq) {
                // Packet was received, update RTT estimate
                if (!entry->acked) {
                    uint64_t rtt = now - entry->send_time;
                    if (rtt > 0 && rtt < 10000000) {
                        update_rto(conn, rtt);
                    }
                }
            }
        }
        entry = entry->next;
    }
    
    // Retransmit only packets not in SACK blocks and not ACKed
    entry = conn->send_buffer;
    while (entry) {
        if (!entry->acked && entry->retransmit_time <= now) {
            bool in_sack = false;
            for (int i = 0; i < num_blocks; i++) {
                if (entry->seq_num >= blocks[i].start_seq && 
                    entry->seq_num < blocks[i].end_seq) {
                    in_sack = true;
                    break;
                }
            }
            
            if (!in_sack && entry->seq_num < conn->last_ack_received) {
                // Retransmit
                send_packet(conn, &entry->packet);
                entry->retransmit_count++;
                entry->retransmit_time = now + conn->rto;
                conn->stats.packets_retransmitted++;
            }
        }
        entry = entry->next;
    }
    
    pthread_mutex_unlock(&conn->mutex);
}

// Helper: Check and retransmit packets
static void check_retransmissions(udp_plus_conn_t *conn) {
    pthread_mutex_lock(&conn->mutex);
    
    uint64_t now = get_time_us();
    packet_entry_t *entry = conn->send_buffer;
    
    while (entry) {
        if (!entry->acked && entry->retransmit_time <= now) {
            send_packet(conn, &entry->packet);
            entry->retransmit_count++;
            entry->retransmit_time = now + conn->rto;
            conn->stats.packets_retransmitted++;
        }
        entry = entry->next;
    }
    
    pthread_mutex_unlock(&conn->mutex);
}

// Helper: Receive and process incoming packets
static int receive_packet(udp_plus_conn_t *conn, packet_t *packet) {
    struct sockaddr_in from_addr;
    socklen_t from_len = sizeof(from_addr);
    
    ssize_t recvd = recvfrom(conn->sockfd, packet, sizeof(packet_t), 0,
                             (struct sockaddr *)&from_addr, &from_len);
    
    if (recvd < (ssize_t)sizeof(packet_header_t)) {
        return -1;
    }
    
    // Validate magic and checksum
    if (packet->header.magic != UDP_PLUS_MAGIC) {
        return -1;
    }
    
    if (!validate_checksum(packet)) {
        return -1;
    }
    
    conn->stats.packets_received++;
    conn->stats.bytes_received += packet->header.payload_len;
    
    // Process based on packet type
    switch (packet->header.type) {
        case ACK:
            process_ack(conn, packet->header.ack_num);
            break;
            
        case SACK: {
            sack_packet_t *sack_pkt = (sack_packet_t *)packet;
            process_ack(conn, packet->header.ack_num);
            if (sack_pkt->num_sack_blocks > 0) {
                process_sack(conn, sack_pkt->blocks, sack_pkt->num_sack_blocks);
            }
            break;
        }
        
        case DATA:
            // Handle data packet
            break;
            
        default:
            break;
    }
    
    return 0;
}

// Initialize connection
int udp_plus_init(udp_plus_conn_t *conn, const char *host, int port) {
    memset(conn, 0, sizeof(udp_plus_conn_t));
    
    // Create socket
    conn->sockfd = socket(AF_INET, SOCK_DGRAM, 0);
    if (conn->sockfd < 0) {
        return -1;
    }
    
    // Set up peer address
    if (host && port > 0) {
        conn->peer_addr.sin_family = AF_INET;
        conn->peer_addr.sin_port = htons(port);
        if (inet_pton(AF_INET, host, &conn->peer_addr.sin_addr) <= 0) {
            close(conn->sockfd);
            return -1;
        }
        conn->peer_addr_len = sizeof(conn->peer_addr);
    }
    
    // Initialize sequence numbers
    conn->next_seq_num = 1;
    conn->expected_seq_num = 1;
    conn->last_ack_received = 0;
    
    // Initialize flow control
    conn->send_window = MAX_WINDOW_SIZE;
    conn->recv_window = MAX_WINDOW_SIZE;
    conn->congestion_window = 1;
    conn->ssthresh = 65535;
    
    // Initialize RTO
    conn->rto = INITIAL_RTO_MS * 1000;
    conn->srtt = 0;
    conn->rttvar = 0;
    
    // Initialize buffers
    conn->send_buffer = NULL;
    conn->send_buffer_tail = NULL;
    conn->recv_buffer = NULL;
    conn->recv_buffer_tail = NULL;
    
    // Initialize state
    conn->state = CLOSED;
    conn->running = true;
    
    // Initialize mutex and condition variable
    pthread_mutex_init(&conn->mutex, NULL);
    pthread_cond_init(&conn->cond, NULL);
    
    // Create epoll instance
    conn->epoll_fd = epoll_create1(0);
    if (conn->epoll_fd < 0) {
        close(conn->sockfd);
        return -1;
    }
    
    // Add socket to epoll
    struct epoll_event ev;
    ev.events = EPOLLIN | EPOLLET;
    ev.data.fd = conn->sockfd;
    if (epoll_ctl(conn->epoll_fd, EPOLL_CTL_ADD, conn->sockfd, &ev) < 0) {
        close(conn->epoll_fd);
        close(conn->sockfd);
        return -1;
    }
    
    return 0;
}

// Connect to remote host
int udp_plus_connect(udp_plus_conn_t *conn, const char *host, int port) {
    if (udp_plus_init(conn, host, port) < 0) {
        return -1;
    }
    
    // Send SYN packet (simplified - just establish connection)
    packet_t syn_packet;
    memset(&syn_packet, 0, sizeof(syn_packet));
    syn_packet.header.magic = UDP_PLUS_MAGIC;
    syn_packet.header.seq_num = conn->next_seq_num++;
    syn_packet.header.type = DATA;
    syn_packet.header.flags = 0x01; // SYN flag
    
    if (send_packet(conn, &syn_packet) < 0) {
        return -1;
    }
    
    conn->state = CONNECTING;
    
    // Wait for response (simplified)
    struct epoll_event events[1];
    int nfds = epoll_wait(conn->epoll_fd, events, 1, 5000);
    if (nfds > 0) {
        conn->state = ESTABLISHED;
        return 0;
    }
    
    return -1;
}

// Send data
ssize_t udp_plus_send(udp_plus_conn_t *conn, const void *data, size_t len) {
    if (conn->state != ESTABLISHED) {
        return -1;
    }
    
    size_t sent = 0;
    const uint8_t *data_ptr = (const uint8_t *)data;
    
    while (sent < len) {
        size_t chunk_size = (len - sent > MAX_PAYLOAD_SIZE) ? 
                           MAX_PAYLOAD_SIZE : (len - sent);
        
        packet_t packet;
        memset(&packet, 0, sizeof(packet));
        packet.header.magic = UDP_PLUS_MAGIC;
        packet.header.seq_num = conn->next_seq_num;
        packet.header.type = DATA;
        packet.header.payload_len = chunk_size;
        memcpy(packet.payload, data_ptr + sent, chunk_size);
        
        // Add to send buffer
        packet_entry_t *entry = malloc(sizeof(packet_entry_t));
        if (!entry) {
            return sent;
        }
        
        entry->packet = packet;
        entry->seq_num = conn->next_seq_num;
        entry->send_time = get_time_us();
        entry->retransmit_time = entry->send_time + conn->rto;
        entry->retransmit_count = 0;
        entry->acked = false;
        entry->next = NULL;
        
        pthread_mutex_lock(&conn->mutex);
        if (conn->send_buffer_tail) {
            conn->send_buffer_tail->next = entry;
        } else {
            conn->send_buffer = entry;
        }
        conn->send_buffer_tail = entry;
        pthread_mutex_unlock(&conn->mutex);
        
        // Send packet
        if (send_packet(conn, &packet) < 0) {
            return sent;
        }
        
        conn->next_seq_num += chunk_size;
        sent += chunk_size;
    }
    
    return sent;
}

// Receive data (with in-order delivery)
ssize_t udp_plus_recv(udp_plus_conn_t *conn, void *data, size_t len) {
    if (conn->state != ESTABLISHED) {
        return -1;
    }
    
    // Check for retransmissions
    check_retransmissions(conn);
    
    // Wait for data with epoll
    struct epoll_event events[1];
    int timeout_ms = 100;
    int nfds = epoll_wait(conn->epoll_fd, events, 1, timeout_ms);
    
    if (nfds > 0 && events[0].data.fd == conn->sockfd) {
        packet_t packet;
        if (receive_packet(conn, &packet) == 0 && 
            packet.header.type == DATA) {
            
            uint32_t seq_num = packet.header.seq_num;
            
            if (seq_num == conn->expected_seq_num) {
                // In-order packet
                size_t copy_len = (packet.header.payload_len < len) ? 
                                 packet.header.payload_len : len;
                memcpy(data, packet.payload, copy_len);
                conn->expected_seq_num += packet.header.payload_len;
                
                // Send ACK
                packet_t ack_packet;
                memset(&ack_packet, 0, sizeof(ack_packet));
                ack_packet.header.magic = UDP_PLUS_MAGIC;
                ack_packet.header.ack_num = conn->expected_seq_num;
                ack_packet.header.type = ACK;
                send_packet(conn, &ack_packet);
                
                // Process buffered out-of-order packets
                pthread_mutex_lock(&conn->mutex);
                recv_entry_t *entry = conn->recv_buffer;
                recv_entry_t *prev = NULL;
                while (entry) {
                    if (entry->seq_num == conn->expected_seq_num) {
                        // Can deliver this packet
                        size_t copy_len2 = (entry->len < (len - copy_len)) ? 
                                         entry->len : (len - copy_len);
                        memcpy((uint8_t *)data + copy_len, entry->data, copy_len2);
                        copy_len += copy_len2;
                        conn->expected_seq_num += entry->len;
                        
                        // Remove from buffer
                        recv_entry_t *next = entry->next;
                        if (prev) {
                            prev->next = next;
                        } else {
                            conn->recv_buffer = next;
                        }
                        if (entry == conn->recv_buffer_tail) {
                            conn->recv_buffer_tail = prev;
                        }
                        free(entry);
                        entry = next;
                    } else {
                        prev = entry;
                        entry = entry->next;
                    }
                }
                pthread_mutex_unlock(&conn->mutex);
                
                return copy_len;
            } else if (seq_num > conn->expected_seq_num) {
                // Out-of-order packet - buffer it
                recv_entry_t *entry = malloc(sizeof(recv_entry_t));
                if (entry) {
                    entry->seq_num = seq_num;
                    entry->len = packet.header.payload_len;
                    memcpy(entry->data, packet.payload, packet.header.payload_len);
                    entry->received = true;
                    entry->next = NULL;
                    
                    // Insert in order
                    pthread_mutex_lock(&conn->mutex);
                    recv_entry_t *prev = NULL;
                    recv_entry_t *curr = conn->recv_buffer;
                    while (curr && curr->seq_num < seq_num) {
                        prev = curr;
                        curr = curr->next;
                    }
                    if (prev) {
                        prev->next = entry;
                    } else {
                        conn->recv_buffer = entry;
                    }
                    entry->next = curr;
                    if (!curr) {
                        conn->recv_buffer_tail = entry;
                    }
                    pthread_mutex_unlock(&conn->mutex);
                    
                    // Send SACK
                    packet_t sack_packet;
                    memset(&sack_packet, 0, sizeof(sack_packet));
                    sack_packet.header.magic = UDP_PLUS_MAGIC;
                    sack_packet.header.ack_num = conn->expected_seq_num;
                    sack_packet.header.type = SACK;
                    send_packet(conn, &sack_packet);
                }
            }
            // Duplicate or old packet - ignore
        }
    }
    
    return 0;
}

// Close connection
int udp_plus_close(udp_plus_conn_t *conn) {
    conn->running = false;
    
    // Send FIN
    packet_t fin_packet;
    memset(&fin_packet, 0, sizeof(fin_packet));
    fin_packet.header.magic = UDP_PLUS_MAGIC;
    fin_packet.header.seq_num = conn->next_seq_num++;
    fin_packet.header.type = FIN;
    send_packet(conn, &fin_packet);
    
    conn->state = FIN_WAIT;
    
    return 0;
}

// Cleanup
void udp_plus_cleanup(udp_plus_conn_t *conn) {
    if (!conn) return;
    
    conn->running = false;
    
    // Free send buffer
    packet_entry_t *entry = conn->send_buffer;
    while (entry) {
        packet_entry_t *next = entry->next;
        free(entry);
        entry = next;
    }
    
    // Free receive buffer
    recv_entry_t *rentry = conn->recv_buffer;
    while (rentry) {
        recv_entry_t *next = rentry->next;
        free(rentry);
        rentry = next;
    }
    
    if (conn->epoll_fd >= 0) {
        close(conn->epoll_fd);
    }
    if (conn->sockfd >= 0) {
        close(conn->sockfd);
    }
    
    pthread_mutex_destroy(&conn->mutex);
    pthread_cond_destroy(&conn->cond);
}

// Get statistics
void udp_plus_get_stats(udp_plus_conn_t *conn, conn_stats_t *stats) {
    if (!conn || !stats) return;
    
    pthread_mutex_lock(&conn->mutex);
    *stats = conn->stats;
    pthread_mutex_unlock(&conn->mutex);
}

