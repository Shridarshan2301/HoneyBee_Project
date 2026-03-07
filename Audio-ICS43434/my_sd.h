#ifndef MY_SD_H
#define MY_SD_H

#include <Arduino.h>
#include <FS.h>
#include <SD.h>

bool init_sd_card();

void write_wav_header(File file, uint32_t data_size);

void record_wav_file(const char* filename);

extern void read_i2s_data(int16_t *buffer, size_t num_samples);

#endif