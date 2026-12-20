CXXFLAGS ?= -O3 -DNDEBUG

.PHONY: all test clean
all: build/engine

build:
	mkdir -p $@

build/engine: engine.cpp | build
	$(CXX) $(CXXFLAGS) -std=c++20 -Wall -Wextra -pedantic $< -o $@

build/test-engine: engine_test.cpp engine.cpp | build
	$(CXX) $(CXXFLAGS) -UNDEBUG -std=c++20 -Wall -Wextra -pedantic $< -o $@

test: build/test-engine
	build/test-engine

clean:
	rm -rf build
