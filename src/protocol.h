#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>
#include <stdbool.h>
#include <sys/socket.h>
#include <netinet/in.h>

// Protocol constants
#define UDP_PLUS_MAGIC 0x55445050  // "UDPP"
#define MAX_PAYLOAD_SIZE 1400
#define MAX_WINDOW_SIZE 65535
#define INITIAL_RTO_MS 100
#define MAX_RTO_MS 60000
#define MIN_RTO_MS 10
#define MAX_SACK_BLOCKS 4
#define MAX_SEQ_NUM 0xFFFFFFFF

// Packet types
typedef enum {
    DATA = 0x01,
    ACK = 0x02,
    SACK = 0x03,
    FIN = 0x04,
    RST = 0x05
} packet_type_t;

// Packet header structure
typedef struct {
    uint32_t magic;          // Magic number for validation
    uint32_t seq_num;        // Sequence number
    uint32_t ack_num;        // Acknowledgment number
    uint16_t window;         // Receive window size
    uint8_t type;            // Packet type
    uint8_t flags;           // Flags (SYN, FIN, RST, etc.)
    uint16_t payload_len;    // Payload length
    uint32_t checksum;       // Checksum
} __attribute__((packed)) packet_header_t;

// SACK block
typedef struct {
    uint32_t start_seq;      // Start of block
    uint32_t end_seq;        // End of block (exclusive)
} sack_block_t;

// SACK packet extension
typedef struct {
    packet_header_t header;
    uint8_t num_sack_blocks; // Number of SACK blocks
    sack_block_t blocks[MAX_SACK_BLOCKS];
} sack_packet_t;

// Full packet structure
typedef struct {
    packet_header_t header;
    uint8_t payload[MAX_PAYLOAD_SIZE];
} packet_t;

// Connection state
typedef enum {
    CLOSED,
    LISTENING,
    CONNECTING,
    ESTABLISHED,
    FIN_WAIT,
    CLOSING,
    TIME_WAIT
} conn_state_t;

// Packet buffer entry
typedef struct packet_entry {
    packet_t packet;
    uint32_t seq_num;
    uint64_t send_time;      // Timestamp when sent
    uint64_t retransmit_time; // When to retransmit
    int retransmit_count;    // Number of retransmissions
    bool acked;              // Whether this packet has been ACKed
    struct packet_entry *next;
} packet_entry_t;

// Receive buffer entry
typedef struct recv_entry {
    uint32_t seq_num;
    uint8_t data[MAX_PAYLOAD_SIZE];
    uint16_t len;
    bool received;
    struct recv_entry *next;
} recv_entry_t;

// Connection statistics
typedef struct {
    uint64_t bytes_sent;
    uint64_t bytes_received;
    uint64_t packets_sent;
    uint64_t packets_received;
    uint64_t packets_retransmitted;
    uint64_t packets_lost;
    uint64_t duplicate_acks;
    double rtt_samples[10];
    int rtt_sample_count;
    double smoothed_rtt;
    double rtt_var;
} conn_stats_t;

// Calculate packet checksum
uint32_t calculate_checksum(const packet_t *packet);

// Validate packet checksum
bool validate_checksum(const packet_t *packet);

#endif // PROTOCOL_H





