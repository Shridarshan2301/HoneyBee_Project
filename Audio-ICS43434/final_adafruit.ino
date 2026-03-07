#include "config.h"
#include "audio.h"
#include "my_sd.h"
#include "audio_utils.h"
int fileIndex = 0;

void setup() {

    Serial.begin(115200);
    delay(2000);

    Serial.println("\n--- Audio Recorder ---");

    if (!init_sd_card()) {
        Serial.println("SD failed");
        while (true);
    }

    init_i2s_mic();
}

void loop() {

    char filename[32];
    sprintf(filename, "/rec_%03d.wav", fileIndex++);

    Serial.print("Recording: ");
    Serial.println(filename);

    record_wav_file(filename);
}