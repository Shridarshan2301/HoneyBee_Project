#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>
#include <driver/i2s_std.h>

#define I2S_BCLK    4   //A0
#define I2S_WS      5   //A1
#define I2S_DIN     6   //A2

// SD CARD PINS (Hardware SPI)
#define SD_CS       7   //D5
#define SD_MOSI     15  // Master Out Slave In
#define SD_MISO     16  // Master In Slave Out
#define SD_SCK      17  // Serial Clock

// AUDIO PARAMETERS
#define SAMPLE_RATE         16000   
#define NUM_CHANNELS        1       
#define BITS_PER_SAMPLE     16      
#define BYTES_PER_SAMPLE    2      

// RECORDING PARAMETERS
#define RECORD_TIME         5       
#define RECORD_DURATION_SEC 10       
#define RECORD_INTERVAL_SEC 10      

#define BYTE_RATE           (SAMPLE_RATE * NUM_CHANNELS * (BITS_PER_SAMPLE / 8))
#define WAV_DATA_SIZE       (RECORD_TIME * SAMPLE_RATE * (BITS_PER_SAMPLE / 8))
#define WAV_FILE_SIZE       (WAV_DATA_SIZE + 44) 

#define BIT_SHIFT_AMOUNT    6     

#define I2S_BUFFER_SAMPLES  1024   

#endif