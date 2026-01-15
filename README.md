# UDP Plus — Reliable Transport over UDP

UDP Plus is a user-space transport protocol that adds **reliability, in-order delivery, and congestion awareness** on top of UDP. The goal of this project is to understand and re-implement core transport-layer mechanisms normally provided by TCP, while retaining the flexibility and low overhead of UDP.

## What it does
- Guarantees **reliable, in-order delivery** using sequence numbers, ACKs, and receiver reassembly
- Recovers from packet loss using **adaptive retransmission timers** and **Selective Acknowledgments (SACK)**
- Implements **TCP-style congestion control** (slow start, congestion avoidance, fast recovery)
- Uses **epoll-based non-blocking I/O** and **zero-copy buffer handoff** to improve throughput and reduce CPU usage
- Includes an **automated test and benchmark harness** with loss/latency injection for reproducible evaluation

## Why this project
This project was built to deeply understand how real transport protocols work under the hood—how reliability, flow control, and congestion control are engineered rather than assumed.

## Key results
- Up to **60% fewer retransmissions** with SACK-based loss recovery  
- Up to **2× higher throughput** and ~**30% lower CPU usage** compared to a naïve UDP implementation

## References
Design and algorithms are based on transport-layer principles from  
*Kurose & Ross, Computer Networking: A Top-Down Approach (Chapter 3)*.
