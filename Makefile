HAJIMU ?= ../../../jp/nihongo
CXXFLAGS ?= -O2 -Wall -Wextra -std=c++17
TARGET := hajimu_config.hjp
ifeq ($(OS),Windows_NT)
YAML_PREFIX ?= /ucrt64
CPPFLAGS += -I$(YAML_PREFIX)/include
# Use the UCRT64 import library; keep the MinGW thread runtime self-contained.
LDLIBS += -L$(YAML_PREFIX)/lib -Wl,-Bdynamic -lyaml
LDLIBS += -Wl,-Bstatic,--whole-archive -lwinpthread -Wl,--no-whole-archive,-Bdynamic
else ifeq ($(shell uname -s),Darwin)
YAML_PREFIX ?= $(if $(wildcard /opt/homebrew/include/yaml.h),/opt/homebrew,/usr/local)
CPPFLAGS += -I$(YAML_PREFIX)/include
LDLIBS += $(YAML_PREFIX)/lib/libyaml.a
else
LDLIBS += -lyaml
endif
.PHONY: all test
all: $(TARGET)
$(TARGET): plugin.cpp $(wildcard *.hpp *.h) Makefile
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I. -fPIC -shared plugin.cpp $(LDFLAGS) $(LDLIBS) -o $@
test: all
	python3 -X utf8 tests/regression.py "$(HAJIMU)"
	python3 -X utf8 tests/checked.py "$(HAJIMU)"

	python3 -X utf8 tests/revisions.py "$(HAJIMU)"
