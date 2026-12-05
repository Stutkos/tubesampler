#include "../Source/Engine.h"
#include <iostream>
using namespace juce;

static ts::Buffer synth (double bpm, int rootMidi, double dur)
{
    const double sr = 44100; const int n = (int) (sr * dur);
    ts::Buffer b (2, n); b.clear();
    const double beat = 60.0 / bpm;
    auto f = [] (int m) { return 440.0 * std::pow (2.0, (m - 69) / 12.0); };
    for (double t = 0; t < dur; t += beat)
    {
        const int s = (int) (t * sr);
        for (int i = 0; i < (int) (0.15 * sr) && s + i < n; ++i)
        {
            const double tt = i / sr;
            const float v = 0.8f * (float) (std::sin (2 * MathConstants<double>::pi * (60 + 80 * std::exp (-tt * 30)) * tt) * std::exp (-tt * 20));
            b.addSample (0, s + i, v); b.addSample (1, s + i, v);
        }
    }
    const int prog[4][3] = { { 0, 3, 7 }, { -4, 0, 3 }, { -2, 2, 5 }, { -5, -2, 2 } }; // i VI VII v (minor)
    for (int k = 0; k < (int) (dur / (beat * 4)); ++k)
        for (int m : prog[k % 4])
            for (int i = (int) (k * beat * 4 * sr); i < (int) ((k + 1) * beat * 4 * sr) && i < n; ++i)
            {
                const float v = 0.1f * (float) std::sin (2 * MathConstants<double>::pi * f (rootMidi + m) * i / sr);
                b.addSample (0, i, v); b.addSample (1, i, v);
            }
    b.applyGain (0.5f);
    return b;
}

static void waitIdle (ts::Engine& e, double maxSec = 60)
{
    const auto t0 = Time::getMillisecondCounterHiRes();
    Thread::sleep (100);
    while (e.snapshot().busy && Time::getMillisecondCounterHiRes() - t0 < maxSec * 1000) Thread::sleep (50);
}

int main()
{
    // analiz doğruluğu
    struct C { double bpm; int root; } cases[] = { { 140, 56 }, { 157, 56 }, { 92, 57 }, { 128, 60 }, { 75, 62 } };
    for (auto c : cases)
    {
        auto b = synth (c.bpm, c.root, 40);
        const auto t0 = Time::getMillisecondCounterHiRes();
        auto a = ts::analyse (b, 44100);
        std::cout << "true " << c.bpm << " " << ts::keyName (c.root % 12, true) << "  ->  " << a.bpm << " "
                  << ts::keyName (a.keyPc, a.minor) << " (" << ts::camelot (a.keyPc, a.minor) << ") conf "
                  << a.bpmConf << "/" << a.keyConf << "  " << (int) (Time::getMillisecondCounterHiRes() - t0) << "ms\n";
    }
    // pitch shift: +2 st -> key +2, uzunluk aynı
    {
        auto b = synth (140, 56, 30);
        std::vector<float> o;
        const auto t0 = Time::getMillisecondCounterHiRes();
        ts::Buffer p (2, b.getNumSamples());
        for (int c = 0; c < 2; ++c) { ts::pitchShift (b.getReadPointer (c), b.getNumSamples(), 2, o); p.copyFrom (c, 0, o.data(), (int) o.size()); }
        auto a = ts::analyse (p, 44100);
        std::cout << "pitch +2: " << a.bpm << " " << ts::keyName (a.keyPc, a.minor) << " len " << p.getNumSamples()
                  << "/" << b.getNumSamples() << " mag " << p.getMagnitude (0, p.getNumSamples()) << " vs " << b.getMagnitude (0, b.getNumSamples())
                  << " " << (int) (Time::getMillisecondCounterHiRes() - t0) << "ms\n";
    }
    // motor: yerel dosyayı "link" gibi indir
    File src ("/tmp/ts_test/beat.wav");
    src.getParentDirectory().createDirectory();
    {
        auto b = synth (157, 56, 25);
        WavAudioFormat wav;
        std::unique_ptr<OutputStream> os = std::make_unique<FileOutputStream> (src);
        src.deleteFile(); os = std::make_unique<FileOutputStream> (src);
        auto w = wav.createWriterFor (os, AudioFormatWriterOptions().withSampleRate (44100).withNumChannels (2).withBitsPerSample (24));
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }
    ts::Engine e;
    e.setLibraryFolder (File ("/tmp/ts_test/lib"));
    for (auto fmt : { "mp3", "wav", "wav" })
    {
        e.setFormat (fmt);
        e.startDownload ("file://" + src.getFullPathName());
        waitIdle (e);
        auto s = e.snapshot();
        std::cout << "[" << fmt << "] status: " << s.status << " | " << s.title << " " << s.bpm << " " << ts::keyName (s.keyPc, s.minor) << " " << s.durationSec << "s\n";
    }
    std::cout << "drag default: " << e.prepareDragFile() << "\n";
    e.trim (0.1f, 0.6f); e.setPitch (3); e.setSpeed (0.5); e.normalize(); e.fadeIn();
    std::cout << "drag edited: " << e.prepareDragFile() << "\n";
    auto s = e.snapshot();
    std::cout << "edited snapshot: " << s.bpm << " " << ts::keyName (s.keyPc, s.minor) << " " << s.durationSec << "s edited=" << s.edited << "\n";
    e.undo(); e.undo(); Thread::sleep (2000);
    s = e.snapshot();
    std::cout << "after undo: " << s.durationSec << "s " << s.status << "\n";
    // çalma
    e.prepare (48000); e.togglePlay();
    AudioBuffer<float> out (2, 512); out.clear();
    for (int i = 0; i < 100; ++i) e.process (out);
    std::cout << "play frac " << e.playFrac.load() << " outmag " << out.getMagnitude (0, 512) << "\n";
    std::cout << "history: " << e.libraryEntries().size() << "\n";
    std::cout << File ("/tmp/ts_test/lib/index.json").loadFileAsString().substring (0, 400) << "\n";
    return 0;
}
