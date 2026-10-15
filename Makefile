CC = g++
CXXFLAGS = -Wall -Wextra -O2 -std=c++20
LIB = -luring
TARGET = main

# 소스 파일 디렉토리
SRC_DIR = ./src

SRCS = $(notdir $(wildcard $(SRC_DIR)/*.cc))

OBJS = $(SRCS:.cc=.o)
OBJECTS = $(patsubst %.o,$(SRC_DIR)/%.o,$(OBJS))

DEPS = $(OBJECTS:.o=.d)

all: main

$(SRC_DIR)/%.o : $(SRC_DIR)/%.cc
	$(CC) $(CXXFLAGS) -c $< -o $@ -MD

$(TARGET) : $(OBJECTS)
	$(CC) $(CXXFLAGS) $(OBJECTS) -o $(TARGET) $(LIB)

.PHONY: clean all
clean:
	rm -f $(OBJECTS) $(DEPS) $(TARGET)

-include $(DEPS)
