#include "my_sd.h"
#include "config.h"
#include <SD.h>
#include <SPI.h>

bool init_sd_card() {
    Serial.println("[SD] Initializing SD card...");
    
    SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
    
    if (!SD.begin(SD_CS, SPI, 4000000)) {
        Serial.println("[ERROR] SD card initialization failed!");
        Serial.println("  - Check if SD card is inserted");
        Serial.println("  - Verify SD card is formatted as FAT32");
        Serial.println("  - Check wiring connections");
        return false;
    }
    
    uint64_t cardSize = SD.cardSize() / (1024 * 1024);
    Serial.printf("[SD] Card initialized successfully! Size: %llu MB\n", cardSize);
    
    return true;
}

void write_wav_header(File file, uint32_t data_size) {
    uint32_t file_size = data_size + 36;
    uint16_t num_channels = NUM_CHANNELS;
    uint32_t sample_rate = SAMPLE_RATE;
    uint32_t byte_rate = BYTE_RATE;
    uint16_t block_align = NUM_CHANNELS * (BITS_PER_SAMPLE / 8);
    uint16_t bits_per_sample = BITS_PER_SAMPLE;
    
    // RIFF header
    file.write((uint8_t*)"RIFF", 4);
    file.write((uint8_t*)&file_size, 4);
    file.write((uint8_t*)"WAVE", 4);
    
    // fmt chunk
    file.write((uint8_t*)"fmt ", 4);
    uint32_t fmt_size = 16;
    file.write((uint8_t*)&fmt_size, 4);
    uint16_t audio_format = 1;  // PCM
    file.write((uint8_t*)&audio_format, 2);
    file.write((uint8_t*)&num_channels, 2);
    file.write((uint8_t*)&sample_rate, 4);
    file.write((uint8_t*)&byte_rate, 4);
    file.write((uint8_t*)&block_align, 2);
    file.write((uint8_t*)&bits_per_sample, 2);
    
    // data chunk
    file.write((uint8_t*)"data", 4);
    file.write((uint8_t*)&data_size, 4);
}

void record_wav_file(const char* filename) {
    Serial.printf("\n[REC] Starting recording: %s\n", filename);
    
    File file = SD.open(filename, FILE_WRITE);
    if (!file) {
        Serial.println("[ERROR] Failed to open file for writing!");
        return;
    }
    
    uint32_t data_size = SAMPLE_RATE * RECORD_TIME * (BITS_PER_SAMPLE / 8);
    
    write_wav_header(file, data_size);
    
    uint32_t total_samples = SAMPLE_RATE * RECORD_TIME;
    uint32_t samples_recorded = 0;
    
    int16_t buffer[I2S_BUFFER_SAMPLES];
    
    Serial.println("[REC] Recording in progress...");
    unsigned long start_time = millis();
    
    // Record audio in chunks
    while (samples_recorded < total_samples) {
        size_t samples_to_read = min((size_t)(total_samples - samples_recorded), 
                                     (size_t)I2S_BUFFER_SAMPLES);
        
        read_i2s_data(buffer, samples_to_read);
        
        size_t bytes_written = file.write((uint8_t*)buffer, samples_to_read * sizeof(int16_t));
        
        if (bytes_written != samples_to_read * sizeof(int16_t)) {
            Serial.printf("[WARNING] Write mismatch: wrote %d bytes, expected %d\n", 
                         bytes_written, samples_to_read * sizeof(int16_t));
        }
        
        samples_recorded += samples_to_read;
        
        if (samples_recorded % SAMPLE_RATE == 0) {
            int seconds = samples_recorded / SAMPLE_RATE;
            int progress = (samples_recorded * 100) / total_samples;
            Serial.printf("  %d/%d seconds (%d%%)\n", seconds, RECORD_TIME, progress);
        }
    }
    
    file.close();
    
    unsigned long elapsed = millis() - start_time;
    Serial.printf("[DONE] Recording complete! Duration: %.2f seconds\n", elapsed / 1000.0);
    Serial.printf("[INFO] File: %s, Size: %d bytes\n", filename, data_size + 44);
}