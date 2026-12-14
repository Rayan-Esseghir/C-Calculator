# Makefile for C-Calculator (calc-pro)
CC      ?= gcc
CFLAGS  ?= -O2 -Wall -Wextra -Iinclude
LDFLAGS ?= -lm

SRC     := $(wildcard src/*.c)
LIB_SRC := $(filter-out src/main.c, $(SRC))

ifeq ($(OS),Windows_NT)
    EXT     := .exe
    LDFLAGS += -lws2_32
    RM      := del /Q /F
else
    EXT     :=
    RM      := rm -f
endif

ifeq ($(READLINE),1)
    CFLAGS  += -DUSE_READLINE
    LDFLAGS += -lreadline
endif

TARGET      := calc-pro$(EXT)
TEST_TARGET := test_calc$(EXT)
GUI_TARGET  := calc-gtk$(EXT)

.PHONY: all test gui web clean

all: $(TARGET)

$(TARGET): $(SRC) include/calc.h
	$(CC) $(CFLAGS) $(SRC) -o $(TARGET) $(LDFLAGS)

test: $(TEST_TARGET)
	./$(TEST_TARGET)

$(TEST_TARGET): $(LIB_SRC) tests/test_calc.c include/calc.h
	$(CC) $(CFLAGS) $(LIB_SRC) tests/test_calc.c -o $(TEST_TARGET) $(LDFLAGS)

gui: $(LIB_SRC) gui/calc_gtk.c include/calc.h
	$(CC) $(CFLAGS) $(LIB_SRC) gui/calc_gtk.c $$(pkg-config --cflags --libs gtk+-3.0) -o $(GUI_TARGET) $(LDFLAGS)

web: $(TARGET)
	./$(TARGET) --web

clean:
	$(RM) $(TARGET) $(TEST_TARGET) $(GUI_TARGET) *.o
