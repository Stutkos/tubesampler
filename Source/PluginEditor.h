#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"

namespace ts
{
// ───────── görünüm ─────────
namespace col
{
    const juce::Colour bg     { 0xff0e0f11 };
    const juce::Colour card   { 0xff131417 };
    const juce::Colour line   { 0xff35363b };
    const juce::Colour text   { 0xffe9e9ea };
    const juce::Colour dim    { 0xff9a9ba0 };
    const juce::Colour accent { 0xfff06a7a };
}

juce::Font mono (float h, bool bold = false);

class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    juce::Font getTextButtonFont (juce::TextButton&, int) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float, float,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void fillTextEditorBackground (juce::Graphics&, int w, int h, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int w, int h, juce::TextEditor&) override;
    juce::Font getLabelFont (juce::Label&) override { return mono (12.5f); }
};

// ───────── parçalar ─────────
struct TvLogo : juce::Component { void paint (juce::Graphics&) override; };

struct PlayButton : juce::Button
{
    PlayButton() : juce::Button ("play") {}
    bool isPlaying = false;
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

struct ProgressLine : juce::Component
{
    float value = 0;
    void paint (juce::Graphics&) override;
};

class WaveView : public juce::Component
{
public:
    std::vector<float> peaks;
    double duration = 0;
    float pos = 0, selA = -1, selB = -1;
    std::function<void (float)> onSeek;
    std::function<void (float, float)> onSelect;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
    float frac (float x) const { return juce::jlimit (0.0f, 1.0f, x / (float) juce::jmax (1, getWidth())); }
    float downX = -1;
    bool dragging = false;
};

class DragZone : public juce::Component
{
public:
    std::function<juce::String()> getFile;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { started = false; }
    void mouseDrag (const juce::MouseEvent&) override;
private:
    bool started = false;
    juce::String text { "drag sample into fl studio" };
};

class Panel : public juce::Component
{
public:
    explicit Panel (const juce::String& t);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override {}
protected:
    virtual void layoutContent (juce::Rectangle<int>) {}
    juce::Rectangle<int> card, content;
    juce::String title;
    juce::TextButton close { "x" };
    int preferredHeight = 0;
};

class BpmKeyPanel : public Panel
{
public:
    BpmKeyPanel();
    void update (const Engine::Snapshot&);
    void paint (juce::Graphics&) override;
protected:
    void layoutContent (juce::Rectangle<int>) override;
private:
    Engine::Snapshot s;
    double mult = 1.0;
    juce::TextButton half { "/2" }, dbl { "x2" }, copy { "copy" };
    juce::Rectangle<int> tempoCard, keyCard, atCard;
    juce::String bpmText() const;
};

class HistoryPanel : public Panel, private juce::ListBoxModel
{
public:
    HistoryPanel();
    void refresh (const juce::Array<juce::var>& items);
    std::function<void (const juce::String&)> onPick;
protected:
    void layoutContent (juce::Rectangle<int>) override;
private:
    int getNumRows() override { return items.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    juce::Array<juce::var> items;
    juce::ListBox list;
    juce::Label hint;
};

class SettingsPanel : public Panel
{
public:
    SettingsPanel();
    juce::Label path, tips;
    juce::TextButton change { "change folder" }, update { "update yt-dlp" }, reinstall { "re-download tools" };
protected:
    void layoutContent (juce::Rectangle<int>) override;
};

struct Debounce : juce::Timer
{
    std::function<void()> fn;
    void timerCallback() override { stopTimer(); if (fn) fn(); }
};
} // namespace ts

// ───────── editor ─────────
class TubeSamplerEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TubeSamplerEditor (TubeSamplerProcessor&);
    ~TubeSamplerEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void timerCallback() override;
    void styleText (juce::TextButton& b, const juce::String& style = "text");
    void setFormat (const juce::String& id);
    void doExport();

    TubeSamplerProcessor& proc;
    ts::Engine& engine;
    ts::Look look;

    ts::TvLogo logo;
    juce::Label brand, status, metaLbl, titleLbl, footInfo, volLbl, pitchLbl, pitchVal;
    juce::TextEditor link;
    juce::TextButton fmtWav { "wav" }, fmtWav16 { "wav 16" }, fmtMp3 { "mp3 320" }, paste { "paste" };
    ts::ProgressLine progress;
    ts::PlayButton play;
    ts::WaveView wave;
    juce::TextButton loop { "loop" }, trim { "trim" }, rev { "reverse" }, fin { "fade in" }, fout { "fade out" },
                     norm { "normalize" }, undo { "undo" };
    juce::Slider vol, pitch;
    juce::TextButton half { "/2" }, dbl { "x2" }, exportBtn { "export" }, folder { "folder" };
    ts::DragZone drag;
    juce::TextButton history { "history" }, bpmKey { "bpm / key" }, settings { "settings" };

    ts::BpmKeyPanel bpmPanel;
    ts::HistoryPanel histPanel;
    ts::SettingsPanel setPanel;
    ts::Debounce pitchDeb, volDeb;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Rectangle<int> cardBounds, segBounds;
    int lastPeaks = -1;
    juce::String lastFmt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TubeSamplerEditor)
};
