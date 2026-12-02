# STM32 Gyro Dodge

A bare-metal survival dodging game for the STM32F429I-Discovery board. Tilt the board to dodge incoming fireballs using the onboard L3GD20 gyroscope, LTDC/SDRAM display, and UART1 for score logging.

## Hardware

- **MCU:** STM32F429ZIT6 (ARM Cortex-M4)
- **Board:** STM32F429I-Discovery
- **Display:** 2.4" TFT LCD (240x320, LTDC)
- **Sensor:** L3GD20 MEMS gyroscope
- **Memory:** 64 Mbit external SDRAM (framebuffer)
- **Serial:** UART1 (`PA9`/`PA10`, 115200 8N1) for score output

## Controls & Indicators

| Input / LED | Behavior |
| :--- | :--- |
| Tilt board | Move player along X/Y axes based on angular velocity |
| User button (blue) | Dash in the current direction (has cooldown); restart after Game Over |
| Green LED | On when dash is ready, off during cooldown |
| Red LED | On at Game Over |

## Build & Flash

### CLI (`arm-none-eabi-gcc`, `make`)

```sh
make CUBE_F4=/path/to/STM32Cube_FW_F4_V1.28.3
```

Or with ST's standalone HAL/CMSIS repositories:

```sh
make HAL_DIR=../stm32f4xx-hal-driver \
     CMSIS_DEV_DIR=../cmsis-device-f4 \
     CMSIS_CORE_DIR=../cmsis-core/CMSIS/Core
```

Outputs are written to `build/gyro_dodge.{elf,bin,hex}`. CI is configured in `.github/workflows/build.yml`.

### STM32CubeIDE

1. Import the project and point HAL/CMSIS include paths to `STM32Cube_FW_F4_V1.28.3` (*Project Properties -> C/C++ Build -> Settings -> Include paths*).
2. Build and flash via ST-Link (Mini-USB).
3. Open a serial terminal on the board's COM port (`115200 8N1`) to view scores, then press Reset to start.

## Technical Notes

- **BSP drivers:** LCD (`stm32f429i_discovery_lcd`), SDRAM drivers, and `Utilities/Fonts` are included in the repository.
- **Bounds-checked rendering:** Framebuffer writes validate `(x, y)` within `240x320` to prevent SDRAM corruption and HardFaults.
- **Border margin:** A 5 px safe margin around screen edges prevents projectile erasure from overlapping the player sprite.
- **UART logging:** `stdout` buffering is disabled (`setvbuf(stdout, NULL, _IONBF, 0)`) and UART1 is reset before init so `printf` flushes reliably.

## Author

Ho Thien Nhan (`23521073`) — Embedded System Design, University of Information Technology (UIT - VNU-HCM)
