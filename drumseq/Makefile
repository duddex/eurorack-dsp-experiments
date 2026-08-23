EURORACK ?= ../eurorack
ROOT     ?= ..

CXX      ?= g++
# -DTEST is the stmlib switch for host builds: it drops the .ramtext section
# attribute and swaps the ARM inline assembly in stmlib/dsp/dsp.h for plain C++.
CXXFLAGS := -O2 -g -Wall -DTEST -I$(EURORACK) -I$(ROOT) $(CXXFLAGS)
# -lwinmm provides waveOut, the Windows multimedia playback API; -static avoids
# a runtime dependency on the MSYS2 copy of libwinpthread.
LDFLAGS  := -static -lwinmm

TARGET    = drumseq.exe
BUILD_DIR = build

VPATH = .:$(ROOT)/audio:$(ROOT)/drums:$(EURORACK)/peaks:$(EURORACK)/peaks/drums:$(EURORACK)/stmlib/utils

CC_FILES = drumseq.cc \
	wave_out.cc \
	drum_kit.cc \
	bass_drum.cc \
	fm_drum.cc \
	high_hat.cc \
	snare_drum.cc \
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
	./$(TARGET)

clean:
	rm -rf $(BUILD_DIR) $(TARGET)

.PHONY: all demo clean
