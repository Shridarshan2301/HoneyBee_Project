#ifndef TRANSMISSION_H
#define TRANSMISSION_H

#include "config.h"
#include "sd_card.h"

// Sends sensor CSVs + WAV audio files as email attachments.
// WiFi must already be connected before calling this.
bool Send_All_Data_Email(int soc, float voltage);

// Sent at dusk before entering night sleep.
// Connects and disconnects WiFi internally.
bool Send_NightSleep_Email(int soc, float voltage);

// Sent when battery voltage drops to or below 3.600 V.
// Connects and disconnects WiFi internally.
// System enters permanent deep sleep immediately after.
bool Send_LowBattery_Email(int soc, float voltage);

// Sent on first boot after waking from night sleep.
// Connects and disconnects WiFi internally.
bool Send_WakeupEmail(int soc, float voltage);

#endif // TRANSMISSION_H