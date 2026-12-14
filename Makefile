# The standalone kernel example needs only a C++17 compiler on x86-64.
# The estimator target mirrors the release feature switches without private PGO data.
CXX ?= g++
BUILD := build
SRC := src/o27
UNITS := main fast_model pango_graph periodic_core_oracle sha256 supervised_residual traditional_minplus traditional_profile c100_threshold_event c100_crossing_transfer c100_crossing_duality
OBJECTS := $(addprefix $(BUILD)/,$(addsuffix .o,$(UNITS)))
O27FLAGS := -std=c++17 -O3 -march=x86-64-v3 -mtune=cascadelake -I$(SRC) @config/o27.flags
.PHONY: all demo test estimator verify
all: demo
demo: $(BUILD)/kernel-demo
test: demo
	$(BUILD)/kernel-demo --self-test
	C100_BAND_PATH=sse2 $(BUILD)/kernel-demo --self-test
	C100_BAND_ALGO=bucket $(BUILD)/kernel-demo --self-test
verify:
	sha256sum --quiet -c config/source.sha256
estimator: $(BUILD)/estimate
$(BUILD):
	mkdir -p $@
$(BUILD)/kernel-demo: examples/kernel_demo.cpp $(SRC)/c100_band.hpp | $(BUILD)
	$(CXX) -std=c++17 -O2 -I$(SRC) $< -o $@
$(BUILD)/%.o: $(SRC)/%.cpp config/o27.flags Makefile | $(BUILD)
	$(CXX) $(O27FLAGS) -MMD -MP -c $< -o $@
$(BUILD)/estimate: $(OBJECTS)
	$(CXX) $^ -o $@
-include $(OBJECTS:.o=.d)
