#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <atomic>
#include <memory>
#include <vector>
#include "Dsp.h"

namespace ts
{
using Buffer = juce::AudioBuffer<float>;
using BufferPtr = std::shared_ptr<const Buffer>;

constexpr double kWorkRate = 44100.0;

struct FormatInfo { const char* id; const char* ext; const char* label; };
const FormatInfo& formatInfo (const juce::String& id);

// ───────── kütüphane (Python sürümüyle aynı index.json) ─────────
class Library
{
public:
    explicit Library (const juce::File& root);
    juce::File root, edits, index;
    juce::var get (const juce::String& key);                 // dosyası olmayan formatları süzer
    void put (const juce::String& key, const juce::var& entry);
    juce::Array<juce::var> entries();
private:
    juce::var data;
    juce::CriticalSection lock;
    void save();
};

// ───────── ana motor: processor sahip, editor her 30 ms okur ─────────
class Engine
{
public:
    Engine();
    ~Engine();

    // --- arayüzden çağrılanlar (message thread) ---
    void startDownload (const juce::String& url);
    void loadEntry (const juce::String& key);
    void setFormat (const juce::String& id);
    juce::String getFormat() const;
    void setLibraryFolder (const juce::File& f);
    juce::File getLibraryFolder() const;
    juce::Array<juce::var> libraryEntries();
    void updateTools (bool redownload);
    void message (const juce::String& s, bool err = false) { setStatus (s, -1.0f, err); }

    void trim (float a, float b);
    void reverse();
    void fadeIn();
    void fadeOut();
    void normalize();
    void undo();
    void setPitch (int semis);
    void setSpeed (double speed);
    void setGain (float gain);

    juce::String prepareDragFile();          // bloklar; FL'e sürüklenecek dosya
    bool exportTo (const juce::File& f, juce::String& err);

    struct Snapshot
    {
        juce::String status;
        bool error = false, busy = false, loaded = false, edited = false;
        float progress = 0;
        juce::String title, url, formatLabel;
        int semis = 0;
        double speed = 1, durationSec = 0;
        float gain = 1;
        double bpm = 0, bpmConf = 0, keyConf = 0;
        int keyPc = 0;
        bool minor = true;
        int peaksSerial = 0;
    };
    Snapshot snapshot();
    std::vector<float> getPeaks();

    // --- çalma (audio thread) ---
    void prepare (double hostRate);
    void process (juce::AudioBuffer<float>& out);
    void seek (float frac);
    void togglePlay();

    std::atomic<bool> playing { false }, looping { false };
    std::atomic<float> selA { -1.0f }, selB { -1.0f };
    std::atomic<float> playFrac { 0.0f };
    std::atomic<double> hostBpm { 0.0 };

private:
    struct Edit { BufferPtr base; bool edited; };

    void setStatus (const juce::String& s, float prog = -1.0f, bool err = false);
    bool ensureTools();
    bool fetchFile (const juce::String& url, const juce::File& dest, const juce::String& label);
    juce::File tool (const char* name) const;
    juce::StringArray ytBaseArgs() const;
    struct ProcResult { int code = -1; juce::String lastError; juce::StringArray lines; };
    ProcResult runProc (const juce::StringArray& args, std::function<void (const juce::String&)> onLine = {});
    bool ffmpegConvert (const juce::File& in, const juce::File& out, const juce::String& fmt, juce::String& err);
    BufferPtr decodeToBuffer (const juce::File& in, juce::String& err);
    bool writeBuffer (const Buffer& b, const juce::File& dest, const juce::String& fmt, juce::String& err);

    void downloadJob (juce::String url, juce::String fmt);
    void loadJob (juce::var entry, juce::String fmt, juce::String msg);
    void setLoaded (const juce::var& entry, const juce::String& fmt, BufferPtr audio);

    void applyEdit (std::function<Buffer (const Buffer&)> fn);
    void scheduleRender();
    BufferPtr renderNow (BufferPtr base, int semis, double speed, float gain, int baseVer);
    void swapRendered (BufferPtr r);
    bool isDefault() const;

    juce::File confDir, binDir;
    std::unique_ptr<Library> lib;
    juce::String fmt { "wav" };

    juce::CriticalSection lock;
    juce::String status { "ready." };
    bool statusErr = false, busy = false;
    float progress = 0;

    juce::var entry;
    juce::String srcFmt;
    BufferPtr base, rendered;
    std::vector<Edit> undoStack;
    bool edited = false;
    int semis = 0;
    double speed = 1.0;
    float gain = 1.0f;
    int baseVer = 0, wantVer = 0, doneVer = 0;
    std::vector<float> peakData;
    int peaksSerial = 0;
    std::pair<int, juce::String> lastExport { -1, {} };
    struct PitchCache { int ver = -1; int semis = 0; BufferPtr buf; } pitchCache;

    juce::SpinLock playLock;
    BufferPtr playBuf;
    std::vector<BufferPtr> retired;
    double playPos = 0, hostRate = 44100.0;

    std::atomic<bool> cancel { false };
    juce::ThreadPool jobs { 1 }, renderPool { 1 };
};
} // namespace ts
