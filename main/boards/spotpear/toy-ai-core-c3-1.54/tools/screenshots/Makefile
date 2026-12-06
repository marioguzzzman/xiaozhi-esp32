# Desktop renderer for the README screenshots.
#
# Needs a build of the firmware first (for managed_components/), then:
#   make -C main/boards/spotpear/toy-ai-core-c3-1.54/tools/screenshots
# The PNGs land in ../../screenshots/.

ROOT     := ../../../../../..
LVGL     := $(ROOT)/managed_components/lvgl__lvgl
FONTS    := $(ROOT)/managed_components/78__xiaozhi-fonts
BOARD    := ../..
OUT      := $(BOARD)/screenshots
BUILD    := build

LVGL_SRC := $(shell find $(LVGL)/src -name '*.c')
FONT_SRC := $(FONTS)/src/font_noto_sans_basic_16_4.c $(FONTS)/src/font_material_symbols_16_4.c
C_OBJ    := $(patsubst $(ROOT)/%.c,$(BUILD)/%.o,$(LVGL_SRC) $(FONT_SRC))

DEFS     := -DLV_CONF_SKIP -DLV_COLOR_DEPTH=16 -DLV_MEM_SIZE=262144U -DLV_USE_LOG=0
INC      := -I$(LVGL) -I$(LVGL)/src -I$(FONTS)/include -I$(BOARD)
CFLAGS   := -O2 $(DEFS) $(INC)
CXXFLAGS := -O2 -std=c++17 $(DEFS) $(INC)

all: $(OUT)/listening.png

$(OUT)/listening.png: $(BUILD)/screenshots
	mkdir -p $(OUT)
	./$(BUILD)/screenshots $(OUT)

$(BUILD)/screenshots: $(C_OBJ) $(BUILD)/screenshots.o $(BUILD)/wave_renderer.o
	$(CXX) -o $@ $^ -lm -lz

# Version 1 for the archive (frozen copy of its drawing code, see archive_v1.cc).
archive: $(BUILD)/archive_v1
	mkdir -p $(BOARD)/archive
	./$(BUILD)/archive_v1 $(BOARD)/archive

$(BUILD)/archive_v1: $(C_OBJ) $(BUILD)/archive_v1.o
	$(CXX) -o $@ $^ -lm -lz

$(BUILD)/archive_v1.o: archive_v1.cc
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/%.o: $(ROOT)/%.c
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@

# Prints the voice report for synthetic voices (no LVGL needed).
report-test: $(BUILD)/voice_report_test
	./$(BUILD)/voice_report_test

$(BUILD)/voice_report_test: voice_report_test.cc synthetic_voice.h $(BOARD)/voice_report.h
	@mkdir -p $(BUILD)
	$(CXX) -O2 -std=c++17 -Wall -o $@ $< -lm

$(BUILD)/screenshots.o: screenshots.cc synthetic_voice.h $(BOARD)/wave_renderer.h
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/wave_renderer.o: $(BOARD)/wave_renderer.cc $(BOARD)/wave_renderer.h
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD)

.PHONY: all clean archive report-test
