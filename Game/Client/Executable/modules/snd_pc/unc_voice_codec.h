#pragma once
void *UNCVoiceCodec_Create(int encode);
void UNCVoiceCodec_Destroy(void *codec);
int UNCVoiceCodec_Encode(void *codec, short *pcm, char *wire);
int UNCVoiceCodec_Decode(void *codec, char *wire, int size, short *pcm);

void UNCVoiceCodec_Lock();
void UNCVoiceCodec_Unlock();
