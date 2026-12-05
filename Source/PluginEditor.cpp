#include "PluginEditor.h"

using namespace juce;

namespace ts
{
Font mono (float h, bool bold)
{
   #if JUCE_WINDOWS
    const char* name = "Consolas";
   #elif JUCE_MAC
    const char* name = "Menlo";
   #else
    const char* name = "DejaVu Sans Mono";
   #endif
    return Font (FontOptions (name, h, bold ? Font::bold : Font::plain));
}

static String fmtTime (double sec, bool dec)
{
    sec = jmax (0.0, sec);
    const int m = (int) (sec / 60.0);
    const double s = sec - m * 60.0;
    return dec ? String (m) + ":" + String (s, 1).paddedLeft ('0', 4)
               : String (m) + ":" + String ((int) s).paddedLeft ('0', 2);
}

static String bpmStr (double b)
{
    return std::abs (b - std::round (b)) < 0.15 ? String ((int) std::round (b)) : String (b, 1);
}

// ───────── Look ─────────
Look::Look()
{
    setColour (ResizableWindow::backgroundColourId, col::bg);
    setColour (TextEditor::textColourId, col::text);
    setColour (TextEditor::highlightColourId, Colour (0xff3a3b40));
    setColour (CaretComponent::caretColourId, col::text);
    setColour (Label::textColourId, col::text);
    setColour (ListBox::backgroundColourId, Colour (0xff0b0c0e));
    setColour (ListBox::outlineColourId, col::line);
    setColour (ScrollBar::thumbColourId, Colour (0xff4a4b50));
    setColour (TextButton::textColourOffId, col::text);
    setColour (TextButton::textColourOnId, col::text);
}

Font Look::getTextButtonFont (TextButton& b, int)
{
    const auto fs = b.getProperties()["fs"];
    return mono (fs.isVoid() ? 12.5f : (float) fs);
}

void Look::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    const auto style = b.getProperties()["style"].toString();
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    if (style == "pill")
    {
        g.setColour (Colour (0xff3a3b40).brighter (down ? 0.3f : over ? 0.15f : 0.0f));
        g.fillRoundedRectangle (r, r.getHeight() / 2);
    }
    else if (style == "seg")
    {
        if (b.getToggleState())
        {
            g.setColour (col::text);
            g.fillRoundedRectangle (r, r.getHeight() / 2);
        }
    }
    else if (style == "box")
    {
        g.setColour (over ? col::dim : col::line);
        g.drawRoundedRectangle (r, 7.0f, 1.0f);
    }
}

void Look::drawButtonText (Graphics& g, TextButton& b, bool over, bool)
{
    const auto style = b.getProperties()["style"].toString();
    Colour c = col::text;
    if (style == "seg") c = b.getToggleState() ? Colour (0xff111111) : Colour (0xffcfcfd2);
    else if (style == "text") c = (b.getToggleState() || over) ? Colours::white : Colour (0xffb8b9bd);
    else if (style == "dim") c = over ? Colours::white : col::dim;
    if (! b.isEnabled()) c = c.withAlpha (0.4f);
    auto f = getTextButtonFont (b, b.getHeight());
    g.setFont (f);
    g.setColour (c);
    g.drawText (b.getButtonText(), b.getLocalBounds(), Justification::centred);
    if (style == "text" && b.getToggleState())
    {
        const float w = GlyphArrangement::getStringWidth (f, b.getButtonText());
        const float cx = b.getWidth() / 2.0f, y = b.getHeight() / 2.0f + f.getHeight() / 2.0f + 1.0f;
        g.fillRect (cx - w / 2, y, w, 1.0f);
    }
}

void Look::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float,
                             Slider::SliderStyle, Slider&)
{
    const float cy = y + h / 2.0f;
    g.setColour (Colour (0xff3a3b40));
    g.fillRoundedRectangle ((float) x, cy - 1.5f, (float) w, 3.0f, 1.5f);
    g.setColour (col::text);
    g.fillRoundedRectangle ((float) x, cy - 1.5f, pos - x, 3.0f, 1.5f);
    g.fillEllipse (pos - 6.0f, cy - 6.0f, 12.0f, 12.0f);
}

void Look::fillTextEditorBackground (Graphics& g, int w, int h, TextEditor&)
{
    g.setColour (Colour (0xff0b0c0e));
    g.fillRoundedRectangle (0.5f, 0.5f, w - 1.0f, h - 1.0f, h / 2.0f);
}

void Look::drawTextEditorOutline (Graphics& g, int w, int h, TextEditor& t)
{
    g.setColour (t.hasKeyboardFocus (true) ? Colour (0xff8a8b90) : Colour (0xff3a3b40));
    g.drawRoundedRectangle (0.5f, 0.5f, w - 1.0f, h - 1.0f, h / 2.0f, 1.0f);
    // link ikonu
    g.setColour (col::dim);
    const float cx = 18.0f, cy = h / 2.0f;
    g.drawRoundedRectangle (cx - 8, cy - 3.5f, 9, 7, 3.5f, 1.4f);
    g.drawRoundedRectangle (cx - 2, cy - 3.5f, 9, 7, 3.5f, 1.4f);
}

// ───────── parçalar ─────────
void TvLogo::paint (Graphics& g)
{
    const float s = getHeight() / 36.0f, ox = (getWidth() - 40 * s) / 2;
    g.setColour (col::accent);
    auto P = [&] (float x, float y) { return Point<float> (ox + x * s, y * s); };
    g.drawLine ({ P (14, 4), P (19, 9) }, 2.2f);
    g.drawLine ({ P (26, 4), P (21, 9) }, 2.2f);
    g.drawRoundedRectangle (Rectangle<float> (P (5, 9), P (35, 31)), 5 * s, 2.2f);
    Path p;
    const float hs[] = { 0, -4, 5, -6, 3, 0, 0 };
    p.startNewSubPath (P (10, 20));
    for (int i = 0; i < 7; ++i) p.lineTo (P (10 + i * 3.4f, 20 + hs[i]));
    g.strokePath (p, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
}

void PlayButton::paintButton (Graphics& g, bool over, bool)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (col::text.brighter (over ? 0.1f : 0.0f));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (Colour (0xff111111));
    const auto c = r.getCentre();
    if (isPlaying)
    {
        g.fillRect (c.x - 5, c.y - 6, 3.5f, 12.0f);
        g.fillRect (c.x + 1.5f, c.y - 6, 3.5f, 12.0f);
    }
    else
    {
        Path t;
        t.addTriangle (c.x - 4, c.y - 7, c.x - 4, c.y + 7, c.x + 7, c.y);
        g.fillPath (t);
    }
}

void ProgressLine::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colour (0xff26272b));
    g.fillRoundedRectangle (r, 1.5f);
    g.setColour (col::text);
    g.fillRoundedRectangle (r.withWidth (r.getWidth() * jlimit (0.0f, 1.0f, value)), 1.5f);
}

void WaveView::paint (Graphics& g)
{
    const float w = (float) getWidth(), waveH = (float) getHeight() - 16.0f, mid = waveH / 2.0f;
    if (selA >= 0 && selB > selA)
    {
        g.setColour (Colours::white.withAlpha (0.15f));
        g.fillRect (selA * w, 0.0f, (selB - selA) * w, waveH);
    }
    if (peaks.empty())
    {
        g.setColour (Colour (0xff3a3b40));
        g.drawHorizontalLine ((int) mid, 0.0f, w);
    }
    else
    {
        const float bw = w / (float) peaks.size();
        for (size_t i = 0; i < peaks.size(); ++i)
        {
            const float hh = jmax (1.0f, peaks[i] * (mid - 2.0f));
            const bool played = (i + 0.5f) / (float) peaks.size() <= pos;
            g.setColour (played ? Colours::white : Colour (0xffc4c4c8));
            g.fillRect (i * bw, mid - hh, jmax (0.8f, bw - 0.7f), hh * 2.0f);
        }
        g.setColour (col::accent);
        g.fillRect (pos * w - 1.0f, 0.0f, 2.0f, waveH);
    }
    if (duration > 0)
    {
        const double step = duration > 60 ? 30 : duration > 15 ? 10 : 5;
        g.setColour (col::dim);
        g.setFont (mono (10.5f));
        for (double t = 0; t < duration - step * 0.3; t += step)
        {
            const float x = jmin ((float) (t / duration * w), w - 34.0f);
            g.drawText (fmtTime (t, false), (int) x, getHeight() - 14, 40, 14, Justification::left);
        }
    }
}

void WaveView::mouseDown (const MouseEvent& e) { downX = (float) e.x; dragging = false; }

void WaveView::mouseDrag (const MouseEvent& e)
{
    if (peaks.empty() || downX < 0) return;
    if (std::abs (e.x - downX) > 4) dragging = true;
    if (dragging)
    {
        selA = jmin (frac (downX), frac ((float) e.x));
        selB = jmax (frac (downX), frac ((float) e.x));
        if (onSelect) onSelect (selA, selB);
        repaint();
    }
}

void WaveView::mouseUp (const MouseEvent& e)
{
    if (! dragging && ! peaks.empty() && onSeek) onSeek (frac ((float) e.x));
    downX = -1;
    dragging = false;
}

void WaveView::mouseDoubleClick (const MouseEvent&)
{
    selA = selB = -1;
    if (onSelect) onSelect (-1, -1);
    repaint();
}

void DragZone::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (Colour (0xff55565c));
    g.fillRoundedRectangle (r, 8.0f);
    Path p;
    p.addRoundedRectangle (r, 8.0f);
    Path dashed;
    const float dash[] = { 4.0f, 3.0f };
    PathStrokeType (1.2f).createDashedStroke (dashed, p, dash, 2);
    g.setColour (Colour (0xffd0d0d3));
    g.fillPath (dashed);
    g.setColour (Colour (0xfff2f2f3));
    g.setFont (mono (13.0f));
    g.drawText (text, getLocalBounds(), Justification::centred);
}

void DragZone::mouseDrag (const MouseEvent& e)
{
    if (started || e.getDistanceFromDragStart() < 5) return;
    started = true;
    text = "preparing...";
    repaint();
    const auto path = getFile ? getFile() : String();
    text = "drag sample into fl studio";
    repaint();
    if (path.isNotEmpty())
        DragAndDropContainer::performExternalDragDropOfFiles ({ path }, false, this);
}

// ───────── paneller ─────────
Panel::Panel (const String& t) : title (t)
{
    close.getProperties().set ("style", "box");
    addAndMakeVisible (close);
    close.onClick = [this] { setVisible (false); };
}

void Panel::paint (Graphics& g)
{
    g.fillAll (Colours::black.withAlpha (0.55f));
    g.setColour (col::bg);
    g.fillRoundedRectangle (card.toFloat(), 10.0f);
    g.setColour (col::line);
    g.drawRoundedRectangle (card.toFloat(), 10.0f, 1.0f);
    g.setColour (col::text);
    g.setFont (mono (17.0f, true));
    g.drawText (title, card.getX() + 16, card.getY() + 12, 300, 26, Justification::left);
    g.fillRect (card.getX() + 16, card.getY() + 40, 26, 2);
}

void Panel::resized()
{
    card = getLocalBounds().reduced (14, 26);
    if (preferredHeight > 0 && preferredHeight < card.getHeight())
        card = card.withSizeKeepingCentre (card.getWidth(), preferredHeight);
    close.setBounds (card.getRight() - 42, card.getY() + 12, 28, 26);
    content = card.reduced (16).withTrimmedTop (36);
    layoutContent (content);
}

BpmKeyPanel::BpmKeyPanel() : Panel ("BPM / Key")
{
    preferredHeight = 384;
    for (auto* b : { &half, &dbl, &copy })
    {
        b->getProperties().set ("style", "dim");
        addAndMakeVisible (*b);
    }
    half.onClick = [this] { mult = mult == 0.5 ? 1.0 : 0.5; repaint(); };
    dbl.onClick  = [this] { mult = mult == 2.0 ? 1.0 : 2.0; repaint(); };
    copy.onClick = [this]
    {
        SystemClipboard::copyTextToClipboard (bpmText() + " BPM, " + String (noteNames[s.keyPc])
                                              + (s.minor ? " minor (" : " major (") + camelot (s.keyPc, s.minor) + ")");
        copy.setButtonText ("copied");
    };
}

String BpmKeyPanel::bpmText() const { return bpmStr (s.bpm * mult); }

void BpmKeyPanel::update (const Engine::Snapshot& snap)
{
    if (snap.bpm != s.bpm || snap.keyPc != s.keyPc) copy.setButtonText ("copy");
    s = snap;
    repaint();
}

void BpmKeyPanel::layoutContent (Rectangle<int> r)
{
    r.removeFromTop (22);
    auto top = r.removeFromTop (130);
    tempoCard = top.removeFromLeft (top.getWidth() / 2 - 4);
    top.removeFromLeft (8);
    keyCard = top;
    r.removeFromTop (8);
    atCard = r.removeFromTop (128);
    dbl.setBounds (tempoCard.getRight() - 36, tempoCard.getY() + 6, 28, 22);
    half.setBounds (tempoCard.getRight() - 66, tempoCard.getY() + 6, 28, 22);
    copy.setBounds (atCard.getRight() - 70, atCard.getBottom() - 28, 60, 22);
}

void BpmKeyPanel::paint (Graphics& g)
{
    Panel::paint (g);
    g.setFont (mono (12.0f));
    g.setColour (col::dim);
    g.drawText ("*  downloaded track - analysed from the full file", content.getX(), content.getY(), content.getWidth(), 18, Justification::left);

    auto drawCard = [&] (Rectangle<int> r)
    {
        g.setColour (col::card);
        g.fillRoundedRectangle (r.toFloat(), 10.0f);
        g.setColour (col::line);
        g.drawRoundedRectangle (r.toFloat(), 10.0f, 1.0f);
    };
    auto confBar = [&] (Rectangle<int> r, double c)
    {
        auto b = Rectangle<float> ((float) r.getX() + 10, (float) r.getBottom() - 12, (float) r.getWidth() - 20, 3.0f);
        g.setColour (Colour (0xff26272b)); g.fillRoundedRectangle (b, 1.5f);
        g.setColour (col::text); g.fillRoundedRectangle (b.withWidth (b.getWidth() * (float) jlimit (0.0, 1.0, c)), 1.5f);
    };

    drawCard (tempoCard);
    g.setColour (col::dim); g.setFont (mono (12.0f));
    g.drawText ("tempo", tempoCard.getX() + 10, tempoCard.getY() + 8, 100, 18, Justification::left);
    g.setColour (col::text); g.setFont (mono (40.0f, true));
    const auto bt = bpmText();
    g.drawText (bt, tempoCard.getX() + 10, tempoCard.getY() + 32, 150, 48, Justification::left);
    g.setFont (mono (13.0f)); g.setColour (col::dim);
    const int bw = (int) GlyphArrangement::getStringWidth (mono (40.0f, true), bt);
    g.drawText ("bpm", tempoCard.getX() + 18 + bw, tempoCard.getY() + 52, 40, 20, Justification::left);
    const double b = s.bpm * mult;
    g.drawText ("half " + String (b / 2, 1) + "  double " + bpmStr (b * 2), tempoCard.getX() + 10, tempoCard.getY() + 86, tempoCard.getWidth() - 20, 18, Justification::left);
    confBar (tempoCard, s.bpmConf);

    drawCard (keyCard);
    g.setColour (col::dim); g.setFont (mono (12.0f));
    g.drawText ("key", keyCard.getX() + 10, keyCard.getY() + 8, 100, 18, Justification::left);
    g.setColour (col::text); g.setFont (mono (32.0f, true));
    g.drawText (keyName (s.keyPc, s.minor), keyCard.getX() + 10, keyCard.getY() + 34, keyCard.getWidth() - 20, 42, Justification::left);
    int rpc; bool rmin;
    relativeKey (s.keyPc, s.minor, rpc, rmin);
    g.setColour (col::dim); g.setFont (mono (12.0f));
    g.drawText ("camelot " + camelot (s.keyPc, s.minor), keyCard.getX() + 10, keyCard.getY() + 78, keyCard.getWidth() - 20, 16, Justification::left);
    g.drawText ("relative " + String (noteNames[rpc]) + (rmin ? " minor" : " major"), keyCard.getX() + 10, keyCard.getY() + 94, keyCard.getWidth() - 20, 16, Justification::left);
    confBar (keyCard, s.keyConf);

    drawCard (atCard);
    const int x = atCard.getX() + 12;
    int y = atCard.getY() + 8;
    g.setColour (col::dim); g.setFont (mono (12.0f));
    g.drawText ("autotune", x, y, 200, 16, Justification::left); y += 20;
    g.setColour (col::text); g.setFont (mono (14.0f, true));
    g.drawText ("key " + String (noteNames[s.keyPc]) + "     scale " + (s.minor ? "minor" : "major"), x, y, 400, 20, Justification::left); y += 24;
    const int minSt[] = { 0, 2, 3, 5, 7, 8, 10 }, majSt[] = { 0, 2, 4, 5, 7, 9, 11 };
    String notes = "notes:";
    for (int i = 0; i < 7; ++i) notes << "  " << noteNames[(s.keyPc + (s.minor ? minSt[i] : majSt[i])) % 12];
    g.setFont (mono (12.5f));
    g.drawText (notes, x, y, 400, 18, Justification::left); y += 22;
    g.setColour (col::dim); g.setFont (mono (11.5f));
    g.drawText ("set the same key + scale in Auto-Tune, Graillon, Pitcher, Melodyne...", x, y, atCard.getWidth() - 20, 16, Justification::left); y += 16;
    g.drawText ("only major/minor? " + String (noteNames[rpc]) + (rmin ? " minor" : " major") + " = same notes", x, y, atCard.getWidth() - 90, 16, Justification::left);
}

HistoryPanel::HistoryPanel() : Panel ("history")
{
    list.setModel (this);
    list.setRowHeight (40);
    addAndMakeVisible (list);
    hint.setText ("double-click to load", dontSendNotification);
    hint.setColour (Label::textColourId, col::dim);
    addAndMakeVisible (hint);
}

void HistoryPanel::refresh (const Array<var>& it)
{
    items = it;
    list.updateContent();
    list.repaint();
}

void HistoryPanel::layoutContent (Rectangle<int> r)
{
    hint.setBounds (r.removeFromBottom (20));
    r.removeFromBottom (4);
    list.setBounds (r);
}

void HistoryPanel::paintListBoxItem (int row, Graphics& g, int w, int h, bool selected)
{
    if (! isPositiveAndBelow (row, items.size())) return;
    const auto& e = items.getReference (row);
    if (selected) g.fillAll (Colour (0xff2a2b30));
    g.setColour (col::text);
    g.setFont (mono (12.5f, true));
    g.drawText (e["title"].toString(), 8, 3, w - 16, 18, Justification::left, true);
    String formats;
    if (auto* fo = e["files"].getDynamicObject())
        for (auto& p : fo->getProperties()) formats << (formats.isEmpty() ? "" : ", ") << p.name.toString();
    g.setColour (col::dim);
    g.setFont (mono (11.5f));
    g.drawText (bpmStr ((double) e["bpm"]) + " bpm  -  " + keyName ((int) e["key_pc"], e["key_mode"].toString() != "major")
                    + "  -  " + formats, 8, 21, w - 16, 16, Justification::left, true);
    g.setColour (col::line);
    g.drawHorizontalLine (h - 1, 4.0f, w - 4.0f);
}

void HistoryPanel::listBoxItemDoubleClicked (int row, const MouseEvent&)
{
    if (isPositiveAndBelow (row, items.size()) && onPick)
    {
        onPick (items[row]["key"].toString());
        setVisible (false);
    }
}

SettingsPanel::SettingsPanel() : Panel ("settings")
{
    path.setColour (Label::textColourId, col::text);
    path.setJustificationType (Justification::topLeft);
    tips.setColour (Label::textColourId, col::dim);
    tips.setJustificationType (Justification::topLeft);
    tips.setText ("space = play / pause     ctrl+z = undo\n"
                  "drag on the wave = select a region, double-click = clear\n"
                  "loop + selection = loop only the selection\n"
                  "trim = keep only the selection\n"
                  "pitch keeps the tempo, /2 x2 change both (tape)\n\n"
                  "youtube stopped working? -> update yt-dlp",
                  dontSendNotification);
    for (auto* b : { &change, &update, &reinstall })
    {
        b->getProperties().set ("style", "pill");
        addAndMakeVisible (*b);
    }
    addAndMakeVisible (path);
    addAndMakeVisible (tips);
}

void SettingsPanel::layoutContent (Rectangle<int> r)
{
    path.setBounds (r.removeFromTop (44));
    auto row = r.removeFromTop (30);
    change.setBounds (row.removeFromLeft (130));
    row.removeFromLeft (8);
    update.setBounds (row.removeFromLeft (130));
    row.removeFromLeft (8);
    reinstall.setBounds (row.removeFromLeft (160));
    r.removeFromTop (14);
    tips.setBounds (r);
}
} // namespace ts

// ───────────────────────── Editor ─────────────────────────
TubeSamplerEditor::TubeSamplerEditor (TubeSamplerProcessor& p)
    : AudioProcessorEditor (&p), proc (p), engine (p.engine)
{
    setLookAndFeel (&look);
    setWantsKeyboardFocus (true);

    addAndMakeVisible (logo);
    brand.setText ("tubesampler", dontSendNotification);
    brand.setJustificationType (Justification::centred);
    brand.setColour (Label::textColourId, ts::col::dim);
    addAndMakeVisible (brand);

    link.setTextToShowWhenEmpty ("paste the link here  (youtube / soundcloud)", ts::col::dim);
    link.setFont (ts::mono (13.0f));
    link.setIndents (34, 9);
    link.onReturnKey = [this] { engine.startDownload (link.getText()); };
    addAndMakeVisible (link);

    for (auto* b : { &fmtWav, &fmtWav16, &fmtMp3 })
    {
        b->getProperties().set ("style", "seg");
        b->setClickingTogglesState (false);
        addAndMakeVisible (*b);
    }
    fmtWav.onClick   = [this] { setFormat ("wav"); };
    fmtWav16.onClick = [this] { setFormat ("wav16"); };
    fmtMp3.onClick   = [this] { setFormat ("mp3"); };

    paste.getProperties().set ("style", "pill");
    paste.onClick = [this]
    {
        const auto t = SystemClipboard::getTextFromClipboard().trim();
        if (t.startsWith ("http")) link.setText (t, false);
        engine.startDownload (link.getText());
    };
    addAndMakeVisible (paste);

    addAndMakeVisible (progress);
    status.setJustificationType (Justification::centred);
    addAndMakeVisible (status);

    play.onClick = [this] { engine.togglePlay(); };
    addAndMakeVisible (play);
    titleLbl.setFont (ts::mono (14.0f, true));
    titleLbl.setText ("no sample loaded", dontSendNotification);
    titleLbl.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (titleLbl);
    metaLbl.setColour (Label::textColourId, ts::col::dim);
    metaLbl.setText ("-", dontSendNotification);
    metaLbl.setMinimumHorizontalScale (0.8f);
    addAndMakeVisible (metaLbl);

    wave.onSeek = [this] (float f) { engine.seek (f); };
    wave.onSelect = [this] (float a, float b) { engine.selA = a; engine.selB = b; };
    addAndMakeVisible (wave);

    styleText (loop);
    loop.setClickingTogglesState (true);
    loop.onClick = [this] { engine.looping = loop.getToggleState(); };
    for (auto* b : { &trim, &rev, &fin, &fout, &norm, &undo }) styleText (*b);
    trim.onClick = [this]
    {
        if (wave.selA >= 0 && wave.selB > wave.selA) engine.trim (wave.selA, wave.selB);
        else engine.message ("drag on the waveform to select a region, then trim", true);
    };
    rev.onClick  = [this] { engine.reverse(); };
    fin.onClick  = [this] { engine.fadeIn(); };
    fout.onClick = [this] { engine.fadeOut(); };
    norm.onClick = [this] { engine.normalize(); };
    undo.onClick = [this] { engine.undo(); };
    fin.setTooltip ("0.5 s");
    fout.setTooltip ("0.5 s");

    volLbl.setText ("vol", dontSendNotification);
    pitchLbl.setText ("pitch", dontSendNotification);
    addAndMakeVisible (volLbl);
    addAndMakeVisible (pitchLbl);
    for (auto* s : { &vol, &pitch })
    {
        s->setSliderStyle (Slider::LinearHorizontal);
        s->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        addAndMakeVisible (*s);
    }
    vol.setRange (0.0, 1.5, 0.01);
    vol.setValue (1.0, dontSendNotification);
    vol.setDoubleClickReturnValue (true, 1.0);
    pitch.setRange (-12, 12, 1);
    pitch.setValue (0, dontSendNotification);
    pitch.setDoubleClickReturnValue (true, 0);
    volDeb.fn = [this] { engine.setGain ((float) vol.getValue()); };
    pitchDeb.fn = [this] { engine.setPitch ((int) pitch.getValue()); };
    vol.onValueChange = [this] { volDeb.startTimer (200); };
    pitch.onValueChange = [this]
    {
        const int v = (int) pitch.getValue();
        pitchVal.setText (v > 0 ? "+" + String (v) : String (v), dontSendNotification);
        pitchDeb.startTimer (300);
    };
    pitchVal.setText ("0", dontSendNotification);
    addAndMakeVisible (pitchVal);

    for (auto* b : { &half, &dbl, &exportBtn, &folder }) styleText (*b);
    half.setTooltip ("half speed (tape)");
    dbl.setTooltip ("double speed (tape)");
    half.onClick = [this] { engine.setSpeed (engine.snapshot().speed == 0.5 ? 1.0 : 0.5); };
    dbl.onClick  = [this] { engine.setSpeed (engine.snapshot().speed == 2.0 ? 1.0 : 2.0); };
    exportBtn.onClick = [this] { doExport(); };
    folder.onClick = [this] { engine.getLibraryFolder().startAsProcess(); };

    drag.getFile = [this] { return engine.prepareDragFile(); };
    addAndMakeVisible (drag);

    footInfo.setColour (Label::textColourId, ts::col::dim);
    addAndMakeVisible (footInfo);
    for (auto* b : { &history, &bpmKey, &settings })
    {
        styleText (*b, "dim");
        addAndMakeVisible (*b);
    }
    history.onClick = [this]
    {
        histPanel.refresh (engine.libraryEntries());
        histPanel.setVisible (true);
        histPanel.toFront (false);
    };
    bpmKey.onClick = [this]
    {
        auto s = engine.snapshot();
        if (! s.loaded) { engine.message ("load a sample first", true); return; }
        bpmPanel.update (s);
        bpmPanel.setVisible (true);
        bpmPanel.toFront (false);
    };
    settings.onClick = [this]
    {
        setPanel.path.setText ("library folder\n" + engine.getLibraryFolder().getFullPathName(), dontSendNotification);
        setPanel.setVisible (true);
        setPanel.toFront (false);
    };

    histPanel.onPick = [this] (const String& k) { engine.loadEntry (k); };
    setPanel.change.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> ("library folder", engine.getLibraryFolder());
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
                              [this] (const FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (f.isDirectory())
                                  {
                                      engine.setLibraryFolder (f);
                                      setPanel.path.setText ("library folder\n" + f.getFullPathName(), dontSendNotification);
                                  }
                              });
    };
    setPanel.update.onClick = [this] { engine.updateTools (false); setPanel.setVisible (false); };
    setPanel.reinstall.onClick = [this] { engine.updateTools (true); setPanel.setVisible (false); };

    for (auto* p : { (Component*) &bpmPanel, (Component*) &histPanel, (Component*) &setPanel })
        addChildComponent (p);

    lastFmt = engine.getFormat();
    setFormat (lastFmt);
    setSize (520, 500);
    startTimerHz (30);
}

TubeSamplerEditor::~TubeSamplerEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void TubeSamplerEditor::styleText (TextButton& b, const String& style)
{
    b.getProperties().set ("style", style);
    addAndMakeVisible (b);
}

void TubeSamplerEditor::setFormat (const String& id)
{
    engine.setFormat (id);
    fmtWav.setToggleState (id == "wav", dontSendNotification);
    fmtWav16.setToggleState (id == "wav16", dontSendNotification);
    fmtMp3.setToggleState (id == "mp3", dontSendNotification);
}

void TubeSamplerEditor::doExport()
{
    auto s = engine.snapshot();
    if (! s.loaded) return;
    const String ext = ts::formatInfo (engine.getFormat()).ext;
    auto def = File::getSpecialLocation (File::userDesktopDirectory)
                   .getChildFile (File::createLegalFileName (s.title).substring (0, 70) + "." + ext);
    chooser = std::make_unique<FileChooser> ("export", def, "*." + ext);
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting,
                          [this, ext] (const FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f == File()) return;
                              if (! f.hasFileExtension (ext)) f = f.withFileExtension (ext);
                              String err;
                              const bool ok = engine.exportTo (f, err);
                              engine.message (ok ? "exported: " + f.getFileName() : "error: " + err, ! ok);
                          });
}

void TubeSamplerEditor::paint (Graphics& g)
{
    g.fillAll (ts::col::bg);
    g.setColour (ts::col::line);
    g.drawRoundedRectangle (segBounds.toFloat().reduced (0.5f), segBounds.getHeight() / 2.0f, 1.0f);
    g.setColour (ts::col::card);
    g.fillRoundedRectangle (cardBounds.toFloat(), 10.0f);
    g.setColour (ts::col::line);
    g.drawRoundedRectangle (cardBounds.toFloat(), 10.0f, 1.0f);
}

void TubeSamplerEditor::resized()
{
    auto r = getLocalBounds().reduced (16, 10);
    logo.setBounds (r.removeFromTop (36));
    brand.setBounds (r.removeFromTop (18));
    r.removeFromTop (8);
    link.setBounds (r.removeFromTop (36));
    r.removeFromTop (10);

    auto row = r.removeFromTop (32);
    segBounds = row.removeFromLeft (240);
    auto seg = segBounds.reduced (3);
    fmtWav.setBounds (seg.removeFromLeft (60));
    fmtWav16.setBounds (seg.removeFromLeft (76));
    fmtMp3.setBounds (seg);
    paste.setBounds (row.removeFromRight (96));
    r.removeFromTop (10);
    progress.setBounds (r.removeFromTop (3));
    r.removeFromTop (4);
    status.setBounds (r.removeFromTop (20));
    r.removeFromTop (6);

    auto foot = r.removeFromBottom (24);
    r.removeFromBottom (6);
    cardBounds = r;
    auto c = r.reduced (12, 10);
    auto head = c.removeFromTop (38);
    play.setBounds (head.removeFromLeft (34).withSizeKeepingCentre (34, 34));
    head.removeFromLeft (10);
    titleLbl.setBounds (head.removeFromTop (20));
    metaLbl.setBounds (head);
    c.removeFromTop (6);
    wave.setBounds (c.removeFromTop (86));
    c.removeFromTop (4);

    auto ops = c.removeFromTop (24);
    for (auto* b : { &loop, &trim, &rev, &fin, &fout, &norm, &undo })
    {
        const int w = (int) GlyphArrangement::getStringWidth (ts::mono (12.5f), b->getButtonText()) + 14;
        b->setBounds (ops.removeFromLeft (w));
    }
    c.removeFromTop (6);
    auto ctl = c.removeFromTop (24);
    volLbl.setBounds (ctl.removeFromLeft (34));
    vol.setBounds (ctl.removeFromLeft (76));
    ctl.removeFromLeft (10);
    pitchLbl.setBounds (ctl.removeFromLeft (50));
    pitch.setBounds (ctl.removeFromLeft (76));
    pitchVal.setBounds (ctl.removeFromLeft (34));
    half.setBounds (ctl.removeFromLeft (28));
    dbl.setBounds (ctl.removeFromLeft (28));
    folder.setBounds (ctl.removeFromRight (56));
    exportBtn.setBounds (ctl.removeFromRight (58));
    c.removeFromTop (10);
    drag.setBounds (c.removeFromTop (46));

    settings.setBounds (foot.removeFromRight (70));
    bpmKey.setBounds (foot.removeFromRight (80));
    history.setBounds (foot.removeFromRight (66));
    footInfo.setBounds (foot);

    for (auto* p : { (Component*) &bpmPanel, (Component*) &histPanel, (Component*) &setPanel })
        p->setBounds (getLocalBounds());
}

bool TubeSamplerEditor::keyPressed (const KeyPress& k)
{
    if (link.hasKeyboardFocus (false)) return false;
    if (k == KeyPress::spaceKey) { engine.togglePlay(); return true; }
    if (k == KeyPress ('z', ModifierKeys::commandModifier, 0)) { engine.undo(); return true; }
    return false;
}

void TubeSamplerEditor::timerCallback()
{
    const auto s = engine.snapshot();

    status.setText (s.status, dontSendNotification);
    status.setColour (Label::textColourId, s.error ? ts::col::accent : ts::col::text);
    if (progress.value != s.progress) { progress.value = s.progress; progress.repaint(); }
    paste.setEnabled (! s.busy);

    if (s.peaksSerial != lastPeaks)
    {
        lastPeaks = s.peaksSerial;
        wave.peaks = engine.getPeaks();
        wave.duration = s.durationSec;
        wave.selA = engine.selA;
        wave.selB = engine.selB;
        wave.repaint();
    }
    const float pf = engine.playFrac;
    if (std::abs (pf - wave.pos) > 1e-4f) { wave.pos = pf; wave.repaint(); }
    if (play.isPlaying != engine.playing.load()) { play.isPlaying = engine.playing; play.repaint(); }

    if (s.loaded)
    {
        titleLbl.setText (s.title, dontSendNotification);
        titleLbl.setTooltip (s.url);
        metaLbl.setText (ts::fmtTime (s.durationSec, true) + " / " + ts::bpmStr (s.bpm) + " bpm / "
                             + ts::keyName (s.keyPc, s.minor) + " " + ts::camelot (s.keyPc, s.minor).toLowerCase()
                             + " / " + s.formatLabel + (s.edited ? " - edited" : ""),
                         dontSendNotification);
        half.setToggleState (s.speed == 0.5, dontSendNotification);
        dbl.setToggleState (s.speed == 2.0, dontSendNotification);
        if (! pitch.isMouseButtonDown() && ! pitchDeb.isTimerRunning() && (int) pitch.getValue() != s.semis)
            pitch.setValue (s.semis, sendNotificationSync);
        if (! vol.isMouseButtonDown() && ! volDeb.isTimerRunning() && std::abs (vol.getValue() - s.gain) > 0.005)
            vol.setValue (s.gain, dontSendNotification);
        if (bpmPanel.isVisible()) bpmPanel.update (s);
    }

    String foot;
    const double hb = engine.hostBpm;
    if (hb > 0) foot << "live " << String (hb, 3) << " bpm";
    if (s.loaded) foot << (foot.isEmpty() ? "" : "   ") << ts::noteNames[s.keyPc] << (s.minor ? " min" : " maj");
    footInfo.setText (foot, dontSendNotification);
}
