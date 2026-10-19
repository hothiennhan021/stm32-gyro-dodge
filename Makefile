# Command-line build for Gyro Dodge (arm-none-eabi-gcc + GNU make).
#
# STM32CubeIDE users can keep using the IDE project. This Makefile builds the
# same sources without the IDE, with the HAL/CMSIS taken from STM32Cube_FW_F4
# (or the equivalent ST GitHub repositories):
#
#   make CUBE_F4=/path/to/STM32Cube_FW_F4_V1.28.3
#
# or, with the split GitHub repositories
#   https://github.com/STMicroelectronics/stm32f4xx-hal-driver
#   https://github.com/STMicroelectronics/cmsis-device-f4
#   https://github.com/STMicroelectronics/cmsis-core
#
#   make HAL_DIR=.../stm32f4xx-hal-driver \
#        CMSIS_DEV_DIR=.../cmsis-device-f4 \
#        CMSIS_CORE_DIR=.../cmsis-core/CMSIS/Core
#
# Targets: all (default) -> build/gyro_dodge.elf/.hex/.bin, size, clean.

TARGET   := gyro_dodge
BUILD    := build

CUBE_F4        ?= $(HOME)/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.3
HAL_DIR        ?= $(CUBE_F4)/Drivers/STM32F4xx_HAL_Driver
CMSIS_DEV_DIR  ?= $(CUBE_F4)/Drivers/CMSIS/Device/ST/STM32F4xx
CMSIS_CORE_DIR ?= $(CUBE_F4)/Drivers/CMSIS

PREFIX  ?= arm-none-eabi-
CC      := $(PREFIX)gcc
OBJCOPY := $(PREFIX)objcopy
SIZE    := $(PREFIX)size

MCU  := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
DEFS := -DUSE_HAL_DRIVER -DSTM32F429xx

INCS := -ICore/Inc \
        -I$(HAL_DIR)/Inc -I$(HAL_DIR)/Inc/Legacy \
        -I$(CMSIS_DEV_DIR)/Include -I$(CMSIS_CORE_DIR)/Include \
        -IDrivers/BSP/STM32F429I-Discovery \
        -IDrivers/BSP/Components/Common \
        -IDrivers/BSP/Components/ili9341 \
        -IUtilities/Fonts

OPT    ?= -O2
CFLAGS := $(MCU) $(DEFS) $(INCS) $(OPT) -g3 -std=gnu11 -Wall -Wextra \
          -ffunction-sections -fdata-sections -fstack-usage -MMD -MP
LDFLAGS := $(MCU) -TSTM32F429ZITX_FLASH.ld --specs=nano.specs --specs=nosys.specs \
           -Wl,--gc-sections -Wl,-Map=$(BUILD)/$(TARGET).map \
           -Wl,--print-memory-usage -u _printf_float \
           -Wl,--start-group -lc -lm -Wl,--end-group

HAL_MODULES := hal hal_cortex hal_rcc hal_rcc_ex hal_gpio hal_dma hal_dma_ex \
               hal_dma2d hal_ltdc hal_ltdc_ex hal_spi hal_i2c hal_i2c_ex \
               hal_uart hal_sdram ll_fmc hal_pwr hal_pwr_ex hal_flash \
               hal_flash_ex hal_exti

SRCS := $(wildcard Core/Src/*.c) \
        $(foreach m,$(HAL_MODULES),$(HAL_DIR)/Src/stm32f4xx_$(m).c) \
        Drivers/BSP/STM32F429I-Discovery/stm32f429i_discovery.c \
        Drivers/BSP/STM32F429I-Discovery/stm32f429i_discovery_lcd.c \
        Drivers/BSP/STM32F429I-Discovery/stm32f429i_discovery_sdram.c \
        Drivers/BSP/Components/ili9341/ili9341.c
ASMS := Core/Startup/startup_stm32f429zitx.s

OBJS := $(addprefix $(BUILD)/obj/,$(notdir $(SRCS:.c=.o) $(ASMS:.s=.o)))
vpath %.c $(sort $(dir $(SRCS)))
vpath %.s $(sort $(dir $(ASMS)))

.PHONY: all clean size
all: $(BUILD)/$(TARGET).elf $(BUILD)/$(TARGET).hex $(BUILD)/$(TARGET).bin size

$(BUILD)/obj/%.o: %.c | $(BUILD)/obj
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/obj/%.o: %.s | $(BUILD)/obj
	$(CC) $(MCU) -x assembler-with-cpp -c $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJS)
	$(CC) $(OBJS) $(LDFLAGS) -o $@

$(BUILD)/%.hex: $(BUILD)/%.elf
	$(OBJCOPY) -O ihex $< $@

$(BUILD)/%.bin: $(BUILD)/%.elf
	$(OBJCOPY) -O binary $< $@

size: $(BUILD)/$(TARGET).elf
	$(SIZE) $<

$(BUILD)/obj:
	mkdir -p $@

clean:
	rm -rf $(BUILD)

-include $(OBJS:.o=.d)
