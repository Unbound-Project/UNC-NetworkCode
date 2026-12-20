#pragma once
// A held stock +talk binding may cross lobby LUI, but never a binding-capture,
// console or chat press. Its release must always clear an already held button.
inline bool UNCVoice_ShouldDispatchTalk(bool bound, bool held, bool down, bool bindingCapture, unsigned int catchers) {
    return (!down && held) || (!bindingCapture && bound && (!down || !(catchers & 0x21u)));
}
inline bool UNCVoice_ShouldTestMicrophone(bool optionsVisible, bool enabled, bool focused, bool held) {
    return optionsVisible && enabled && focused && held;
}
inline bool UNCVoice_ShouldCaptureSession(bool enabled, bool registered, bool focused, bool held, bool openMic) {
    return enabled && registered && focused && (held || openMic);
}
template <class Button> inline void UNCVoice_ClearHeldTalk(Button &button) {
    button = Button{};
}

// Show recent audible capture even in an empty lobby; transmission is independent.
inline bool UNCVoice_ShouldShowLocalTalk(bool sessionCapture, bool focused, bool testing, unsigned int now, unsigned int lastActivity) {
    return sessionCapture && focused && !testing && lastActivity && now - lastActivity < 250;
}
