// Ton: Tonkopf, EA-XA, Strombänke, Soundbänke und Mischer gegen echte Spieldateien und die Zahlen aus
// Caliko06 (docs/re/sound.md, tools/re/ast.py, tools/re/abkbank.py).
//   NFSU_AUDIO_EXPORT=1  schreibt Hörproben nach .local/audio/ (neben .local/bin)
//   NFSU_AUDIO_LIVE=1    spielt drei Sekunden über DirectSound (sonst bleibt der Test stumm)
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "audio/device.h"
#include "audio/ea_xa.h"
#include "audio/game_sounds.h"
#include "audio/mixer.h"
#include "audio/pt_header.h"
#include "audio/song_titles.h"
#include "audio/sound_bank.h"
#include "audio/stream_bank.h"
#include "audio/wav.h"
#include "check.h"
#include "core/file.h"
#include "platform/os.h"

using namespace nfsu;
using namespace nfsu::audio;
using nfsu::test::check;

namespace {

bool env_set(const char* name) {
    const char* v = std::getenv(name);
    return v && *v && std::strcmp(v, "0") != 0;
}

std::string export_dir() {
    std::string dir = path_join(exe_directory(), "../audio");
    make_directory(dir);
    return dir;
}

std::string fmt(const char* f, double a, double b = 0, double c = 0, double d = 0) {
    char buf[256];
    std::snprintf(buf, sizeof(buf), f, a, b, c, d);
    return buf;
}

// Kennzahlen eines verschränkten Signals.
struct SignalStats {
    double rms = 0;
    int peak = 0;
    double smooth = 0;       // mittlerer Abstand benachbarter Proben / RMS (Rauschen ~1,4, Musik klein)
    double correlation = 0;  // L/R-Korrelation (nur Stereo)
};

SignalStats stats(const std::vector<int16_t>& s, int channels) {
    SignalStats r;
    const size_t frames = s.size() / channels;
    if (frames < 2) return r;
    double sum2 = 0, diff = 0, lr = 0, l2 = 0, r2 = 0;
    for (size_t i = 0; i < frames; ++i) {
        for (int c = 0; c < channels; ++c) {
            const int v = s[i * channels + c];
            sum2 += double(v) * v;
            r.peak = (std::max)(r.peak, std::abs(v));
            if (i) diff += std::abs(v - s[(i - 1) * channels + c]);
        }
        if (channels == 2) {
            const double a = s[i * 2], b = s[i * 2 + 1];
            lr += a * b;
            l2 += a * a;
            r2 += b * b;
        }
    }
    r.rms = std::sqrt(sum2 / double(s.size()));
    r.smooth = r.rms > 0 ? diff / double(s.size()) / r.rms : 0;
    if (channels == 2 && l2 > 0 && r2 > 0) r.correlation = lr / std::sqrt(l2 * r2);
    return r;
}

std::vector<int16_t> decode_all(StreamBank& bank, size_t index, uint64_t& clipped) {
    StreamDecoder dec(bank.data(), bank.stream(index));
    std::vector<int16_t> out(size_t(dec.length()) * dec.channels() + 4096 * dec.channels());
    size_t frames = 0;
    for (;;) {
        const size_t n = dec.read(out.data() + frames * dec.channels(), 4096);
        if (!n) break;
        frames += n;
        if ((frames + 4096) * dec.channels() > out.size()) out.resize((frames + 4096) * dec.channels());
    }
    out.resize(frames * dec.channels());
    clipped = dec.clipped();
    return out;
}

void find_files(const std::string& dir, const char* ext, std::vector<std::string>& out) {
    for (const DirEntry& entry : list_directory(dir)) {
        const std::string& name = entry.name;
        const std::string full = path_join(dir, name);
        if (entry.is_dir) {
            find_files(full, ext, out);
        } else if (name.size() > 4 && _stricmp(name.c_str() + name.size() - 4, ext) == 0) {
            out.push_back(full);
        }
    }
}

}  // namespace

NFSU_TEST(audio_pt_header) {
    // Vorgaben aus SNDI_patchtohdr 0x655b80: 22050 Hz, ein Kanal, Codec 10.
    const uint8_t a[] = {'P', 'T', 0, 0, 0x06, 1, 0x65, 0xFD, 0x80, 1, 2, 0x85, 3, 0x0a, 0x14, 0xed, 0xFF};
    const SoundHeader h = parse_pt_header(ByteView(a, sizeof(a)), 0);
    check(h.rate == 22050 && h.channels == 1 && h.codec == 10, "PT: Vorgaben 22050 Hz, 1 Kanal, Codec 10");
    check(h.version == 2 && h.sample_count == 0x0a14ed, "PT: Version 2, 660717 Proben (Musikstrom 0)");
    // Füllbyte 0xFC, Rate 44100 als 2 Byte (im Spiel u16), lange Länge 0xFF + 4 Byte.
    const uint8_t b[] = {'P', 'T', 0, 0, 0xFC, 0x84, 2, 0xac, 0x44, 0x98, 0xFF, 0,
                         0,   0,   2, 9, 9,    0x82, 1, 2,    0xA0, 1,    8,    0xFF};
    const SoundHeader g = parse_pt_header(ByteView(b, sizeof(b)), 0);
    check(g.rate == 44100 && g.channels == 2 && g.codec == 8,
          "PT: 44100 Hz, 2 Kanäle, Codec 8, langer Tag übersprungen");
    bool threw = false;
    const uint8_t c[] = {'P', 'T', 0, 0, 0x85, 3, 0x01};
    try {
        parse_pt_header(ByteView(c, sizeof(c)), 0);
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "PT: abgeschnittener Kopf wirft");
}

NFSU_TEST(audio_ea_xa_frames) {
    // Rahmen mit Faktor 0 und Verschiebung 12: jede Probe ist das Nibble selbst (Tabelle 0x6eac38).
    uint8_t f0[15] = {0x0C};
    for (int i = 1; i < 15; ++i) f0[i] = 0x1F;  // +1, -1, +1, -1 ...
    // Rohrahmen: Verlauf 100/50, Proben 0..27 * 10.
    uint8_t raw[61] = {0xEE, 0, 100, 0, 50};
    for (int i = 0; i < 28; ++i) {
        raw[5 + 2 * i] = static_cast<uint8_t>((i * 10) >> 8);
        raw[6 + 2 * i] = static_cast<uint8_t>(i * 10);
    }
    // Danach Faktor 1 (0.9375 * letzte), Verschiebung 12, Nibbles 0: 100 * 0.9375 = 93.75 -> 93.
    uint8_t f1[15] = {0x1C};
    std::vector<uint8_t> all(f0, f0 + 15);
    all.insert(all.end(), raw, raw + 61);
    all.insert(all.end(), f1, f1 + 15);
    EaXaDecoder dec;
    int16_t out[84];
    const size_t used = dec.decode(ByteView(all.data(), all.size()), 0, 84, out, 1);
    check(used == 15 + 61 + 15, "EA-XA: Rahmen 15 Byte, Rohrahmen 61 Byte");
    check(out[0] == 1 && out[1] == -1 && out[27] == -1, "EA-XA: Nibbles mit Vorzeichen, oberes zuerst");
    check(out[28] == 0 && out[29] == 10 && out[53] == 250, "EA-XA: Rohproben big-endian");
    // 0x65fad0: Proben 26/27 des Rohrahmens sind der gespeicherte Verlauf (vorletzte, letzte).
    check(out[54] == 50 && out[55] == 100, "EA-XA: Rohrahmen endet mit dem Verlauf (50, 100)");
    check(out[56] == 93 && out[57] == 87, "EA-XA: Verlauf aus dem Rohrahmen (100 * 0.9375 = 93.75)");
    // Ein Faktorindex über 3 würde die Nachbartabelle lesen: wird abgelehnt.
    uint8_t bad[15] = {0x4C};
    bool threw = false;
    try {
        EaXaDecoder d2;
        d2.decode(ByteView(bad, 15), 0, 28, out, 1);
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "EA-XA: Faktorindex 4 wirft");
}

NFSU_TEST_DATA(audio_stream_banks) {
    struct Expect {
        std::string path;
        size_t streams;
        uint32_t rate;
    };
    // Stromzahlen: Caliko06 sound.md Abschnitt "Answer" (Musik 27, Stereo-Umgebung 320, Mono 102,
    // Sonderströme 33, Sprache 277). Raten: Abschnitt 1 (Umgebung und Sonderströme 24 kHz, sonst 22050).
    const std::vector<Expect> files = {
        {music_bank_path(game_dir), 27, 22050},
        {ambience_stereo_path(game_dir), 320, 24000},
        {ambience_mono_path(game_dir), 102, 24000},
        {special_stream_path(game_dir), 33, 24000},
        {speech_bank_path(game_dir, "German"), 277, 22050},
    };
    for (const Expect& e : files) {
        if (!file_exists(e.path)) {
            check(false, "Datei fehlt: " + e.path);
            continue;
        }
        StreamBank bank(e.path);
        const size_t n = bank.count();
        size_t covered = bank.padding_bytes(), bad_len = 0, bad_scc = 0, bad_codec = 0, bad_rate = 0;
        double seconds = 0;
        for (size_t i = 0; i < n; ++i) {
            const StreamInfo& s = bank.stream(i);
            covered += s.size;
            seconds += s.seconds();
            if (s.block_samples != s.header.sample_count) ++bad_len;
            if (s.scc_value != s.block_count) ++bad_scc;
            if (s.header.codec != 10 || s.header.version != 2) ++bad_codec;
            if (s.header.rate != e.rate) ++bad_rate;
        }
        const std::string name = e.path.substr(e.path.find_last_of("\\/") + 1);
        check(n == e.streams, name + ": " + std::to_string(n) + " Ströme (erwartet " + std::to_string(e.streams) + ")");
        check(covered == bank.data().size, name + ": Ströme und Nullfüllung decken alle Bytes ab");
        check(bad_len == 0, name + ": Summe der SCDl-Proben = Tag 0x85 (" + std::to_string(bad_len) + " falsch)");
        check(bad_scc == 0, name + ": SCCl = Zahl der SCDl (gemessen, " + std::to_string(bad_scc) + " falsch)");
        check(bad_codec == 0, name + ": alle EA-XA (Codec 10), Version 2");
        check(bad_rate == 0, name + ": alle " + std::to_string(e.rate) + " Hz");
        if (e.streams == 27) {
            check(seconds / 60 > 96.5 && seconds / 60 < 97.5, fmt("Musik: %.1f min (Caliko06: 97 min)", seconds / 60));
            check(std::fabs(bank.stream(0).seconds() - 30) < 0.5,
                  fmt("Musik: Strom 0 dauert %.2f s (Caliko06: 30 s)", bank.stream(0).seconds()));
        }
    }
}

NFSU_TEST_DATA(audio_strmbank_directory) {
    // Verzeichnis in den STRMBANK-Modulen: u32 Anzahl, dann je Strom {1, Offset in der .ast, 0}.
    // Sprache: bei +0x1d0 (Caliko06 sound.md Abschnitt 6, dort für Englisch). Musik: bei +0x1e0 (gemessen).
    struct Dir {
        const char* abk;
        std::string ast;
        size_t at;
    };
    const std::string sb = path_join(path_join(game_dir, "Sound"), "STRMBANK");
    const std::vector<Dir> dirs = {
        {"STRM_German_Speech_MB.abk", speech_bank_path(game_dir, "German"), 0x1d0},
        {"STRM_Music_UG0_MB.abk", music_bank_path(game_dir), 0x1e0},
    };
    for (const Dir& d : dirs) {
        const std::vector<uint8_t> abk = read_file(path_join(sb, d.abk));
        const ByteView v(abk.data(), abk.size());
        StreamBank bank(d.ast);
        const uint32_t n = v.read<uint32_t>(d.at);
        size_t bad = 0;
        for (uint32_t i = 0; i < n && i < bank.count(); ++i) {
            if (v.read<uint32_t>(d.at + 4 + 12 * i) != 1 || v.read<uint32_t>(d.at + 12 + 12 * i) != 0 ||
                v.read<uint32_t>(d.at + 8 + 12 * i) != bank.stream(i).offset)
                ++bad;
        }
        check(n == bank.count() && bad == 0, std::string(d.abk) + ": " + std::to_string(n) +
                                                 " Einträge, Offsets = SCHl-Positionen (" + std::to_string(bad) +
                                                 " falsch)");
    }
}

NFSU_TEST_DATA(audio_music_decode) {
    StreamBank bank(music_bank_path(game_dir));
    // Strom 0 (30 s, außerhalb der Liederliste) und das erste Menülied (Lied 19 = Strom 20).
    for (size_t index : {size_t(0), size_t(song_stream_index(kFirstMenuSong))}) {
        uint64_t clipped = 0;
        const std::vector<int16_t> pcm = decode_all(bank, index, clipped);
        const StreamInfo& s = bank.stream(index);
        const size_t frames = pcm.size() / 2;
        const SignalStats st = stats(pcm, 2);
        const std::string name = "Musik Strom " + std::to_string(index);
        check(frames == s.header.sample_count, name + ": " + std::to_string(frames) + " Proben = Tag 0x85");
        // Gemessen: Strom 0 hat 0, Strom 20 wenige begrenzte Proben (EA hat laut gemischt).
        const double clip_ratio = double(clipped) / double(pcm.size());
        check(clip_ratio < 1e-4, name + fmt(": %.0f begrenzte Proben (Anteil %.2e)", double(clipped), clip_ratio));
        check(st.rms > 500, name + fmt(": RMS %.0f, Spitze %.0f", st.rms, st.peak));
        // Falsch dekodiert wäre das Signal Rauschen: kaum L/R-Korrelation, Glätte nahe 1,4.
        check(st.correlation > 0.5, name + fmt(": L/R-Korrelation %.3f", st.correlation));
        check(st.smooth < 0.5, name + fmt(": Glätte %.3f (Rauschen ~1.4)", st.smooth));
        if (env_set("NFSU_AUDIO_EXPORT")) {
            const std::string wav = path_join(export_dir(), "music_" + std::to_string(index) + ".wav");
            write_wav(wav, s.header.rate, 2, pcm.data(), frames);
            check(true, "geschrieben: " + wav);
        }
    }
}

NFSU_TEST_DATA(audio_sound_banks) {
    std::vector<std::string> files;
    find_files(path_join(game_dir, "Sound"), ".abk", files);
    // 106 Dateien, 94 mit Bank (Caliko06 sound.md Abschnitt 1). Er zählt 469 Proben, weil seine Platztabelle bei
    // +0x10 beginnt; ab +0x14 (sound_bank.cpp) sind es je Bank eine mehr: 563 Proben, 8,7 min.
    check(files.size() == 106, "Soundbänke: " + std::to_string(files.size()) + " .abk (erwartet 106)");
    size_t with_bank = 0, samples = 0, bad = 0, looped = 0;
    std::map<int, size_t> codecs;
    double seconds = 0;
    uint64_t clipped = 0, ea_samples = 0;
    for (const std::string& f : files) {
        const SoundBank b = SoundBank::load(f);
        with_bank += b.has_bank();
        for (const BankSample& s : b.samples()) {
            ++samples;
            ++codecs[s.header.codec];
            seconds += double(s.header.sample_count) / s.header.rate;
            const PcmSound p = b.decode(s);
            if (p.frames() != s.header.sample_count) ++bad;
            looped += p.looped;
            if (s.header.codec == 10) {
                clipped += b.last_clipped();
                ea_samples += p.samples.size();
            }
        }
    }
    check(with_bank == 94, "Soundbänke: " + std::to_string(with_bank) + " mit BNKl (erwartet 94)");
    check(samples == 563, "Soundbänke: " + std::to_string(samples) + " Proben (erwartet 563)");
    check(seconds / 60 > 8.7 && seconds / 60 < 8.8, fmt("Soundbänke: %.2f min (gemessen 8,74)", seconds / 60));
    check(bad == 0, "Soundbänke: jede Probe dekodiert mit Länge = Tag 0x85 (" + std::to_string(bad) + " falsch)");
    // Gemessen: 456 PCM-Proben (Tag 0xA0 = 8), 107 EA-XA (kein Tag, Vorgabe 10).
    check(codecs[8] == 456 && codecs[10] == 107 && codecs.size() == 2,
          "Soundbänke: " + std::to_string(codecs[8]) + " PCM16, " + std::to_string(codecs[10]) + " EA-XA");
    check(double(clipped) / double(ea_samples ? ea_samples : 1) < 1e-4,
          fmt("Soundbänke: EA-XA %.0f begrenzte von %.0f Proben", double(clipped), double(ea_samples)));
    check(looped == 190, "Soundbänke: " + std::to_string(looped) + " Proben mit Schleife (gemessen 190)");
}

NFSU_TEST_DATA(audio_engine_loop) {
    // Motor C0U0: ENG-Bank mit vier einkanaligen Schleifen auf den Plätzen 1..4.
    const SoundBank bank = SoundBank::load(engine_bank_path(game_dir, 0, 0));
    check(bank.samples().size() == 4 && bank.samples()[0].slot == 1,
          "C0U0 ENG: " + std::to_string(bank.samples().size()) + " Proben (erwartet 4)");
    for (const BankSample& s : bank.samples()) {
        const PcmSound p = bank.decode(s);
        const SignalStats st = stats(p.samples, 1);
        check(p.looped && p.loop_start == 0 && p.loop_end + 1 == p.frames() && p.rate == 22050 && s.header.codec == 8,
              "C0U0 ENG Platz " + std::to_string(s.slot) +
                  fmt(": PCM16 22050 Hz, Schleife über alles, %.2f s, RMS %.0f, Glätte %.3f",
                      double(p.frames()) / p.rate, st.rms, st.smooth));
        check(st.smooth < 0.5,
              "C0U0 ENG Platz " + std::to_string(s.slot) + ": glatter Verlauf (little-endian richtig)");
    }

    // Offline gemischt: Schleife läuft über ihr Ende hinaus weiter, Strom startet; 4 s bei 44,1 kHz.
    Mixer mixer(44100);
    auto loop = std::make_shared<PcmSound>(bank.decode(bank.samples()[0]));
    auto engine = mixer.play(std::make_unique<SampleSource>(loop, true), 0.5f);
    engine->set_pitch(1.3f);
    auto bankfile = std::make_shared<StreamBank>(music_bank_path(game_dir));
    auto music = mixer.play(std::make_unique<StreamSource>(bankfile, song_stream_index(kFirstMenuSong), false), 0.5f);
    std::vector<int16_t> out(44100 * 2 * 4);
    for (size_t i = 0; i < 4 * 10; ++i) mixer.render(out.data() + i * 4410 * 2, 4410);
    const SignalStats st = stats(out, 2);
    check(!engine->finished() && !music->finished() && mixer.voice_count() == 2,
          "Mischer: Motorschleife und Musik laufen nach 4 s noch");
    check(st.rms > 500 && mixer.clipped() < out.size() / 1000,
          fmt("Mischer: RMS %.0f, %.0f begrenzt", st.rms, double(mixer.clipped())));
    engine->stop();
    mixer.render(out.data(), 64);
    check(mixer.voice_count() == 1, "Mischer: gestoppte Stimme wird entfernt");
    if (env_set("NFSU_AUDIO_EXPORT")) {
        const std::string wav = path_join(export_dir(), "mix_engine_music.wav");
        write_wav(wav, 44100, 2, out.data() + 64 * 2, out.size() / 2 - 64);
        write_wav(path_join(export_dir(), "engine_c0u0_slot1.wav"), loop->rate, 1, loop->samples.data(),
                  loop->frames());
        check(true, "geschrieben: " + wav);
    }
}

// mixed_peak: what a voice really adds to the mix. A voice behind a volume of 0 advances, but its peak stays 0.
NFSU_TEST(audio_voice_peak) {
    auto flat = std::make_shared<PcmSound>();
    flat->rate = 44100;
    flat->channels = 2;
    flat->samples.assign(size_t{2} * 44100, 16384);
    Mixer mixer(44100);
    mixer.set_master_volume(0.5f);
    mixer.set_group_volume(SoundGroup::Speech, 0);
    auto voice = mixer.play(std::make_unique<SampleSource>(flat, false), 1.0f, SoundGroup::Speech);
    std::vector<int16_t> out(2 * 100);
    mixer.render(out.data(), 100);
    check(voice->mixed_seconds() > 0 && voice->mixed_peak() == 0, "silent group: mixed, but peak 0");
    mixer.set_group_volume(SoundGroup::Speech, 1);
    mixer.render(out.data(), 100);
    check(std::fabs(voice->mixed_peak() - 0.25f) < 1e-4f, "half scale at half master volume: peak 0.25");
}

// Regler je Gruppe: wirken nur auf ihre Stimmen, auch auf laufende, zusätzlich zum Gesamtregler.
NFSU_TEST(audio_group_volumes) {
    auto flat = std::make_shared<PcmSound>();
    flat->rate = 44100;
    flat->channels = 2;
    flat->samples.assign(size_t{2} * 44100, 1000);
    Mixer mixer(44100);
    mixer.play(std::make_unique<SampleSource>(flat, true), 1.0f, SoundGroup::Music);
    mixer.play(std::make_unique<SampleSource>(flat, true), 0.5f, SoundGroup::Engine);
    mixer.play(std::make_unique<SampleSource>(flat, true), 0.25f);  // ohne Angabe: Effekte
    std::vector<int16_t> out(2 * 100);
    const auto level = [&] {
        mixer.render(out.data(), 100);
        return int(out[2 * 99]);
    };
    check(level() == 1750, "Regler: anfangs alle voll");
    mixer.set_group_volume(SoundGroup::Music, 0);
    check(level() == 750, "Regler: Musik aus, Motor und Effekte bleiben");
    mixer.set_group_volume(SoundGroup::Engine, 0.5f);
    mixer.set_group_volume(SoundGroup::Effects, 0);
    check(level() == 250, "Regler: Motor halb, Effekte aus");
    mixer.set_master_volume(0.5f);
    check(level() == 125, "Regler: Gesamt mal Gruppe");
    check(mixer.group_volume(SoundGroup::Engine) == 0.5f, "Regler: lesbar");
}

NFSU_TEST(audio_device_live) {
    if (!env_set("NFSU_AUDIO_LIVE")) {
        check(true, "Tongerät: übersprungen (NFSU_AUDIO_LIVE=1 spielt 3 s Menümusik mit Motor)");
        return;
    }
#ifdef _WIN32
    AudioDevice dev(GetConsoleWindow());
#else
    AudioDevice dev(nullptr);
#endif
    auto bankfile = std::make_shared<StreamBank>(music_bank_path(game_dir));
    dev.mixer().play(std::make_unique<StreamSource>(bankfile, song_stream_index(kFirstMenuSong), false), 0.8f);
    const SoundBank bank = SoundBank::load(engine_bank_path(game_dir, 0, 0));
    auto loop = std::make_shared<PcmSound>(bank.decode(bank.samples()[0]));
    auto engine = dev.mixer().play(std::make_unique<SampleSource>(loop, true), 0.3f);
    for (int i = 0; i < 30; ++i) {
        engine->set_pitch(0.8f + float(i) * 0.04f);  // Motor dreht hoch
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    const double seconds = double(dev.frames_written()) / 44100;
    check(!dev.failed(), "Tongerät: Mischfaden ohne Fehler");
    // 3 s Laufzeit plus 100 ms Vorlauf plus Anlauf des Fadens.
    check(seconds > 2.8 && seconds < 3.6,
          fmt("Tongerät: %.2f s in den Puffer gemischt, %.0f Unterläufe", seconds, dev.underruns()));
}

// Song table 0x6f4d08: title, artist and album of each song.
NFSU_TEST(audio_song_titles) {
    using audio::song_info;
    int titled = 0;
    for (int song = 0; song < kSongCount; ++song) {
        const std::string title = song_info(song).title;
        titled += title.size() > 2 && title.front() == '"' && title.back() == '"' && *song_info(song).artist != 0;
    }
    check(titled == 26, "26 Lieder mit Titel in Anführungszeichen und Interpret");
    int albums = 0;
    for (int song = 0; song < kSongCount; ++song) albums += *song_info(song).album != 0;
    check(albums == 24 && *song_info(4).album == 0 && *song_info(23).album == 0, "two songs have no album");
    check(std::string(song_info(0).album) == "Wreckage" && std::string(song_info(25).album) == "Trap Muzik" &&
              *song_info(26).album == 0,
          "album of the first and last song");
    check(std::string(song_info(0).artist) == "Overseer" && std::string(song_info(0).title) == "\"Doomsday\"",
          "Lied 0: Overseer, Doomsday");
    check(std::string(song_info(kFirstMenuSong).title) == "\"Get Low\"",
          "erstes Menülied (\"FE\" in der Tabelle): Get Low");
    check(std::string(song_info(25).artist) == "T.I." && *song_info(26).title == 0 && *song_info(-1).artist == 0,
          "letztes Lied 25, außerhalb leer");
}
