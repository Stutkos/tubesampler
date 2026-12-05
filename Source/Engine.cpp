#include "Engine.h"

namespace ts
{
using namespace juce;

static const FormatInfo kFormats[] = {
    { "wav",   "wav", "wav 24-bit" },
    { "wav16", "wav", "wav 16-bit" },
    { "mp3",   "mp3", "mp3 320 kbps" },
};

const FormatInfo& formatInfo (const String& id)
{
    for (auto& f : kFormats)
        if (id == f.id) return f;
    return kFormats[0];
}

static StringArray codecArgs (const String& fmt)
{
    if (fmt == "wav16") return { "-c:a", "pcm_s16le" };
    if (fmt == "mp3")   return { "-c:a", "libmp3lame", "-b:a", "320k" };
    return { "-c:a", "pcm_s24le" };
}

static String safeName (String s)
{
    s = s.removeCharacters ("\\/:*?\"<>|#&'").trim();
    while (s.endsWithChar ('.')) s = s.dropLastCharacters (1);
    if (s.isEmpty()) s = "sample";
    return s.substring (0, 90).trim();
}

static File uniqueFile (const File& dir, const String& stem, const String& ext)
{
    auto f = dir.getChildFile (stem + "." + ext);
    for (int i = 2; f.exists(); ++i)
        f = dir.getChildFile (stem + " " + String (i) + "." + ext);
    return f;
}

static var cloneVar (const var& v) { return JSON::parse (JSON::toString (v)); }

static void setProp (var& obj, const Identifier& k, const var& v)
{
    if (auto* o = obj.getDynamicObject()) o->setProperty (k, v);
}

// ───────────────────── Library ─────────────────────
Library::Library (const File& r) : root (r)
{
    root.createDirectory();
    edits = root.getChildFile ("_edits");
    edits.createDirectory();
    index = root.getChildFile ("index.json");
    data = JSON::parse (index);
    if (! data.isObject()) data = var (new DynamicObject());
}

var Library::get (const String& key)
{
    const ScopedLock sl (lock);
    auto e = cloneVar (data[Identifier (key)]);
    if (! e.isObject()) return {};
    var files (new DynamicObject());
    if (auto* fo = e["files"].getDynamicObject())
        for (auto& p : fo->getProperties())
            if (File (p.value.toString()).existsAsFile())
                files.getDynamicObject()->setProperty (p.name, p.value);
    setProp (e, "files", files);
    return e;
}

void Library::put (const String& key, const var& entry)
{
    const ScopedLock sl (lock);
    data.getDynamicObject()->setProperty (Identifier (key), cloneVar (entry));
    save();
}

void Library::save()
{
    auto tmp = index.getSiblingFile ("index.tmp");
    if (tmp.replaceWithText (JSON::toString (data)))
        tmp.moveFileTo (index);
}

Array<var> Library::entries()
{
    Array<var> out;
    StringArray keys;
    {
        const ScopedLock sl (lock);
        if (auto* o = data.getDynamicObject())
            for (auto& p : o->getProperties()) keys.add (p.name.toString());
    }
    for (auto& k : keys)
    {
        auto e = get (k);
        if (e.isObject() && e["files"].getDynamicObject() && e["files"].getDynamicObject()->getProperties().size() > 0)
            out.add (e);
    }
    std::sort (out.begin(), out.end(), [] (const var& a, const var& b)
               { return (double) a["added"] > (double) b["added"]; });
    return out;
}

// ───────────────────── Engine ─────────────────────
Engine::Engine()
{
    confDir = File::getSpecialLocation (File::userMusicDirectory).getChildFile ("TubeSampler");
    binDir = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("TubeSampler").getChildFile ("bin");
    confDir.createDirectory();
    auto conf = JSON::parse (confDir.getChildFile ("config.json"));
    File libRoot = confDir.getChildFile ("library");
    if (conf.isObject())
    {
        if (conf["library"].toString().isNotEmpty()) libRoot = File (conf["library"].toString());
        auto f = conf["fmt"].toString();
        if (f == "wav" || f == "wav16" || f == "mp3") fmt = f;
    }
    lib = std::make_unique<Library> (libRoot);
}

Engine::~Engine()
{
    cancel = true;
    jobs.removeAllJobs (true, 5000);
    renderPool.removeAllJobs (true, 5000);
}

static void writeConf (const File& dir, const String& key, const var& value)
{
    auto file = dir.getChildFile ("config.json");
    auto conf = JSON::parse (file);
    if (! conf.isObject()) conf = var (new DynamicObject());
    conf.getDynamicObject()->setProperty (Identifier (key), value);
    file.replaceWithText (JSON::toString (conf));
}

void Engine::setFormat (const String& id)
{
    { const ScopedLock sl (lock); fmt = id; }
    writeConf (confDir, "fmt", id);
}

String Engine::getFormat() const { const ScopedLock sl (lock); return fmt; }

void Engine::setLibraryFolder (const File& f)
{
    { const ScopedLock sl (lock); lib = std::make_unique<Library> (f); }
    writeConf (confDir, "library", f.getFullPathName());
}

File Engine::getLibraryFolder() const { const ScopedLock sl (lock); return lib->root; }

Array<var> Engine::libraryEntries() { return lib->entries(); }

void Engine::setStatus (const String& s, float prog, bool err)
{
    const ScopedLock sl (lock);
    status = s;
    statusErr = err;
    if (prog >= 0) progress = prog;
}

// ───────────── araçlar: yt-dlp / ffmpeg / deno ─────────────
File Engine::tool (const char* name) const
{
   #if JUCE_WINDOWS
    return binDir.getChildFile (String (name) + ".exe");
   #else
    for (auto dir : StringArray::fromTokens (SystemStats::getEnvironmentVariable ("PATH", ""), ":", ""))
        if (File (dir).getChildFile (name).existsAsFile())
            return File (dir).getChildFile (name);
    return binDir.getChildFile (name);
   #endif
}

StringArray Engine::ytBaseArgs() const
{
    StringArray a { tool ("yt-dlp").getFullPathName(), "--no-playlist", "--encoding", "utf-8", "--no-warnings" };
    auto ff = tool ("ffmpeg");
    if (ff.existsAsFile()) a.addArray ({ "--ffmpeg-location", ff.getFullPathName() });
    auto deno = tool ("deno");
    if (deno.existsAsFile()) a.addArray ({ "--js-runtimes", "deno:" + deno.getFullPathName() });
    return a;
}

bool Engine::fetchFile (const String& url, const File& dest, const String& label)
{
    int code = 0;
    auto opts = URL::InputStreamOptions (URL::ParameterHandling::inAddress)
                    .withConnectionTimeoutMs (20000)
                    .withNumRedirectsToFollow (10)
                    .withStatusCode (&code);
    auto in = URL (url).createInputStream (opts);
    if (in == nullptr || code >= 400) return false;
    const auto total = in->getTotalLength();
    TemporaryFile tmp (dest);
    {
        FileOutputStream os (tmp.getFile());
        if (! os.openedOk()) return false;
        HeapBlock<char> buf (1 << 16);
        int64 got = 0, lastShown = -1;
        for (;;)
        {
            if (cancel) return false;
            const int n = in->read (buf, 1 << 16);
            if (n <= 0) break;
            os.write (buf, (size_t) n);
            got += n;
            const int64 mb = got >> 20;
            if (mb != lastShown)
            {
                lastShown = mb;
                const float f = total > 0 ? (float) got / (float) total : 0.0f;
                setStatus ("first-time setup: " + label + (total > 0 ? " " + String ((int) (f * 100)) + "%"
                                                                   : " " + String (mb) + " MB"), f);
            }
        }
        os.flush();
        if (got < 1024) return false;
    }
    return tmp.overwriteTargetFileWithTemporary();
}

static bool extractFromZip (const File& zip, const String& suffix, const File& dest)
{
    ZipFile z (zip);
    for (int i = 0; i < z.getNumEntries(); ++i)
    {
        auto* e = z.getEntry (i);
        if (e->filename.replaceCharacter ('\\', '/').endsWithIgnoreCase (suffix))
        {
            std::unique_ptr<InputStream> s (z.createStreamForEntry (i));
            if (s == nullptr) return false;
            dest.deleteFile();
            FileOutputStream os (dest);
            if (! os.openedOk()) return false;
            os.writeFromInputStream (*s, -1);
            return true;
        }
    }
    return false;
}

bool Engine::ensureTools()
{
   #if JUCE_WINDOWS
    binDir.createDirectory();
    struct T { const char* name; const char* url; const char* zipSuffix; bool required; const char* label; };
    const T list[] = {
        { "yt-dlp", "https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe", nullptr, true, "yt-dlp" },
        { "ffmpeg", "https://github.com/yt-dlp/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-win64-gpl.zip",
          "bin/ffmpeg.exe", true, "ffmpeg (~150 MB, only once)" },
        { "deno", "https://github.com/denoland/deno/releases/latest/download/deno-x86_64-pc-windows-msvc.zip",
          "deno.exe", false, "deno" },
    };
    for (auto& t : list)
    {
        auto dest = tool (t.name);
        if (dest.existsAsFile()) continue;
        bool ok;
        if (t.zipSuffix != nullptr)
        {
            auto zip = binDir.getChildFile (String (t.name) + "_download.zip");
            ok = fetchFile (t.url, zip, t.label) && extractFromZip (zip, t.zipSuffix, dest);
            zip.deleteFile();
        }
        else
            ok = fetchFile (t.url, dest, t.label);

        if (! ok && t.required)
        {
            setStatus (String ("error: could not download ") + t.name + " - check your internet", 0, true);
            return false;
        }
    }
    return true;
   #else
    if (! tool ("yt-dlp").existsAsFile() || ! tool ("ffmpeg").existsAsFile())
    {
        setStatus ("error: yt-dlp / ffmpeg not found in PATH", 0, true);
        return false;
    }
    return true;
   #endif
}

void Engine::updateTools (bool redownload)
{
    {
        const ScopedLock sl (lock);
        if (busy) return;
        busy = true;
    }
    jobs.addJob ([this, redownload]
    {
        if (redownload)
            for (auto n : { "yt-dlp", "ffmpeg", "deno" }) tool (n).deleteFile();
        if (ensureTools())
        {
            setStatus ("updating yt-dlp...", 0.5f);
            auto r = runProc ({ tool ("yt-dlp").getFullPathName(), "-U" });
            setStatus (r.code == 0 ? "tools up to date ok" : "yt-dlp update: " + r.lastError, 1.0f, r.code != 0);
        }
        const ScopedLock sl (lock);
        busy = false;
    });
}

Engine::ProcResult Engine::runProc (const StringArray& args, std::function<void (const String&)> onLine)
{
    ProcResult res;
    ChildProcess p;
    if (! p.start (args, ChildProcess::wantStdOut | ChildProcess::wantStdErr))
    {
        res.lastError = "could not start " + File (args[0]).getFileName();
        return res;
    }
    MemoryBlock pending;
    auto flushLine = [&] (const char* d, size_t n)
    {
        auto line = String::fromUTF8 (d, (int) n).trimEnd();
        if (line.isEmpty()) return;
        res.lines.add (line);
        if (line.startsWith ("ERROR:")) res.lastError = line.fromFirstOccurrenceOf ("ERROR:", false, false).trim();
        if (onLine) onLine (line);
    };
    char buf[64];
    for (;;)
    {
        if (cancel) { p.kill(); return res; }
        const int n = p.readProcessOutput (buf, sizeof (buf));
        if (n > 0)
        {
            pending.append (buf, (size_t) n);
            for (;;)
            {
                auto* d = static_cast<const char*> (pending.getData());
                const size_t sz = pending.getSize();
                size_t i = 0;
                while (i < sz && d[i] != '\n' && d[i] != '\r') ++i;
                if (i == sz) break;
                flushLine (d, i);
                pending.removeSection (0, i + 1);
            }
        }
        else
        {
            if (! p.isRunning()) break;
            Thread::sleep (15);
        }
    }
    if (pending.getSize() > 0) flushLine (static_cast<const char*> (pending.getData()), pending.getSize());
    res.code = (int) p.getExitCode();
    if (res.code != 0 && res.lastError.isEmpty() && res.lines.size() > 0)
        res.lastError = res.lines[res.lines.size() - 1];
    return res;
}

bool Engine::ffmpegConvert (const File& in, const File& out, const String& f, String& err)
{
    // ffmpeg'e ASCII geçici yol ver, sonra gerçek (Türkçe karakterli olabilen) isme taşı
    auto tmp = File::getSpecialLocation (File::tempDirectory)
                   .getChildFile ("ts_" + String::toHexString (Random::getSystemRandom().nextInt64()) + "." + formatInfo (f).ext);
    StringArray a { tool ("ffmpeg").getFullPathName(), "-y", "-v", "error", "-i", in.getFullPathName(),
                    "-vn", "-ac", "2", "-ar", "44100" };
    a.addArray (codecArgs (f));
    a.add (tmp.getFullPathName());
    auto r = runProc (a);
    if (r.code != 0 || ! tmp.existsAsFile())
    {
        err = "ffmpeg: " + (r.lastError.isNotEmpty() ? r.lastError : String ("conversion failed"));
        tmp.deleteFile();
        return false;
    }
    out.deleteFile();
    if (! tmp.moveFileTo (out) && ! (tmp.copyFileTo (out) && tmp.deleteFile()))
    {
        err = "could not write " + out.getFileName();
        return false;
    }
    return true;
}

BufferPtr Engine::decodeToBuffer (const File& in, String& err)
{
    auto tmp = File::getSpecialLocation (File::tempDirectory)
                   .getChildFile ("ts_dec_" + String::toHexString (Random::getSystemRandom().nextInt64()) + ".wav");
    auto r = runProc ({ tool ("ffmpeg").getFullPathName(), "-y", "-v", "error", "-i", in.getFullPathName(),
                        "-vn", "-ac", "2", "-ar", "44100", "-c:a", "pcm_f32le", tmp.getFullPathName() });
    if (r.code != 0) { err = "ffmpeg: " + r.lastError; tmp.deleteFile(); return {}; }

    AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (tmp));
    if (reader == nullptr) { err = "could not read audio"; tmp.deleteFile(); return {}; }
    auto b = std::make_shared<Buffer> (2, (int) reader->lengthInSamples);
    reader->read (b.get(), 0, (int) reader->lengthInSamples, 0, true, true);
    reader.reset();
    tmp.deleteFile();
    return b;
}

bool Engine::writeBuffer (const Buffer& b, const File& dest, const String& f, String& err)
{
    auto tmp = File::getSpecialLocation (File::tempDirectory)
                   .getChildFile ("ts_w_" + String::toHexString (Random::getSystemRandom().nextInt64()) + ".wav");
    {
        WavAudioFormat wav;
        std::unique_ptr<OutputStream> os = std::make_unique<FileOutputStream> (tmp);
        auto w = wav.createWriterFor (os, AudioFormatWriterOptions()
                                              .withSampleRate (kWorkRate)
                                              .withNumChannels (2)
                                              .withBitsPerSample (32)
                                              .withSampleFormat (AudioFormatWriterOptions::SampleFormat::floatingPoint));
        if (w == nullptr) { err = "could not create wav"; return false; }
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }
    const bool ok = ffmpegConvert (tmp, dest, f, err);
    tmp.deleteFile();
    return ok;
}

// ───────────── indirme / yükleme ─────────────
void Engine::startDownload (const String& urlIn)
{
    auto url = urlIn.trim();
    String f;
    {
        const ScopedLock sl (lock);
        if (busy) return;
        if (url.isEmpty()) { status = "paste a youtube / soundcloud link first"; statusErr = true; return; }
        busy = true;
        progress = 0;
        f = fmt;
    }
    if (! url.startsWith ("http") && ! url.startsWith ("file:")) url = "https://" + url;
    jobs.addJob ([this, url, f] { downloadJob (url, f); });
}

void Engine::loadEntry (const String& key)
{
    String f;
    {
        const ScopedLock sl (lock);
        if (busy) return;
        busy = true;
        f = fmt;
    }
    auto e = lib->get (key);
    if (! e.isObject()) { const ScopedLock sl (lock); busy = false; return; }
    if (! e["files"].hasProperty (Identifier (f)))
        if (auto* fo = e["files"].getDynamicObject())
            if (fo->getProperties().size() > 0) f = fo->getProperties().getName (0).toString();
    jobs.addJob ([this, e, f] { loadJob (e, f, "loaded from your library."); });
}

void Engine::loadJob (var e, String f, String msg)
{
    setStatus ("loading from disk...", 0.5f);
    String err;
    auto b = decodeToBuffer (File (e["files"][Identifier (f)].toString()), err);
    if (b == nullptr) setStatus ("error: " + err, 0, true);
    else
    {
        setLoaded (e, f, b);
        setStatus (msg, 1.0f);
    }
    const ScopedLock sl (lock);
    busy = false;
}

void Engine::downloadJob (String url, String f)
{
    auto finish = [this] { const ScopedLock sl (lock); busy = false; };
    auto fail = [&] (const String& m) { setStatus ("error: " + m, 0, true); finish(); };

    setStatus ("checking tools...", 0.02f);
    if (! ensureTools()) { finish(); return; }

    setStatus ("resolving link...", 0.05f);
    auto args = ytBaseArgs();
    if (url.startsWith ("file:")) args.add ("--enable-file-urls");
    args.addArray ({ "--print", "%(extractor_key)s|||%(id)s|||%(webpage_url)s|||%(uploader)s|||%(title)s", url });
    auto r = runProc (args);
    String info;
    for (auto& l : r.lines) if (l.contains ("|||")) info = l;
    if (r.code != 0 || info.isEmpty())
        return fail (r.lastError.isNotEmpty() ? r.lastError : "could not read this link");

    StringArray parts;
    for (String rest = info;;)
    {
        const int i = rest.indexOf ("|||");
        if (i < 0 || parts.size() == 4) { parts.add (rest); break; }
        parts.add (rest.substring (0, i));
        rest = rest.substring (i + 3);
    }
    while (parts.size() < 5) parts.add ({});
    const String id = parts[1], title = parts[4].isNotEmpty() && parts[4] != "NA" ? parts[4] : String ("sample");
    const String key = (parts[0] + "_" + id).toLowerCase();

    auto e = lib->get (key);
    if (e.isObject() && e["files"].hasProperty (Identifier (f)))
    {
        loadJob (e, f, "already in your library - loaded from disk.");
        return;
    }

    auto tmp = File::getSpecialLocation (File::tempDirectory)
                   .getChildFile ("tubesampler_" + String::toHexString (Random::getSystemRandom().nextInt64()));
    tmp.createDirectory();
    File src;
    if (e.isObject())
        for (auto w : { "wav", "wav16" })
            if (e["files"].hasProperty (w)) { src = File (e["files"][w].toString()); break; }

    if (! src.existsAsFile())
    {
        args = ytBaseArgs();
        if (url.startsWith ("file:")) args.add ("--enable-file-urls");
        args.addArray ({ "-f", "bestaudio/best", "--newline",
                         "--progress-template", "download:TSPROG %(progress.downloaded_bytes)s %(progress.total_bytes)s %(progress.total_bytes_estimate)s",
                         "-o", tmp.getChildFile ("src.%(ext)s").getFullPathName(), url });
        r = runProc (args, [this] (const String& line)
        {
            if (! line.startsWith ("TSPROG")) return;
            auto t = StringArray::fromTokens (line, " ", "");
            const double got = t[1].getDoubleValue();
            double tot = t[2].getDoubleValue();
            if (tot <= 0) tot = t[3].getDoubleValue();
            if (tot > 0)
            {
                const float fr = (float) jlimit (0.0, 1.0, got / tot);
                setStatus ("downloading " + String ((int) (fr * 100)) + "%", 0.08f + 0.7f * fr);
            }
        });
        for (auto& c : tmp.findChildFiles (File::findFiles, false, "src.*"))
            if (! c.getFileName().endsWith (".part") && ! c.getFileName().endsWith (".ytdl")) src = c;
        if (r.code != 0 || ! src.existsAsFile())
        {
            tmp.deleteRecursively();
            return fail (r.lastError.isNotEmpty() ? r.lastError : "download failed");
        }
    }

    setStatus ("converting...", 0.8f);
    const String stem = safeName (title) + " [" + id + "]" + (f == "wav16" ? " 16bit" : "");
    const File out = lib->root.getChildFile (stem + "." + formatInfo (f).ext);
    String err;
    if (! ffmpegConvert (src, out, f, err)) { tmp.deleteRecursively(); return fail (err); }
    auto audio = decodeToBuffer (out, err);
    tmp.deleteRecursively();
    if (audio == nullptr) return fail (err);

    if (! e.isObject())
    {
        e = var (new DynamicObject());
        setProp (e, "key", key);
        setProp (e, "title", title);
        setProp (e, "uploader", parts[3] == "NA" ? String() : parts[3]);
        setProp (e, "url", parts[2].isNotEmpty() && parts[2] != "NA" ? parts[2] : url);
        setProp (e, "files", var (new DynamicObject()));
        setProp (e, "added", Time::currentTimeMillis() / 1000.0);
    }
    if (! e["files"].isObject()) setProp (e, "files", var (new DynamicObject()));
    e["files"].getDynamicObject()->setProperty (Identifier (f), out.getFullPathName());
    setProp (e, "duration", audio->getNumSamples() / kWorkRate);
    if (! e.hasProperty ("bpm"))
    {
        setStatus ("analysing bpm / key...", 0.9f);
        auto a = analyse (*audio, kWorkRate);
        setProp (e, "bpm", a.bpm);
        setProp (e, "bpm_conf", a.bpmConf);
        setProp (e, "key_pc", a.keyPc);
        setProp (e, "key_mode", a.minor ? "minor" : "major");
        setProp (e, "key_conf", a.keyConf);
    }
    lib->put (key, e);
    setLoaded (e, f, audio);
    setStatus ("downloaded ok saved to your library.", 1.0f);
    finish();
}

void Engine::setLoaded (const var& e, const String& f, BufferPtr audio)
{
    playing = false;
    {
        const ScopedLock sl (lock);
        entry = e;
        srcFmt = f;
        base = rendered = audio;
        undoStack.clear();
        edited = false;
        semis = 0; speed = 1.0; gain = 1.0f;
        ++baseVer;
        doneVer = ++wantVer;
        pitchCache = {};
        lastExport = { -1, {} };
        peakData = peaks (*audio, 300);
        ++peaksSerial;
    }
    selA = selB = -1.0f;
    swapRendered (audio);
    seek (0);
}

// ───────────── düzenleme + render ─────────────
bool Engine::isDefault() const
{
    return ! edited && semis == 0 && speed == 1.0 && std::abs (gain - 1.0f) < 1e-6f;
}

void Engine::applyEdit (std::function<Buffer (const Buffer&)> fn)
{
    {
        const ScopedLock sl (lock);
        if (base == nullptr || base->getNumSamples() < 2) return;
        undoStack.push_back ({ base, edited });
        if (undoStack.size() > 25) undoStack.erase (undoStack.begin());
        base = std::make_shared<Buffer> (fn (*base));
        edited = true;
        ++baseVer;
        ++wantVer;
    }
    selA = selB = -1.0f;
    scheduleRender();
}

void Engine::trim (float a, float b)
{
    applyEdit ([a, b] (const Buffer& in)
    {
        const int n = in.getNumSamples();
        const int s = jlimit (0, n - 1, (int) (a * n)), e = jlimit (s + 1, n, (int) (b * n));
        Buffer out (in.getNumChannels(), e - s);
        for (int c = 0; c < in.getNumChannels(); ++c) out.copyFrom (c, 0, in, c, s, e - s);
        return out;
    });
}

void Engine::reverse()
{
    applyEdit ([] (const Buffer& in)
    {
        Buffer out (in);
        out.reverse (0, out.getNumSamples());
        return out;
    });
}

void Engine::fadeIn()
{
    applyEdit ([] (const Buffer& in)
    {
        Buffer out (in);
        const int n = jmin ((int) (0.5 * kWorkRate), out.getNumSamples() / 2);
        out.applyGainRamp (0, n, 0.0f, 1.0f);
        return out;
    });
}

void Engine::fadeOut()
{
    applyEdit ([] (const Buffer& in)
    {
        Buffer out (in);
        const int n = jmin ((int) (0.5 * kWorkRate), out.getNumSamples() / 2);
        out.applyGainRamp (out.getNumSamples() - n, n, 1.0f, 0.0f);
        return out;
    });
}

void Engine::normalize()
{
    applyEdit ([] (const Buffer& in)
    {
        Buffer out (in);
        const float mx = out.getMagnitude (0, out.getNumSamples());
        if (mx > 0) out.applyGain (Decibels::decibelsToGain (-0.3f) / mx);
        return out;
    });
}

void Engine::undo()
{
    {
        const ScopedLock sl (lock);
        if (undoStack.empty()) return;
        base = undoStack.back().base;
        edited = undoStack.back().edited;
        undoStack.pop_back();
        ++baseVer;
        ++wantVer;
    }
    selA = selB = -1.0f;
    scheduleRender();
}

void Engine::setPitch (int s)    { { const ScopedLock sl (lock); if (semis == s) return; semis = s; ++wantVer; } scheduleRender(); }
void Engine::setSpeed (double s) { { const ScopedLock sl (lock); if (speed == s) return; speed = s; ++wantVer; } scheduleRender(); }
void Engine::setGain (float g)   { { const ScopedLock sl (lock); if (gain == g) return; gain = g; ++wantVer; } scheduleRender(); }

BufferPtr Engine::renderNow (BufferPtr b, int st, double sp, float g, int bv)
{
    BufferPtr cur = b;
    if (st != 0)
    {
        BufferPtr cached;
        {
            const ScopedLock sl (lock);
            if (pitchCache.ver == bv && pitchCache.semis == st) cached = pitchCache.buf;
        }
        if (cached == nullptr)
        {
            auto p = std::make_shared<Buffer> (b->getNumChannels(), b->getNumSamples());
            std::vector<float> tmp;
            for (int c = 0; c < b->getNumChannels(); ++c)
            {
                pitchShift (b->getReadPointer (c), b->getNumSamples(), st, tmp);
                p->copyFrom (c, 0, tmp.data(), b->getNumSamples());
            }
            cached = p;
            const ScopedLock sl (lock);
            pitchCache = { bv, st, cached };
        }
        cur = cached;
    }
    if (sp != 1.0)
    {
        std::vector<float> tmp;
        changeSpeed (cur->getReadPointer (0), cur->getNumSamples(), sp, tmp);
        auto p = std::make_shared<Buffer> (cur->getNumChannels(), (int) tmp.size());
        for (int c = 0; c < cur->getNumChannels(); ++c)
        {
            if (c > 0) changeSpeed (cur->getReadPointer (c), cur->getNumSamples(), sp, tmp);
            p->copyFrom (c, 0, tmp.data(), p->getNumSamples());
        }
        cur = p;
    }
    if (std::abs (g - 1.0f) > 1e-6f)
    {
        auto p = std::make_shared<Buffer> (*cur);
        p->applyGain (g);
        cur = p;
    }
    return cur;
}

void Engine::scheduleRender()
{
    BufferPtr b;
    int st = 0, v = 0, bv = 0;
    double sp = 1.0;
    float g = 1.0f;
    bool def = false;
    {
        const ScopedLock sl (lock);
        if (base == nullptr) return;
        b = base;
        def = isDefault();
        if (def)
        {
            rendered = base;
            doneVer = wantVer;
            peakData = peaks (*base, 300);
            ++peaksSerial;
        }
        else
        {
            st = semis; sp = speed; g = gain; v = wantVer; bv = baseVer;
            status = st != 0 ? "pitch shifting..." : "processing...";
            statusErr = false;
        }
    }
    if (def) { swapRendered (b); return; }
    renderPool.addJob ([this, b, st, sp, g, v, bv]
    {
        { const ScopedLock sl (lock); if (v != wantVer) return; }
        auto r = renderNow (b, st, sp, g, bv);
        {
            const ScopedLock sl (lock);
            if (v != wantVer) return;
            rendered = r;
            doneVer = v;
            peakData = peaks (*r, 300);
            ++peaksSerial;
            status = "ready - drag it into fl studio.";
        }
        swapRendered (r);
    });
}

void Engine::swapRendered (BufferPtr r)
{
    BufferPtr old;
    {
        const SpinLock::ScopedLockType sl (playLock);
        const double frac = (playBuf != nullptr && playBuf->getNumSamples() > 0) ? playPos / playBuf->getNumSamples() : 0.0;
        old = playBuf;
        playBuf = r;
        playPos = r != nullptr ? frac * r->getNumSamples() : 0.0;
    }
    // eski buffer kilit dışında serbest kalır (audio thread'de değil)
}

String Engine::prepareDragFile()
{
    var e;
    String f;
    BufferPtr b, r;
    int st = 0, v = 0, bv = 0, tagSemis = 0;
    double sp = 1, tagSpeed = 1;
    float g = 1;
    {
        const ScopedLock sl (lock);
        if (! entry.isObject()) { status = "load a sample first"; statusErr = true; return {}; }
        tagSemis = semis; tagSpeed = speed;
        if (isDefault()) return entry["files"][Identifier (srcFmt)].toString();
        e = entry; f = srcFmt;
        if (doneVer == wantVer) r = rendered;
        else { b = base; st = semis; sp = speed; g = gain; v = wantVer; bv = baseVer; }
        if (lastExport.first == wantVer && doneVer == wantVer && File (lastExport.second).existsAsFile())
            return lastExport.second;
    }
    if (r == nullptr)
    {
        r = renderNow (b, st, sp, g, bv);
        bool fresh = false;
        {
            const ScopedLock sl (lock);
            if (v == wantVer)
            {
                rendered = r; doneVer = v; fresh = true;
                peakData = peaks (*r, 300); ++peaksSerial;
            }
        }
        if (fresh) swapRendered (r);
    }
    StringArray tags;
    if (tagSemis != 0) tags.add ((tagSemis > 0 ? "+" : "") + String (tagSemis) + "st");
    if (tagSpeed != 1.0) tags.add (tagSpeed < 1.0 ? "half" : "double");
    const String stem = safeName (e["title"].toString()).substring (0, 60).trim() + " edit"
                        + (tags.isEmpty() ? String() : " " + tags.joinIntoString (" "));
    auto dest = uniqueFile (lib->edits, stem, formatInfo (f).ext);
    String err;
    if (! writeBuffer (*r, dest, f, err)) { setStatus ("error: " + err, 0, true); return {}; }
    {
        const ScopedLock sl (lock);
        lastExport = { doneVer, dest.getFullPathName() };
    }
    return dest.getFullPathName();
}

bool Engine::exportTo (const File& dest, String& err)
{
    BufferPtr r;
    String f;
    {
        const ScopedLock sl (lock);
        r = rendered; f = fmt;
    }
    if (r == nullptr) { err = "nothing loaded"; return false; }
    prepareDragFile(); // render güncel olsun
    { const ScopedLock sl (lock); r = rendered; }
    return writeBuffer (*r, dest, f, err);
}

Engine::Snapshot Engine::snapshot()
{
    const ScopedLock sl (lock);
    Snapshot s;
    s.status = status; s.error = statusErr; s.busy = busy; s.progress = progress;
    s.loaded = entry.isObject();
    if (s.loaded)
    {
        s.title = entry["title"].toString();
        s.url = entry["url"].toString();
        s.formatLabel = formatInfo (srcFmt).label;
        s.edited = ! isDefault();
        s.semis = semis; s.speed = speed; s.gain = gain;
        s.durationSec = rendered != nullptr ? rendered->getNumSamples() / kWorkRate : 0;
        s.bpm = (double) entry["bpm"] * speed;
        s.bpmConf = entry["bpm_conf"];
        s.keyConf = entry["key_conf"];
        s.keyPc = (((int) entry["key_pc"] + semis) % 12 + 12) % 12;
        s.minor = entry["key_mode"].toString() != "major";
    }
    s.peaksSerial = peaksSerial;
    return s;
}

std::vector<float> Engine::getPeaks() { const ScopedLock sl (lock); return peakData; }

// ───────────── çalma ─────────────
void Engine::prepare (double rate) { hostRate = rate > 0 ? rate : 44100.0; }

void Engine::seek (float frac)
{
    const SpinLock::ScopedLockType sl (playLock);
    if (playBuf != nullptr) playPos = jlimit (0.0f, 1.0f, frac) * (playBuf->getNumSamples() - 1);
    playFrac = frac;
}

void Engine::togglePlay()
{
    if (playing) { playing = false; return; }
    const float a = selA, b = selB, p = playFrac;
    if (a >= 0 && b > a && (p < a || p >= b)) seek (a);
    else if (p >= 0.999f) seek (0);
    playing = true;
}

void Engine::process (AudioBuffer<float>& out)
{
    if (! playing) return;
    const SpinLock::ScopedTryLockType tl (playLock);
    if (! tl.isLocked()) return;
    const Buffer* b = playBuf.get();
    if (b == nullptr || b->getNumSamples() < 4) return;

    const int n = b->getNumSamples();
    const double step = kWorkRate / hostRate;
    const float a = selA, sb = selB;
    const bool hasSel = a >= 0 && sb > a;
    const bool loop = looping;
    const double start = hasSel ? a * n : 0.0;
    const double end = (hasSel && loop) ? sb * (double) n : (double) n;
    const float* L = b->getReadPointer (0);
    const float* R = b->getReadPointer (b->getNumChannels() > 1 ? 1 : 0);

    for (int i = 0; i < out.getNumSamples(); ++i)
    {
        if (playPos >= end - 2)
        {
            if (loop) playPos = start;
            else { playing = false; playPos = start; break; }
        }
        const int idx = (int) playPos;
        const float t = (float) (playPos - idx);
        const float l = L[idx] + (L[idx + 1] - L[idx]) * t;
        const float r = R[idx] + (R[idx + 1] - R[idx]) * t;
        if (out.getNumChannels() == 1) out.addSample (0, i, 0.5f * (l + r));
        else { out.addSample (0, i, l); out.addSample (1, i, r); }
        playPos += step;
    }
    playFrac = (float) (playPos / n);
}
} // namespace ts
