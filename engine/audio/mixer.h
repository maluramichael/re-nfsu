#pragma once
// Software-Mischer: beliebig viele Stimmen, jede mit eigener Abtastrate, Tonhöhe, Lautstärke und
// Balance, gemischt zu 16-Bit-Stereo in der Ausgaberate. Kennt kein DirectSound: Tests mischen offline,
// AudioDevice (device.h) pumpt denselben Mischer in den DirectSound-Puffer.
// Vorbild: das Spiel mischt ebenfalls selbst (EA SND, Mischer 0x656d70) und schreibt in einen einzigen
// Strompuffer (Caliko06 sound.md Abschnitt 4 "Down to dsound"). Der Mischweg hier ist eigener Entwurf.
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "audio/lock.h"
#include "audio/sound_bank.h"
#include "audio/stream_bank.h"

namespace nfsu::audio {

// Quelle verschränkter 16-Bit-Proben.
class PcmSource {
public:
    virtual ~PcmSource() = default;
    virtual uint32_t rate() const = 0;
    virtual int channels() const = 0;
    // Bis zu `frames` Zeitpunkte nach out. 0 heißt: Quelle zu Ende.
    virtual size_t pull(int16_t* out, size_t frames) = 0;
};

// Probe im Speicher. Mit loop = true läuft sie in ihrer Schleife (Tags 0x86/0x87) oder, ohne
// Schleifenpunkte, als Ganzes im Kreis.
class SampleSource final : public PcmSource {
public:
    SampleSource(std::shared_ptr<const PcmSound> sound, bool loop);
    uint32_t rate() const override { return sound_->rate; }
    int channels() const override { return sound_->channels; }
    size_t pull(int16_t* out, size_t frames) override;

private:
    std::shared_ptr<const PcmSound> sound_;
    bool loop_;
    size_t pos_ = 0;
    size_t loop_start_ = 0;
    size_t loop_end_ = 0;  // ausschließlich
};

// Strom aus einer Strombank, wird beim Abspielen dekodiert. loop = true beginnt am Ende von vorn.
class StreamSource final : public PcmSource {
public:
    StreamSource(std::shared_ptr<StreamBank> bank, size_t stream_index, bool loop);
    uint32_t rate() const override { return decoder_.rate(); }
    int channels() const override { return decoder_.channels(); }
    size_t pull(int16_t* out, size_t frames) override;

private:
    std::shared_ptr<StreamBank> bank_;  // hält die eingeblendete Datei am Leben
    StreamDecoder decoder_;
    bool loop_;
};

// Regler je Gruppe. Das Original hat neun (Caliko06 docs/re_audio_default.md: Grundwert 0.9 aus 0x4aa200,
// Lautstärke einer Kategorie = Gesamt * Kategorie, 0x51cb70); hier die fünf des OPTIONS-Menüs neben dem
// Gesamtregler (Mixer::set_master_volume): Musik (b1), Effekte (Umgebung b2, Menü), Motor (b3), Filmton und Sprache,
// Reifen (b4).
enum class SoundGroup { Music = 0, Effects = 1, Engine = 2, Speech = 3, Tire = 4 };
constexpr int kSoundGroups = 5;
constexpr float kDefaultGroupVolume = 0.9f;  // 0x4aa21e: mov eax, 0x3f666666

// Level of the whole mix, below the player's volumes: headroom for many sounds at once. The original scales each class
// of sounds by a level of its race state before it sums, 0x3fe6 of 0x7fff where a state names none (0x536d00,
// 0x536c20), and cuts the sum off at full scale as Mixer::render does (0x65b3f0). One factor for all sounds, music and
// movies too, keeps their ratios.
constexpr float kMixLevel = 0x3fe6 / 32767.0f;

// Volumes above the voice's own one. The mixer applies master to the sum, a voice needs it only for mixed_peak().
struct MixGain {
    float group = 1.0f;
    float master = 1.0f;
};

// Eine laufende Stimme. Einstellungen dürfen aus jedem Faden gesetzt werden.
class Voice {
public:
    explicit Voice(std::unique_ptr<PcmSource> source, SoundGroup group = SoundGroup::Effects);

    SoundGroup group() const { return group_; }

    void set_volume(float v) { volume_ = v; }  // 0..1 (auch darüber, wird am Ende begrenzt)
    void set_pan(float p) { pan_ = p; }        // -1 links .. 0 Mitte .. 1 rechts
    void set_pitch(float p) { pitch_ = p; }    // 1 = Originaltonhöhe, 2 = Oktave höher
    void stop() { stop_ = true; }
    bool finished() const { return finished_; }
    // Sekunden der Quelle, die schon in den Mischer gegangen sind (läuft dem Lautsprecher um den Puffer voraus).
    double mixed_seconds() const { return double(consumed_) / source_->rate(); }

    // Loudest value this voice has added to the mix, 0..1 of full scale, after its own volume, the group and the master
    // volume. 0 means it was never audible, even if mixed_seconds() advances.
    float mixed_peak() const { return peak_; }

    // Nur vom Mischer: addiert `frames` Stereo-Zeitpunkte nach out, gain = Regler darüber.
    void mix_into(float* out, size_t frames, uint32_t out_rate, MixGain gain = {});

private:
    bool next_input(float (&frame)[2]);

    std::unique_ptr<PcmSource> source_;
    SoundGroup group_;
    std::vector<int16_t> input_;
    size_t input_len_ = 0;
    size_t input_pos_ = 0;
    float prev_[2] = {0, 0};
    float cur_[2] = {0, 0};
    double frac_ = 0;
    bool primed_ = false;
    bool source_ended_ = false;
    std::atomic<float> volume_{1.0f};
    std::atomic<float> pan_{0.0f};
    std::atomic<float> pitch_{1.0f};
    std::atomic<bool> stop_{false};
    std::atomic<bool> finished_{false};
    std::atomic<uint32_t> consumed_{0};  // gelesene Proben je Kanal
    std::atomic<float> peak_{0.0f};
};

class Mixer {
public:
    explicit Mixer(uint32_t rate = 44100);
    Mixer(const Mixer&) = delete;
    Mixer& operator=(const Mixer&) = delete;

    uint32_t rate() const { return rate_; }

    // Startet eine Stimme. Der Rückgabewert steuert sie; der Mischer gibt sie frei, wenn sie endet.
    std::shared_ptr<Voice> play(std::unique_ptr<PcmSource> source, float volume = 1.0f,
                                SoundGroup group = SoundGroup::Effects);
    void stop_all();
    size_t voice_count();
    void set_master_volume(float v) { master_ = v; }
    // Wirkt sofort auf alle Stimmen der Gruppe, auch auf laufende. Anfangs 1 (die App setzt ihre Werte).
    void set_group_volume(SoundGroup g, float v) { groups_[static_cast<int>(g)] = v; }
    float group_volume(SoundGroup g) const { return groups_[static_cast<int>(g)]; }

    // Mischt `frames` Zeitpunkte 16-Bit-Stereo (verschränkt) nach out.
    void render(int16_t* out, size_t frames);
    // Zahl der Ausgabewerte, die bisher begrenzt werden mussten.
    uint64_t clipped() const { return clipped_; }

private:
    uint32_t rate_;
    std::atomic<float> master_{1.0f};
    std::atomic<float> groups_[kSoundGroups];
    CriticalSection lock_;
    std::vector<std::shared_ptr<Voice>> voices_;
    std::vector<float> mix_;
    std::atomic<uint64_t> clipped_{0};
};

}  // namespace nfsu::audio
