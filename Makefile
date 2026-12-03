# CS 516000 Programming Assignment - Topology-Aware Multi-FPGA Partitioning
#
# Usage:
#   make                          build ./partitioner
#   ./partitioner <input> <output>
#   make run  IN=testcases/public1.txt OUT=out/public1.out
#   make check IN=testcases/public1.txt OUT=out/public1.out   (run + ./checker)
#   make test                     run + check all testcases/*.txt
#   make debug                    build with -O0 -g and sanitizers
#   make zip ID=<student_id>      pack <student_id>.zip for submission
#   make clean

CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O3 -march=x86-64 -Wall -Wextra
LDFLAGS  ?=

TARGET  := partitioner
SRC_DIR := src
OBJ_DIR := obj

SRCS := $(wildcard $(SRC_DIR)/*.cpp)
OBJS := $(patsubst $(SRC_DIR)/%.cpp,$(OBJ_DIR)/%.o,$(SRCS))
DEPS := $(OBJS:.o=.d)

IN  ?= testcases/public1.txt
OUT ?= out/$(basename $(notdir $(IN))).out
ID  ?= student_id

.PHONY: all clean debug run check test zip

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.cpp | $(OBJ_DIR)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(OBJ_DIR):
	mkdir -p $@

debug: CXXFLAGS := -std=c++17 -O0 -g -Wall -Wextra -fsanitize=address,undefined
debug: LDFLAGS  := -fsanitize=address,undefined
debug: clean $(TARGET)

run: $(TARGET)
	@mkdir -p $(dir $(OUT))
	./$(TARGET) $(IN) $(OUT)

check: run
	./checker $(IN) $(OUT)

test: $(TARGET)
	@mkdir -p out
	@for f in testcases/*.txt; do \
		n=$$(basename $$f .txt); \
		echo "===== $$n ====="; \
		/usr/bin/time -f "time: %es  mem: %MKB" ./$(TARGET) $$f out/$$n.out && \
		./checker $$f out/$$n.out; \
	done

zip: clean
	rm -f $(ID).zip
	zip -r $(ID).zip Makefile $(SRC_DIR) report.pdf

clean:
	rm -rf $(OBJ_DIR) $(TARGET)

-include $(DEPS)
