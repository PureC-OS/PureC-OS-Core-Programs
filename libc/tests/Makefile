LIBC := ..
BUILD := build
CC := gcc
MPFR_LIBS := -lmpfr -lgmp

LIBM_SRCS := $(LIBC)/math.c $(LIBC)/libm.c $(LIBC)/fenv.c $(LIBC)/complex.c
LIBM_CFLAGS := -O2 -std=gnu11 -ffreestanding -fno-builtin -fno-stack-protector -fPIC -I$(LIBC)
TEST_CFLAGS := -O1 -std=gnu11 -Wall -Wextra -Wno-unused-parameter -fno-builtin -Iharness -Imath

LIBM_OBJS := $(patsubst $(LIBC)/%.c,$(BUILD)/libc/%.o,$(LIBM_SRCS))

.PHONY: all test math-edge math-ulp clean
all: $(BUILD)/math_edge $(BUILD)/math_ulp

test: math-edge math-ulp

math-edge: $(BUILD)/math_edge
	$(BUILD)/math_edge

math-ulp: $(BUILD)/math_ulp
	$(BUILD)/math_ulp

$(BUILD)/libc/%.o: $(LIBC)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(LIBM_CFLAGS) -c $< -o $@

$(BUILD)/libm-pc.o: $(LIBM_OBJS)
	ld -r -o $(BUILD)/libm-raw.o $^
	nm -g --defined-only $(BUILD)/libm-raw.o | awk '{print $$3" pc_"$$3}' > $(BUILD)/rename.syms
	objcopy --redefine-syms=$(BUILD)/rename.syms $(BUILD)/libm-raw.o $@

$(BUILD)/%.o: math/%.c math/funcs.h math/funcs.def harness/test.h
	@mkdir -p $(dir $@)
	$(CC) $(TEST_CFLAGS) -c $< -o $@

$(BUILD)/math_edge: $(BUILD)/edge.o $(BUILD)/funcs.o $(BUILD)/libm-pc.o
	$(CC) -o $@ $^ $(MPFR_LIBS) -lm

$(BUILD)/math_ulp: $(BUILD)/ulp.o $(BUILD)/funcs.o $(BUILD)/libm-pc.o
	$(CC) -o $@ $^ $(MPFR_LIBS) -lm

clean:
	rm -rf $(BUILD)
