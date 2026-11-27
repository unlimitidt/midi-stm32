name: Compile STM32 MIDI Firmware

on:
  push:
    branches: [ main, master ]
  workflow_dispatch:

jobs:
  build:
    runs-on: ubuntu-latest

    steps:
      - name: Checkout Repository
        uses: actions/checkout@v4

      - name: Install Arduino CLI
        uses: arduino/setup-arduino-cli@v2

      - name: Setup Arduino STM32 Core (Roger Clark)
        run: |
          arduino-cli config init --overwrite
          arduino-cli config set directories.user $HOME/Arduino
          mkdir -p $HOME/Arduino/hardware
          git clone --depth 1 https://github.com $HOME/Arduino/hardware/Arduino_STM32
          arduino-cli core update-index
          arduino-cli core install arduino:sam

      - name: Compile Sketch to .BIN
        run: |
          arduino-cli compile \
            --fqbn Arduino_STM32:STM32F1:genericSTM32F103C:device_variant=STM32F103C8,upload_method=serialMethod,cpu_speed=speed_72mhz,opt=osstd \
            --output-dir ./build \
            ./midi_controller

      - name: Upload Firmware (.BIN)
        uses: actions/upload-artifact@v4
        with:
          name: STM32-MIDI-Firmware-BIN
          path: ./build/*.bin
