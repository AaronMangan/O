CXX ?= clang++
CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -Werror

SRCS = src/json.cpp src/config.cpp src/lexer.cpp src/parser.cpp src/codegen.cpp src/main.cpp
OBJS = $(SRCS:.cpp=.o)
TARGET = bin/oc

.PHONY: all clean test

all: $(TARGET)

$(TARGET): $(SRCS) $(wildcard src/*.hpp)
	@mkdir -p bin
	$(CXX) $(CXXFLAGS) $(SRCS) -o $(TARGET)

clean:
	rm -rf bin $(OBJS)

test: $(TARGET)
	./tests/run_tests.sh
	./tests/run_exception_tests.sh
	bash ./tests/run_json_tests.sh
