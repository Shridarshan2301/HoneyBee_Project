#ifndef LOADCELL_H
#define LOADCELL_H

#include "config.h"

// Initialise HX711. Uses the RTC-RAM offset if offsetReady, else the SD offset,
// else performs a one-time tare and stores the offset to SD.
void LoadCell_Init(long& savedOffset, bool offsetReady);

// Reads the persisted tare offset from /LoadCell/offset.txt.
bool LoadCell_ReadOffsetFromSD(long* out);

float LoadCell_Read();

void LoadCell_Sleep();

#endif 