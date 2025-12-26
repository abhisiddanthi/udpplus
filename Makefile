CC = gcc
CFLAGS = -Wall -Wextra -O2 -g -std=c11
LDFLAGS = -lpthread -lm

SRC_DIR = src
TEST_DIR = tests
BENCHMARK_DIR = benchmarks
DASHBOARD_DIR = dashboard

# Source files
SRCS = $(wildcard $(SRC_DIR)/*.c)
OBJS = $(SRCS:.c=.o)

# Test files
TEST_SRCS = $(wildcard $(TEST_DIR)/*.c)
TEST_OBJS = $(TEST_SRCS:.c=.o)

# Benchmark files
BENCHMARK_SRCS = $(wildcard $(BENCHMARK_DIR)/*.c)

# Targets
TARGET = udp_plus
TEST_TARGET = test_udp_plus
BENCHMARK_TARGET = benchmark_udp_plus

.PHONY: all clean test benchmark dashboard

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

test: $(TEST_TARGET)
	./$(TEST_TARGET)

$(TEST_TARGET): $(OBJS) $(TEST_OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

benchmark: $(BENCHMARK_TARGET)
	./$(BENCHMARK_TARGET)

$(BENCHMARK_TARGET): $(OBJS) $(BENCHMARK_SRCS:.c=.o)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

dashboard:
	cd $(DASHBOARD_DIR) && python3 dashboard.py

clean:
	rm -f $(TARGET) $(TEST_TARGET) $(BENCHMARK_TARGET)
	rm -f $(SRC_DIR)/*.o $(TEST_DIR)/*.o $(BENCHMARK_DIR)/*.o





