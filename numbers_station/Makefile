EURORACK ?= ../eurorack

CXX      ?= g++
# -DTEST is the stmlib switch for host builds: it drops the .ramtext section
# attribute and swaps the ARM inline assembly in stmlib/dsp/dsp.h for plain C++.
CXXFLAGS := -O2 -g -Wall -DTEST -I$(EURORACK) $(CXXFLAGS)
# -static avoids a runtime dependency on the MSYS2 copy of libwinpthread.
LDFLAGS  := -static

TARGET    = numbers_station.exe
BUILD_DIR = build

VPATH = .:$(EURORACK)/peaks:$(EURORACK)/peaks/number_station:$(EURORACK)/stmlib/utils

CC_FILES = numbers_station.cc \
	number_station.cc \
	resources.cc \
	random.cc

OBJS = $(addprefix $(BUILD_DIR)/,$(CC_FILES:.cc=.o))

all: $(TARGET)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/%.o: %.cc | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(TARGET): $(OBJS)
	$(CXX) -o $@ $(OBJS) $(LDFLAGS)

demo: $(TARGET)
	./$(TARGET) -o numbers_station.wav

clean:
	rm -rf $(BUILD_DIR) $(TARGET)

.PHONY: all demo clean
