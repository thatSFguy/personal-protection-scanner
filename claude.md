# Personal Protection Scanner

A security device built on the ESP32 Cheap Yellow Display (CYD) that continuously scans for WiFi and Bluetooth devices, logs their locations via GPS, and detects potential following threats.

## Features

### Core Functionality
- **Continuous Scanning**: Monitors WiFi access points and Bluetooth Low Energy (BLE) devices
- **GPS Integration**: Records device locations when GPS signal is available
- **SD Card Logging**: Saves all detected devices with timestamps, signal strength, and coordinates to CSV format
- **Following Detection**: Alerts when a device appears to be tracking the user (based on movement patterns)

### Security Features
- **Device Whitelist**: Mark personal devices to exclude from monitoring
- **Flagged Alerts**: Immediate alerts for devices matching specific MAC addresses or name prefixes
- **Real-time Alerts**: Visual alerts on screen for flagged devices or following detection

### User Interface
- **Touchscreen Controls**: Navigate between scan, whitelist, and flag management screens
- **Live Display**: Shows current GPS status, device count, and scan results
- **Configuration**: Touch to add/remove devices from whitelist or toggle flagged prefixes

## Hardware Requirements

- **ESP32 Cheap Yellow Display (2.8" ILI9341)**: Main board with touchscreen
- **GPS Module**: Connected to UART2 (pins 16/17) for location data
- **SD Card**: For data logging (CS pin 13)
- **Power Supply**: USB or battery compatible with ESP32

## Software Setup

### PlatformIO Configuration
- Board: `esp32doit-devkit-v1`
- Framework: Arduino
- Libraries:
  - TFT_eSPI (display and touch)
  - TinyGPS++ (GPS parsing)
  - SD (file logging)
  - NimBLE-Arduino (BLE scanning)

### Pin Configuration
- TFT: CS=15, DC=2, RST=4, BL=15, MOSI=23, MISO=19, SCLK=18
- Touch: CS=5
- GPS: RX=16, TX=17
- SD: CS=13

## Usage

1. **Power On**: Device initializes and loads saved whitelist/flagged lists
2. **Scan Mode**: Continuously scans and displays results
3. **Configure**: Use touchscreen to manage whitelist and flagged devices
4. **Alerts**: Screen flashes for immediate threats
5. **Logging**: All data saved to `/devices.log` on SD card

## Data Format

Log file format: `MAC,Name,RSSI,Latitude,Longitude,Timestamp`

Example:
```
AA:BB:CC:DD:EE:FF,MyPhone,-45,37.7749,-122.4194,1640995200
```

## Development Notes

- GPS coordinates default to 0.0 when no signal available
- Touch coordinates may need calibration for accurate button detection
- BLE scanning uses active mode for better detection
- Memory usage optimized by limiting device history to 10 entries per device

## Future Enhancements

- Battery monitoring
- External antenna support
- Advanced following algorithms
- Cloud sync capabilities
- Encrypted logging

## License

This project is for educational and personal security purposes. Ensure compliance with local laws regarding device monitoring.

## SAMPLE 

- This is working code on the 2.8" CYD:  https://github.com/Fr4nkFletcher/ESP32-Marauder-Cheap-Yellow-Display
- Geo Grid Methods:  
- Chasing Your Tail: https://github.com/ArgeliusLabs/Chasing-Your-Tail-NG
- 