#include "protocol.h"
#include <string.h>

uint32_t calculate_checksum(const packet_t *packet) {
    uint32_t sum = 0;
    size_t len = sizeof(packet_header_t) + packet->header.payload_len;
    
    // Zero out checksum field
    packet_t temp = *packet;
    temp.header.checksum = 0;
    
    // Calculate checksum
    for (size_t i = 0; i < len / 2; i++) {
        sum += ((const uint16_t *)&temp)[i];
    }
    
    // Handle odd byte
    if (len % 2) {
        sum += ((const uint8_t *)&temp)[len - 1] << 8;
    }
    
    // Fold to 16 bits
    while (sum >> 16) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }
    
    return ~sum;
}

bool validate_checksum(const packet_t *packet) {
    uint32_t checksum = packet->header.checksum;
    packet_t temp = *packet;
    temp.header.checksum = 0;
    
    uint32_t calculated = calculate_checksum(&temp);
    return checksum == calculated;
}

