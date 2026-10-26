# Makefile for ConcurrentCache C++ implementation
CXX = g++
CXXFLAGS = -std=c++14 -O2 -Wall -pthread
DEBUG_FLAGS = -std=c++14 -g -Wall -pthread

TARGETS = basic_test benchmark example_usage

.PHONY: all clean debug test

all: $(TARGETS)

basic_test: basic_test.cpp concurrent_cache.cpp cache_stats.cpp ticker.cpp \
            padded_atomic_long.cpp node.cpp access_order_deque.cpp \
            frequency_sketch.cpp mpsc_write_buffer.cpp striped_read_buffer.cpp
	$(CXX) $(CXXFLAGS) -o basic_test basic_test.cpp

benchmark: benchmark.cpp concurrent_cache.cpp cache_stats.cpp ticker.cpp \
           padded_atomic_long.cpp node.cpp access_order_deque.cpp \
           frequency_sketch.cpp mpsc_write_buffer.cpp striped_read_buffer.cpp \
           zipfian_generator.cpp
	$(CXX) $(CXXFLAGS) -o benchmark benchmark.cpp

example_usage: example_usage.cpp concurrent_cache.cpp cache_stats.cpp ticker.cpp \
               padded_atomic_long.cpp node.cpp access_order_deque.cpp \
               frequency_sketch.cpp mpsc_write_buffer.cpp striped_read_buffer.cpp
	$(CXX) $(CXXFLAGS) -o example_usage example_usage.cpp

test: basic_test
	./basic_test

debug: CXXFLAGS = $(DEBUG_FLAGS)
debug: clean all

clean:
	rm -f $(TARGETS) *.o *.exe
