#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <functional>
#include <vector>

namespace ts
{
struct Analysis
{
    double bpm = 0, bpmConf = 0;
    int keyPc = 0;
    bool minor = true;
    double keyConf = 0;
};

// Tüm parçadan tempo + ton analizi (buf: stereo/mono, sr: örnekleme hızı)
Analysis analyse (const juce::AudioBuffer<float>& buf, double sr);

// Tempoyu değiştirmeden ton kaydırma (phase vocoder + resample). Çıkış uzunluğu = n
void pitchShift (const float* in, int n, double semitones, std::vector<float>& out);

// speed > 1 = hızlı/kısa, < 1 = yavaş/uzun (kaset gibi, ton da değişir)
void changeSpeed (const float* in, int n, double speed, std::vector<float>& out);

std::vector<float> peaks (const juce::AudioBuffer<float>& b, int bins);

extern const char* const noteNames[12];
juce::String keyName (int pc, bool minor);         // "G# min"
juce::String camelot (int pc, bool minor);         // "1A"
void relativeKey (int pc, bool minor, int& rpc, bool& rminor);
} // namespace ts
