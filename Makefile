HAJIMU ?= ../../../jp/nihongo
CXXFLAGS ?= -O2 -Wall -Wextra -std=c++17
TARGET := hajimu_config.hjp
YAML_PREFIX ?= $(if $(wildcard /opt/homebrew/include/yaml.h),/opt/homebrew,/usr/local)
LDLIBS += -I$(YAML_PREFIX)/include $(YAML_PREFIX)/lib/libyaml.a
.PHONY: all test
all: $(TARGET)
$(TARGET): plugin.cpp $(wildcard *.hpp *.h) Makefile
	$(CXX) $(CXXFLAGS) -I. -fPIC -shared plugin.cpp $(LDLIBS) -o $@
test: all
	python3 tests/regression.py "$(HAJIMU)"
