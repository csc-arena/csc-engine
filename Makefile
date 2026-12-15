CXXFLAGS ?= -O3 -DNDEBUG
QUACKLE ?= ../quackle
QUACKLE_DATA ?= $(QUACKLE)/data
QUACKLE_LIB ?= $(QUACKLE)/build/libquackle.a

.PHONY: all test clean watch
all: build/engine build/referee

build:
	mkdir -p $@

build/engine: engine.cpp | build
	$(CXX) $(CXXFLAGS) -std=c++20 -Wall -Wextra -pedantic $< -o $@

build/referee: referee.cpp $(QUACKLE_LIB) $(QUACKLE)/searchaudit.h $(QUACKLE)/test/trademarkedboards.cpp | build
	$(CXX) $(CXXFLAGS) -std=c++20 -I$(QUACKLE) $< $(QUACKLE)/test/trademarkedboards.cpp $(QUACKLE_LIB) -pthread -o $@

build/nwl23.txt: build/referee $(QUACKLE_DATA)/lexica/nwl23.dawg
	$< $(QUACKLE_DATA) nwl23 --words > $@.tmp
	mv $@.tmp $@

build/test-engine: engine_test.cpp engine.cpp | build
	$(CXX) $(CXXFLAGS) -UNDEBUG -std=c++20 -Wall -Wextra -pedantic $< -o $@

build/test-referee: referee_test.cpp referee.cpp $(QUACKLE_LIB) $(QUACKLE)/searchaudit.h $(QUACKLE)/test/trademarkedboards.cpp | build
	$(CXX) $(CXXFLAGS) -UNDEBUG -std=c++20 -I$(QUACKLE) $< $(QUACKLE)/test/trademarkedboards.cpp $(QUACKLE_LIB) -pthread -o $@

test: build/test-engine build/test-referee
	build/test-engine
	build/test-referee
	PYTHONDONTWRITEBYTECODE=1 python3 -m unittest watch_test

watch: all build/nwl23.txt
	python3 watch.py $(WATCH_ARGS)

clean:
	rm -r build
