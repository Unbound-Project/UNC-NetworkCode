// Windows device backend; game/network/codec code stays in unc_voice_client.cpp.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <cstring>
#include "unc_voice_device.h"

namespace {
constexpr int Frames = 8, Samples = 160, Talkers = 18;
struct Buffer { WAVEHDR header{}; short pcm[Samples]{}; };
HWAVEIN input;
Buffer capture[Frames];
int readIndex;
int inputDevice = -1, outputDevice = -1, peak;
float inputGain = 1.0f, outputVolume = 1.0f;
MMRESULT captureError, playbackError;
struct Output { HWAVEOUT handle{}; Buffer buffers[Frames]; int next{}; };
Output outputs[Talkers];
WAVEFORMATEX format() {
    WAVEFORMATEX f{};
    f.wFormatTag = WAVE_FORMAT_PCM; f.nChannels = 1; f.nSamplesPerSec = 8000;
    f.wBitsPerSample = 16; f.nBlockAlign = 2; f.nAvgBytesPerSec = 16000;
    return f;
}
void stopCapture() {
    peak = 0;
    if (!input) return;
    waveInReset(input);
    for (auto &b : capture) {
        if (b.header.dwFlags & WHDR_PREPARED) waveInUnprepareHeader(input, &b.header, sizeof(WAVEHDR));
        b = Buffer{};
    }
    waveInClose(input); input = nullptr; readIndex = 0;
}
void stopPlayback() {
    for (auto &out : outputs) {
        if (out.handle) {
            waveOutReset(out.handle);
            for (auto &b : out.buffers)
                if (b.header.dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(out.handle, &b.header, sizeof(WAVEHDR));
            waveOutClose(out.handle);
        }
        out = Output{};
    }
}
}

bool UNCVoiceDevice_Foreground() {
    DWORD foregroundPid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &foregroundPid);
    return foregroundPid == GetCurrentProcessId();
}
bool UNCVoiceDevice_Capture(bool enabled) {
    enabled = enabled && UNCVoiceDevice_Foreground();
    if (!enabled) { stopCapture(); return true; }
    if (input) return true;
    if (inputDevice < -1 || inputDevice >= UNCVoiceDevice_Count(false)) {
        captureError = MMSYSERR_BADDEVICEID;
        return false;
    }
    auto f = format();
    captureError = waveInOpen(&input, inputDevice < 0 ? WAVE_MAPPER : (UINT)inputDevice, &f, 0, 0, CALLBACK_NULL);
    if (captureError != MMSYSERR_NOERROR) {
        input = nullptr; return false;
    }
    for (auto &b : capture) {
        b.header.lpData = reinterpret_cast<char *>(b.pcm);
        b.header.dwBufferLength = sizeof(b.pcm);
        captureError = waveInPrepareHeader(input, &b.header, sizeof(WAVEHDR));
        if (captureError == MMSYSERR_NOERROR) captureError = waveInAddBuffer(input, &b.header, sizeof(WAVEHDR));
        if (captureError != MMSYSERR_NOERROR) {
            stopCapture(); return false;
        }
    }
    captureError = waveInStart(input);
    if (captureError != MMSYSERR_NOERROR) { stopCapture(); return false; }
    return true;
}

bool UNCVoiceDevice_Read(short *samples) {
    if (!input) return false;
    auto &b = capture[readIndex];
    if (!(b.header.dwFlags & WHDR_DONE)) return false;
    bool complete = b.header.dwBytesRecorded == sizeof(b.pcm);
    if (complete) {
        int maximum = 0;
        for (int i = 0; i < Samples; ++i) {
            int value = (int)(b.pcm[i] * inputGain);
            if (value > 32767) value = 32767;
            if (value < -32768) value = -32768;
            samples[i] = (short)value;
            int magnitude = value < 0 ? -value : value;
            if (magnitude > maximum) maximum = magnitude;
        }
        peak = maximum * 100 / 32768;
    }
    b.header.dwBytesRecorded = 0;
    captureError = waveInAddBuffer(input, &b.header, sizeof(WAVEHDR));
    if (captureError != MMSYSERR_NOERROR) {
        stopCapture(); return false;
    }
    readIndex = (readIndex + 1) % Frames;
    return complete;
}

void UNCVoiceDevice_Play(int talker, const short *samples) {
    if (talker < 0 || talker >= Talkers) return;
    auto &out = outputs[talker];
    if (!out.handle) {
        if (outputDevice < -1 || outputDevice >= UNCVoiceDevice_Count(true)) { playbackError = MMSYSERR_BADDEVICEID; return; }
        auto f = format();
        playbackError = waveOutOpen(&out.handle, outputDevice < 0 ? WAVE_MAPPER : (UINT)outputDevice, &f, 0, 0, CALLBACK_NULL);
        if (playbackError != MMSYSERR_NOERROR) {
            out.handle = nullptr; return;
        }
    }
    auto &b = out.buffers[out.next];
    if ((b.header.dwFlags & WHDR_PREPARED) && !(b.header.dwFlags & WHDR_DONE)) return;
    if (b.header.dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(out.handle, &b.header, sizeof(WAVEHDR));
    b.header = WAVEHDR{};
    // Per-stream PCM volume; never change a Windows device/mixer volume.
    for (int i = 0; i < Samples; ++i) b.pcm[i] = (short)(samples[i] * outputVolume);
    b.header.lpData = reinterpret_cast<char *>(b.pcm); b.header.dwBufferLength = sizeof(b.pcm);
    playbackError = waveOutPrepareHeader(out.handle, &b.header, sizeof(WAVEHDR));
    if (playbackError == MMSYSERR_NOERROR) playbackError = waveOutWrite(out.handle, &b.header, sizeof(WAVEHDR));
    if (playbackError == MMSYSERR_NOERROR) out.next = (out.next + 1) % Frames;
}

void UNCVoiceDevice_Close() {
    stopCapture();
    stopPlayback();
    captureError = playbackError = 0;
}
int UNCVoiceDevice_Count(bool output) { return (int)(output ? waveOutGetNumDevs() : waveInGetNumDevs()); }
bool UNCVoiceDevice_Name(bool output, int index, char *out, int size) {
    if (!out || size < 1) return false;
    out[0] = 0;
    if (index == -1) {
        const char *name = output ? "System default speakers" : "System default microphone";
        int i = 0; for (; name[i] && i + 1 < size; ++i) out[i] = name[i]; out[i] = 0;
        return true;
    }
    if (index < 0 || index >= UNCVoiceDevice_Count(output)) return false;
    WCHAR name[MAXPNAMELEN] = {};
    if (output) {
        WAVEOUTCAPSW caps{};
        if (waveOutGetDevCapsW(index, &caps, sizeof(caps)) != MMSYSERR_NOERROR) return false;
        std::memcpy(name, caps.szPname, sizeof(name));
    } else {
        WAVEINCAPSW caps{};
        if (waveInGetDevCapsW(index, &caps, sizeof(caps)) != MMSYSERR_NOERROR) return false;
        std::memcpy(name, caps.szPname, sizeof(name));
    }
    name[MAXPNAMELEN - 1] = 0;
    return WideCharToMultiByte(CP_UTF8, 0, name, -1, out, size, nullptr, nullptr) > 0;
}
void UNCVoiceDevice_Select(int inputId, int outputId) {
    // An unplugged explicitly selected device fails closed. Do not silently
    // switch to a different microphone or speaker device.
    if (inputDevice != inputId) { stopCapture(); inputDevice = inputId; captureError = 0; }
    if (outputDevice != outputId) { stopPlayback(); outputDevice = outputId; playbackError = 0; }
}
void UNCVoiceDevice_Levels(float gain, float volume) {
    inputGain = gain >= 0.0f && gain <= 2.0f ? gain : 1.0f;
    outputVolume = volume >= 0.0f && volume <= 1.0f ? volume : 1.0f;
}
bool UNCVoiceDevice_Capturing() { return input != nullptr; }
int UNCVoiceDevice_Peak() { return peak; }
unsigned int UNCVoiceDevice_Error() { return captureError; }
unsigned int UNCVoiceDevice_OutputError() { return playbackError; }
void UNCVoiceDevice_StopTalker(int talker) {
    if (talker < 0 || talker >= Talkers) return;
    auto &out = outputs[talker];
    if (out.handle) {
        waveOutReset(out.handle);
        for (auto &b : out.buffers)
            if (b.header.dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(out.handle, &b.header, sizeof(WAVEHDR));
        waveOutClose(out.handle);
    }
    out = Output{};
}
