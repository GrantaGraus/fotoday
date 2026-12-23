CXX ?= g++
CXXFLAGS ?= -std=c++17 -O3 -pthread -Wall -Wextra -Wpedantic

.PHONY: all clean test
all: fotoday

fotoday: src/fotoday.cpp
	$(CXX) $(CXXFLAGS) $< -o $@

clean:
	rm -f fotoday

test: fotoday
	bash tests/smoke.sh
