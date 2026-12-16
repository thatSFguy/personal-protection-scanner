// CYD ESP32-2432S028R User Setup for TFT_eSPI (Marauder fork with SOFTSPI touch)

#define USER_SETUP_ID 303

#define ILI9341_2_DRIVER

#define TFT_BL           21
#define TFT_BACKLIGHT_ON HIGH

#define TFT_MOSI  13
#define TFT_MISO  12
#define TFT_SCLK  14
#define TFT_CS    15
#define TFT_DC     2
#define TFT_RST   -1

// Software SPI touch on separate bus
#define SOFTSPI
#define TOUCH_CS   33
#define TOUCH_MOSI 32
#define TOUCH_MISO 39
#define TOUCH_CLK  25

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT6
#define LOAD_FONT7
#define LOAD_FONT8
#define LOAD_GFXFF
#define SMOOTH_FONT

#define SPI_FREQUENCY       40000000
#define SPI_READ_FREQUENCY   1600000
#define SPI_TOUCH_FREQUENCY  2500000

// Use HSPI for display, leaving VSPI free for SD card
#define USE_HSPI_PORT

// #define SUPPORT_TRANSACTIONS
