# Capacitive Micrometer (容栅千分尺)

A capacitive micrometer project based on MM32L0136 MCU with SLCD display.

## Directory Structure

```
├── Program/            # Firmware (Keil MDK / IAR)
├── PCB/
│   ├── Moving_Raster/  # Moving raster PCB (动栅)
│   └── Fixed_Raster/   # Fixed raster PCB (定栅)
└── README.md
```

## Hardware

- MCU: MM32L0136C7P (MindMotion)
- Display: Segment LCD (SLCD)
- Debug: MM32-LINK MINI (CMSIS-DAP)

## Build

- Keil MDK-ARM 5.23+
- IAR EWARM 8.22+
