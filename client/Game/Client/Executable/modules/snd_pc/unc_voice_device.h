#pragma once
// Native PCM boundary. No game types; other ports implement these functions.
// 8 kHz mono PCM16, exactly 160 samples per 20 ms frame.
bool UNCVoiceDevice_Capture(bool enabled);
bool UNCVoiceDevice_Read(short *samples);
void UNCVoiceDevice_Play(int talker, const short *samples);
void UNCVoiceDevice_Close();
int UNCVoiceDevice_Count(bool output);
bool UNCVoiceDevice_Name(bool output, int index, char *out, int size);
void UNCVoiceDevice_Select(int input, int output);
void UNCVoiceDevice_Levels(float gain, float volume);
bool UNCVoiceDevice_Foreground();
bool UNCVoiceDevice_Capturing();
int UNCVoiceDevice_Peak();
unsigned int UNCVoiceDevice_Error();
unsigned int UNCVoiceDevice_OutputError();
void UNCVoiceDevice_StopTalker(int talker);
// Safe UI enumeration/initialization: these never open an audio device.
extern "C" void UNCVoice_InitSettings();
extern "C" int UNCVoice_DeviceCount(int output);
extern "C" int UNCVoice_DeviceName(int output, int index, char *out, int size);
extern "C" bool UNCVoice_LocalTalking();
