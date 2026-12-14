#pragma once
// The PC's sound (ui::AudioOut): one SDL3 playback stream fed by a small mixer, 48 kHz stereo float. Effects are
// the phone's res/raw WAVs, kept as 16-bit samples; the music's OGG is decoded a few thousand frames at a time
// as it plays (stb_vorbis), so a track costs a few kilobytes, not tens of megabytes.
#include "ui/Sound.h"

#include <string>

namespace pcaudio {

// rawDir: the phone's res/raw. False (and silence) without an audio device.
bool start(const std::string& rawDir);
void stop();
ui::AudioOut* out();   // null before start or when there's no device

}  // namespace pcaudio
