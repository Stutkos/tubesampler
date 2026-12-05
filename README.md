# TubeSampler

YouTube / SoundCloud linkinden beat indir (wav 24 / wav 16 / mp3 320), BPM + key bul, düzenle, sürükleyip FL Studio'ya bırak. JUCE ile yazılmış VST3 + Standalone.

**İndir:** [Releases → latest](../../releases/tag/latest) → `TubeSampler-win64.zip` → içindeki `KUR.bat`.

Her `main` push'unda GitHub Actions Windows'ta derleyip `latest` release'i günceller.

## Özellikler
- wav 24-bit / wav 16-bit / mp3 320 indirme, kütüphane (aynı link tekrar indirilmez)
- Tüm parçadan BPM (half/double) ve key (camelot, relative, autotune notaları)
- FL'in o anki tempoyu gösterir (live bpm)
- loop, trim, reverse, fade in/out, normalize, undo, vol, pitch (tempo sabit), /2 x2 (kaset)
- Önizleme FL mixer'ından çalar; sürükle-bırak ile FL'e

## Yerelde derleme
```
cmake -B build -A x64
cmake --build build --config Release --target TubeSampler_VST3
```
