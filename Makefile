CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic -fPIC
INCLUDES := -Iinclude

BSON_PKG ?= libbson-1.0
BSON_CFLAGS := $(shell pkg-config --cflags $(BSON_PKG) 2>/dev/null)
BSON_LIBS := $(shell pkg-config --libs $(BSON_PKG) 2>/dev/null || echo -lbson-1.0)

SRCS := src/extension.c src/match.c
OBJS := $(SRCS:src/%.c=build/%.o)
TEST_SRC := tests/test_match.c
TEST_BIN := build/test_match

GCOV ?= gcov-14
COV_DIR := build/cov
COV_FLAGS := --coverage -O0 -g
COV_SRCS := src/match.c
COV_OBJS := $(COV_SRCS:src/%.c=$(COV_DIR)/%.o)
COV_TEST_BIN := $(COV_DIR)/test_match

UNAME_S := $(shell uname -s)

ifeq ($(UNAME_S),Darwin)
	TARGET := build/chikkadb.dylib
	LDFLAGS += -dynamiclib -undefined dynamic_lookup $(BSON_LIBS)
else ifneq (,$(findstring MINGW,$(UNAME_S))$(findstring MSYS,$(UNAME_S))$(findstring CYGWIN,$(UNAME_S)))
	TARGET := build/chikkadb.dll
	LDFLAGS += -shared $(BSON_LIBS)
else
	TARGET := build/chikkadb.so
	LDFLAGS += -shared $(BSON_LIBS)
endif

.PHONY: all test clean coverage clean-cov

all: $(TARGET)

build/%.o: src/%.c include/chikkadb.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(INCLUDES) $(BSON_CFLAGS) -c $< -o $@

$(TARGET): $(OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(OBJS) -o $@ $(LDFLAGS)

$(TEST_BIN): $(TEST_SRC) src/match.c include/chikkadb.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -DCHIKKADB_NO_SQLITE $(INCLUDES) $(BSON_CFLAGS) $(TEST_SRC) src/match.c -o $@ $(BSON_LIBS)

test: $(TEST_BIN)
	./$(TEST_BIN)

$(COV_DIR)/%.o: src/%.c include/chikkadb.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(COV_FLAGS) -DCHIKKADB_NO_SQLITE $(INCLUDES) $(BSON_CFLAGS) -c $< -o $@

$(COV_TEST_BIN): $(TEST_SRC) $(COV_OBJS) include/chikkadb.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(COV_FLAGS) -DCHIKKADB_NO_SQLITE $(INCLUDES) $(BSON_CFLAGS) $(TEST_SRC) $(COV_OBJS) -o $@ $(BSON_LIBS)

coverage: clean-cov $(COV_TEST_BIN)
	./$(COV_TEST_BIN)
	$(GCOV) -b -c -o $(COV_DIR) src/match.c
	mv match.c.gcov $(COV_DIR)/

clean-cov:
	rm -rf $(COV_DIR) *.gcov

clean:
	rm -rf build