CXX ?= g++
CXXFLAGS ?= -std=c++17 -O3 -pthread -Wall -Wextra -Wpedantic
BENCH_NODES ?= 100000

.PHONY: all clean test benchmark
all: fotoday

fotoday: src/fotoday.cpp
	$(CXX) $(CXXFLAGS) $< -o $@

clean:
	rm -f fotoday

test: fotoday
	bash tests/smoke.sh
	python3 tests/search_benchmark.py ./fotoday --nodes 5000

benchmark: fotoday
	python3 tests/search_benchmark.py ./fotoday --nodes $(BENCH_NODES) --repeats 3
