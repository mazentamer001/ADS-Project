CXX      := g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -pedantic -Ids -Isrc -DHAVE_SIMS -DHAVE_GRAPHALGOS

DS_SRCS := ds/Graph.cpp ds/Queue.cpp ds/Stack.cpp
APP_SRCS := src/Parser.cpp src/SimParser.cpp src/GraphAlgos.cpp \
            src/TimingAnalyzer.cpp src/VCDWriter.cpp \
            src/EventSim.cpp src/LevelizedSim.cpp \
            src/GlitchDetector.cpp src/FaultSim.cpp
CORE_SRCS := $(DS_SRCS) $(APP_SRCS)

BINS := sim test_ds test_analysis test_circuits test_sim bench_queues

.PHONY: all test bench demo generate-adders clean

all: $(BINS)

sim: $(CORE_SRCS) src/main.cpp
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) src/main.cpp -o $@

test_ds: $(CORE_SRCS) tests/test_ds.cpp
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) tests/test_ds.cpp -o $@

test_analysis: $(CORE_SRCS) tests/test_analysis.cpp
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) tests/test_analysis.cpp -o $@

test_circuits: $(CORE_SRCS) tests/test_circuits.cpp
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) tests/test_circuits.cpp -o $@

test_sim: $(CORE_SRCS) tests/test_sim.cpp
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) tests/test_sim.cpp -o $@

bench_queues: $(CORE_SRCS) tests/bench_queues.cpp
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) tests/bench_queues.cpp -o $@

test: test_ds test_analysis test_circuits test_sim
	./test_ds
	./test_analysis tests
	./test_circuits
	./test_sim

bench: bench_queues
	./bench_queues

demo: sim
	@mkdir -p waves
	@for s in tests/full_adder tests/ripple8 tests/cla8 tests/counter tests/counter4 tests/glitch tests/tribuf; do \
		name=$$(basename $$s); \
		echo "=== $$name ==="; \
		./sim $$s.net $$s.stim -o waves/$$name.vcd --glitches; \
	done
	@echo "=== loop_error ==="
	@./sim tests/loop_error.net || true

generate-adders:
	python3 tools/gen_adders.py tests

clean:
	rm -f $(BINS) *.vcd test_analysis.vcd
	rm -rf waves build
