CROSS_COMPILE ?= arm-none-eabi-
CC = $(CROSS_COMPILE)gcc
OBJCOPY = $(CROSS_COMPILE)objcopy
SIZE = $(CROSS_COMPILE)size

ARCH = -mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16
DEFINES = -DCPU_S32K144HFT0VLLT -DCPU_S32K144 -DTURN_ON_CPU0 -DSTART_FROM_FLASH
INCLUDES = include \
    Generated_Code \
    Sources \
    SDK/platform/drivers/src/clock/S32K1xx \
    SDK/platform/devices \
    SDK/platform/devices/common \
    SDK/platform/devices/S32K144/include \
    SDK/platform/devices/S32K144/startup \
    SDK/platform/drivers/inc \
    SDK/rtos/osif \
    SDK/platform/pal/inc
CPPFLAGS += $(DEFINES) $(addprefix -I,$(INCLUDES))
CFLAGS += $(ARCH) -std=c99 -O1 -g -Wall -Wextra -ffunction-sections -fdata-sections -fno-common
ASFLAGS += $(ARCH) -g
LDFLAGS += $(ARCH) -specs=nano.specs -specs=nosys.specs -Wl,--gc-sections -n

SDK_SOURCES = SDK/platform/devices/S32K144/startup/system_S32K144.c \
    SDK/platform/devices/startup.c \
    SDK/platform/drivers/src/clock/S32K1xx/clock_S32K1xx.c \
    SDK/platform/drivers/src/edma/edma_driver.c \
    SDK/platform/drivers/src/edma/edma_hw_access.c \
    SDK/platform/drivers/src/edma/edma_irq.c \
    SDK/platform/drivers/src/flash/flash_driver.c \
    SDK/platform/drivers/src/flexcan/flexcan_driver.c \
    SDK/platform/drivers/src/flexcan/flexcan_hw_access.c \
    SDK/platform/drivers/src/flexcan/flexcan_irq.c \
    SDK/platform/drivers/src/interrupt/interrupt_manager.c \
    SDK/platform/drivers/src/lpspi/lpspi_hw_access.c \
    SDK/platform/drivers/src/lpspi/lpspi_irq.c \
    SDK/platform/drivers/src/lpspi/lpspi_master_driver.c \
    SDK/platform/drivers/src/lpspi/lpspi_shared_function.c \
    SDK/platform/drivers/src/lpspi/lpspi_slave_driver.c \
    SDK/platform/drivers/src/lpuart/lpuart_driver.c \
    SDK/platform/drivers/src/lpuart/lpuart_hw_access.c \
    SDK/platform/drivers/src/lpuart/lpuart_irq.c \
    SDK/platform/drivers/src/pins/pins_driver.c \
    SDK/platform/drivers/src/pins/pins_port_hw_access.c \
    SDK/platform/pal/src/can/can_pal.c \
    SDK/platform/pal/src/spi/spi_pal.c \
    SDK/rtos/osif/osif_baremetal.c
C_SOURCES = $(wildcard Generated_Code/*.c Sources/*.c) $(SDK_SOURCES)
ASM_SOURCES = Project_Settings/Startup_Code/startup_S32K144.S
OBJECTS = $(addprefix out/obj/,$(C_SOURCES:.c=.o) $(ASM_SOURCES:.S=.o))
IMAGES = out/ECU_APP_A out/ECU_APP_B

.PHONY: all
all: $(addsuffix .elf,$(IMAGES)) $(addsuffix .bin,$(IMAGES))

out/obj/%.o: %.c Makefile
	@mkdir -p "$(@D)"
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c "$<" -o "$@"

out/obj/%.o: %.S Makefile
	@mkdir -p "$(@D)"
	$(CC) $(CPPFLAGS) $(ASFLAGS) -MMD -MP -c "$<" -o "$@"

out/ECU_APP_A.elf: Project_Settings/Linker_Files/S32K144_64_flash.ld
out/ECU_APP_B.elf: Project_Settings/Linker_Files/S32K144_64_flash_slotB.ld

$(addsuffix .elf,$(IMAGES)): $(OBJECTS) Makefile
	$(CC) $(LDFLAGS) -T "$(filter %.ld,$^)" -Wl,-Map,"$(@:.elf=.map)" $(OBJECTS) -o "$@"
	$(SIZE) "$@"

out/%.bin: out/%.elf
	$(OBJCOPY) -O binary "$<" "$@"

-include $(OBJECTS:.o=.d)
