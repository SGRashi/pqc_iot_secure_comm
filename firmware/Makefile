# directory containing this Makefile (also holds user_settings.h)
DEMO_SRC_DIR := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))

BUILD_DIR?=../build/

include $(BUILD_DIR)/software/include/generated/variables.mak
include $(SOC_DIRECTORY)/software/common.mak
CFLAGS += -I$(LIBLITEETH_DIRECTORY)/..

# ---- wolfSSL / wolfCrypt, compiled for RISC-V together with the demo ----
WOLF_DIR = /home/saanvi/pqc_workspace/wolfssl
WOLF_SRC = $(WOLF_DIR)/wolfcrypt/src

WOLF_OBJS = wc_mlkem.o wc_mlkem_poly.o sha3.o sha256.o aes.o random.o \
            hash.o memory.o wc_port.o error.o logging.o misc.o coding.o wolfmath.o

CFLAGS += -DWOLFSSL_USER_SETTINGS \
          -I. -I$(DEMO_SRC_DIR) -I$(WOLF_DIR) \
          -isystem $(shell $(CC) -print-file-name=include) \
          -ffunction-sections -fdata-sections -Wno-error

OBJECTS = donut.o helloc.o pqc_client.o crt0.o main.o wolf_stubs.o $(WOLF_OBJS)
ifdef WITH_CXX
	OBJECTS += hellocpp.o
	CFLAGS += -DWITH_CXX
endif

COMMA = ,
REGULAR_LIBS = $(filter-out $(ALWAYS_LINK_LIBS),$(LIBS))
ALWAYS_LINK_LIBFLAGS = $(if $(ALWAYS_LINK_LIBS),-Wl$(COMMA)--whole-archive $(ALWAYS_LINK_LIBS) -Wl$(COMMA)--no-whole-archive)

all: demo.bin

%.bin: %.elf
	$(OBJCOPY) -O binary $< $@
ifneq ($(OS),Windows_NT)
	chmod -x $@
endif

demo.elf: $(OBJECTS)
	$(CC) $(LDFLAGS) -T linker.ld -N -o $@ \
		$(OBJECTS) \
		$(PACKAGES:%=-L$(BUILD_DIR)/software/%) \
		-Wl,--start-group \
		$(REGULAR_LIBS:lib%=-l%) \
		$(ALWAYS_LINK_LIBFLAGS) \
		-Wl,--end-group \
		-Wl,--gc-sections \
		-Wl,-Map,$@.map

# wolfCrypt sources live outside this directory
$(WOLF_OBJS): %.o: $(WOLF_SRC)/%.c
	$(compile)

crt0.o: $(CPU_DIRECTORY)/crt0.S
	$(assemble)

%.o: %.c
	$(compile)
