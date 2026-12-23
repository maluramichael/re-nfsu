// Filme (engine/media): Decoder gegen ffmpeg 7.1.1, dazu Fälle ohne Spieldaten.
// In tests/data liegen nur Prüfsummen (movie_video_ref.txt, movie_audio_ref.txt), nie dekodierte Spieldaten.
#include "platform/os.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "media/ea_movie.h"
#include "media/mad_decoder.h"
#include "media/movie_names.h"
#include "media/movie_player.h"
#include "media/yuv.h"
#include "platform/os.h"
#include "platform/window.h"

using nfsu::ByteView;
using nfsu::test::check;
using namespace nfsu::media;

namespace {

uint32_t adler32(uint32_t sum, const uint8_t* p, size_t n) {
    // framecrc beginnt bei 0, nicht bei 1 wie zlib.
    uint32_t a = sum & 0xffff, b = sum >> 16;
    while (n) {
        size_t run = (std::min)(n, size_t(5552));
        n -= run;
        while (run--) {
            a += *p++;
            b += a;
        }
        a %= 65521;
        b %= 65521;
    }
    return (b << 16) | a;
}

uint32_t crc32(const void* data, size_t n) {
    static uint32_t table[256];
    if (!table[1])
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c >> 1) ^ ((c & 1) ? 0xedb88320u : 0);
            table[i] = c;
        }
    uint32_t c = 0xffffffffu;
    const uint8_t* p = static_cast<const uint8_t*>(data);
    while (n--) c = table[(c ^ *p++) & 0xff] ^ (c >> 8);
    return c ^ 0xffffffffu;
}

// Referenzdatei: je Film eine Zeile "film <Name> <Felder...>", danach hexadezimale Prüfsummen.
struct Reference {
    std::vector<std::string> head;  // Felder hinter dem Namen
    std::vector<uint32_t> sums;
};

std::map<std::string, Reference> parse_reference(std::istream& in) {
    std::map<std::string, Reference> out;
    std::string line, current;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::istringstream words(line);
        std::string word;
        words >> word;
        if (word == "film") {
            words >> current;
            while (words >> word) out[current].head.push_back(word);
        } else {
            do out[current].sums.push_back(uint32_t(std::strtoul(word.c_str(), nullptr, 16)));
            while (words >> word);
        }
    }
    return out;
}

std::map<std::string, Reference> read_reference(const char* file) {
    const std::optional<std::string> text = nfsu::read_text_file(std::string(NFSU_TESTS_DIR) + "/data/" + file);
    std::istringstream in(text.value_or(std::string()));
    return parse_reference(in);
}

std::string movie_path(const std::string& game_dir, const std::string& name) {
    return nfsu::path_join(nfsu::path_join(game_dir, "Movies"), name + ".mad");
}

// Ganzzahl-Dekodierung der EA-XA-Blöcke, wie ffmpeg (adpcm_ea_r2) rechnet: Faktoren in 1/256, abgeschnitten,
// Verlauf auf 16 Bit begrenzt, nur ganze Rahmen zu 28 Proben. Dient hier allein dazu, die Blockaufteilung des
// Demuxers bitgleich gegen ffmpeg zu prüfen und die Abweichung des Spiel-Dekoders (audio/ea_xa.h) zu messen.
struct IntegerXa {
    int last = 0, before = 0;

    void block(ByteView chunk, size_t channel, size_t channels, std::vector<int16_t>& out, size_t first,
               size_t samples) {
        static const int kLast[4] = {0, 240, 460, 392}, kBefore[4] = {0, 0, -208, -220};
        size_t o = 0xc + 4 * channels + chunk.read<uint32_t>(0xc + 4 * channel);
        const auto be16 = [&](size_t at) {
            return int16_t((chunk.read<uint8_t>(at) << 8) | chunk.read<uint8_t>(at + 1));
        };
        for (size_t done = 0; done < samples; done += 28) {
            int16_t* to = out.data() + (first + done) * channels + channel;
            const int head = chunk.read<uint8_t>(o++);
            if (head == 0xEE) {
                last = be16(o);
                before = be16(o + 2);
                o += 4;
                for (int i = 0; i < 28; ++i, o += 2) to[i * channels] = be16(o);
                continue;
            }
            const int c1 = kLast[(head >> 4) & 3], c2 = kBefore[(head >> 4) & 3], scale = 1 << (20 - (head & 15));
            for (int i = 0; i < 28; ++i) {
                const int byte = chunk.read<uint8_t>(o + i / 2);
                int nibble = (i & 1) ? byte & 15 : byte >> 4;
                if (nibble >= 8) nibble -= 16;
                int s = (nibble * scale + last * c1 + before * c2) >> 8;
                s = s > 32767 ? 32767 : (s < -32768 ? -32768 : s);
                before = last;
                last = s;
                to[i * channels] = int16_t(s);
            }
            o += 14;
        }
    }
};

// Schreibt Bits so, wie MadBitReader sie liest.
struct BitWriter {
    std::vector<uint8_t> bytes;
    uint32_t word = 0;
    int used = 0;

    void put(uint32_t value, int bits) {
        for (int i = bits - 1; i >= 0; --i) {
            word = (word << 1) | ((value >> i) & 1);
            if (++used == 16) flush();
        }
    }
    void flush() {
        if (!used) return;
        word <<= 16 - used;
        bytes.push_back(uint8_t(word & 0xff));
        bytes.push_back(uint8_t(word >> 8));
        word = 0;
        used = 0;
    }
};

std::vector<uint8_t> mad_chunk(char type, BitWriter bits) {
    bits.flush();
    std::vector<uint8_t> c(kMadHeaderBytes, 0);
    std::memcpy(c.data(), "MAD", 3);
    c[3] = uint8_t(type);
    c[14] = 33;
    c[16] = 16;  // 16 x 16
    c[18] = 16;
    c[21] = 1;
    c.insert(c.end(), bits.bytes.begin(), bits.bytes.end());
    const uint32_t size = uint32_t(c.size());
    std::memcpy(c.data() + 4, &size, 4);
    return c;
}

// Ein Makroblock nur aus Gleichanteilen: jedes Pixel wird 128 + dc.
BitWriter flat_intra(int dc, bool predicted) {
    BitWriter b;
    if (predicted) b.put(0, 2);  // kein Block aus dem Bezugsbild
    for (int block = 0; block < 6; ++block) {
        b.put(uint32_t(dc) & 0xff, 8);
        b.put(2, 2);  // Blockende
    }
    return b;
}

// Alle sechs Blöcke aus dem Bezugsbild, Vektor 0, um 2 * step aufgehellt (step 1..16).
BitWriter brighten(int step) {
    BitWriter b;
    b.put(1, 1);
    b.put(0, 2);  // dx = 0, dy = 0
    for (int block = 0; block < 6; ++block) {
        b.put(2, 2);
        b.put(uint32_t(step - 1), 4);
    }
    return b;
}

ByteView view(const std::vector<uint8_t>& v) {
    return {v.data(), v.size()};
}

bool all_equal(const std::vector<uint8_t>& v, int value) {
    return !v.empty() && std::all_of(v.begin(), v.end(), [&](uint8_t x) { return x == value; });
}

}  // namespace

NFSU_TEST(movie_reference_parsing) {
    std::istringstream crlf(
        "# comment\r\n"
        "\r\n"
        "film first 44100 2 100 abcd\r\n"
        "dead beef\r\n"
        "\r\n"
        "film second 1\r\n"
        "0\r\n");
    const auto reference = parse_reference(crlf);
    check(reference.size() == 2, "CRLF reference: two films");
    const auto& first = reference.at("first");
    check(first.head == std::vector<std::string>({"44100", "2", "100", "abcd"}), "CRLF reference: header fields");
    check(first.sums == std::vector<uint32_t>({0xdeadu, 0xbeefu}), "CRLF reference: checksums across lines");
    const auto& second = reference.at("second");
    check(second.head == std::vector<std::string>({"1"}) && second.sums == std::vector<uint32_t>({0}),
          "CRLF reference: second film without trailing blank line");
}

NFSU_TEST(movie_decoder_synthetic) {
    MadDecoder d;
    const YuvFrame& key = d.decode(view(mad_chunk('k', flat_intra(-28, false))));
    check(key.width == 16 && key.y.size() == 256 && key.u.size() == 64, "synthetisches Bild 16 x 16");
    check(all_equal(key.y, 100) && all_equal(key.u, 100) && all_equal(key.v, 100), "Gleichanteil ergibt 100");
    check(all_equal(d.decode(view(mad_chunk('e', brighten(3)))).y, 106), "MADe: Bezugsbild + 6");
    check(all_equal(d.decode(view(mad_chunk('m', brighten(1)))).y, 102), "MADe ist selbst kein Bezug");
    check(all_equal(d.decode(view(mad_chunk('m', brighten(1)))).y, 104), "MADm ist Bezug des nächsten Bildes");

    BitWriter escape;
    for (int block = 0; block < 6; ++block) {
        escape.put(0, 8);
        escape.put(1, 6);     // Escape
        escape.put(100, 10);  // Wert
        escape.put(0, 6);     // Lauf 0
        escape.put(2, 2);
    }
    const YuvFrame& wave = d.decode(view(mad_chunk('k', escape)));
    check(wave.y[0] > 128 && wave.y[7] < 128 && wave.y[0] == wave.y[16], "erste Frequenz waagrecht: links heller");

    BitWriter garbage;
    garbage.put(0, 8);
    garbage.put(0, 16);
    bool threw = false;
    try {
        d.decode(view(mad_chunk('k', garbage)));
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "ungültiger Code wirft");
}

NFSU_TEST(movie_yuv_video_range) {
    YuvFrame f;
    f.width = f.height = 2;
    f.y = {16, 235, 0, 255};
    f.u = {128};
    f.v = {128};
    uint32_t out[4] = {};
    yuv_to_bgra(f, reinterpret_cast<uint8_t*>(out), 8);
    check(out[0] == 0xff000000 && out[1] == 0xffffffff && out[2] == 0xff000000 && out[3] == 0xffffffff,
          "Y 16 ist schwarz, Y 235 weiß, außerhalb wird begrenzt");
}

NFSU_TEST(movie_file_names) {
    const auto has = [](const std::string& base, const std::string& file) {
        const auto c = movie_name_candidates(base);
        return std::any_of(c.begin(), c.end(),
                           [&](const std::string& s) { return _stricmp(s.c_str(), file.c_str()) == 0; });
    };
    check(movie_name_candidates("e3_title").front() == "e3_title", "Grundname zuerst");
    check(has("logo_eng", "logo_ger") && has("thx_logo", "THX_logo"), "Vorspann auf Deutsch");
    check(has("01_DAY", "GR01_DAY") && has("02_FAN_S", "GR02FANs") && has("04_GUM_S", "GR04GUMs") &&
              has("drift", "GR_DRIFT"),
          "Story- und Erklärfilme auf Deutsch");
}

// Überspringen: Loslassen zählt einmal, auch im selben Bild; was beim Filmbeginn schon gedrückt war, nicht.
NFSU_TEST(movie_skip_keys) {
    nfsu::Window w("movie", 64, 64, false);
#ifdef _WIN32
    const auto down = [&](int vk) { SendMessageA(w.handle(), WM_KEYDOWN, WPARAM(vk), 0); };
    const auto up = [&](int vk) { SendMessageA(w.handle(), WM_KEYUP, WPARAM(vk), 0); };
    const auto click_down = [&] { SendMessageA(w.handle(), WM_LBUTTONDOWN, MK_LBUTTON, 0); };
    const auto click_up = [&] { SendMessageA(w.handle(), WM_LBUTTONUP, 0, 0); };
#else
    const auto down = [&](int vk) { w.inject_key(vk, true); };
    const auto up = [&](int vk) { w.inject_key(vk, false); };
    const auto click_down = [&] { w.inject_key(VK_LBUTTON, true); };
    const auto click_up = [&] { w.inject_key(VK_LBUTTON, false); };
#endif
    down(VK_RETURN);
    up(VK_RETURN);
    check(w.take_release(VK_RETURN) && !w.take_release(VK_RETURN), "Antippen zählt genau einmal");
    down(VK_RETURN);
    w.forget_releases();
    up(VK_RETURN);
    check(!w.take_release(VK_RETURN), "schon gedrückte Taste überspringt nicht");
    down(VK_RETURN);
    up(VK_RETURN);
    check(w.take_release(VK_RETURN), "danach wieder");
    click_down();
    click_up();
    check(w.take_release(VK_LBUTTON), "Mausklick");
    up(VK_ESCAPE);
    check(!w.take_release(VK_ESCAPE), "Loslassen ohne Drücken zählt nicht");
}

// Alle Bilder aller Filme: Adler-32 über Y, U und V wie ffmpeg -f framecrc.
NFSU_TEST_DATA(movie_video_matches_reference) {
    const auto reference = read_reference("movie_video_ref.txt");
    check(reference.size() == 22, "Referenz für 22 Filme");
    size_t films = 0, frames = 0, extra = 0;
    double seconds = 0, worst = 0;
    for (const auto& entry : reference) {
        const std::string path = movie_path(game_dir, entry.first);
        if (!nfsu::file_exists(path)) continue;  // andere Sprachfassung
        const EaMovie movie(nfsu::read_file(path));
        const std::vector<uint32_t>& sums = entry.second.sums;
        MadDecoder decoder;
        size_t bad = size_t(-1);
        for (size_t i = 0; i < movie.frame_count(); ++i) {
            const auto begin = std::chrono::steady_clock::now();
            const YuvFrame& f = decoder.decode(movie.video_chunk(i));
            const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
            seconds += took;
            worst = (std::max)(worst, took);
            ++frames;
            if (i >= sums.size()) {
                ++extra;
                continue;
            }
            uint32_t sum = adler32(0, f.y.data(), f.y.size());
            sum = adler32(sum, f.u.data(), f.u.size());
            sum = adler32(sum, f.v.data(), f.v.size());
            if (sum != sums[i] && bad == size_t(-1)) bad = i;
        }
        ++films;
        check(movie.frame_count() >= sums.size() && bad == size_t(-1),
              entry.first + ": " + std::to_string(sums.size()) + " Bilder wie ffmpeg" +
                  (bad == size_t(-1) ? "" : ", erstes abweichendes Bild " + std::to_string(bad)));
    }
    if (!films)
        std::printf("     keine Filme im Spielverzeichnis\n");
    else
        std::printf(
            "     %u Filme, %u Bilder (%u hinter SCEl, die ffmpeg verwirft), %.2f ms je Bild, höchstens %.1f ms\n",
            unsigned(films), unsigned(frames), unsigned(extra), seconds * 1000 / double(frames), worst * 1000);
}

// Ton: Die Blöcke des Demuxers ergeben mit Ganzzahlrechnung bitgleich die Ausgabe von ffmpeg. Die Engine
// dekodiert wie das Spiel (Gleitkomma, Verlauf unbegrenzt, 0x65fad0). Zwei Ursachen für Abweichungen:
//   1. ffmpeg schneidet jede Probe ab (>> 8 ohne Rundung). Der Fehler läuft im Vorhersagefilter auf und
//      verschiebt die Ausgabe um bis zu rund 50 Stufen nach unten (mit Rundung wären es im Mittel 2,5).
//   2. ffmpeg begrenzt den Verlauf auf 16 Bit, das Spiel nicht: nach einer Übersteuerung (GR17_MET) laufen
//      beide für einige Dutzend Proben weit auseinander.
NFSU_TEST_DATA(movie_audio_matches_reference) {
    const auto reference = read_reference("movie_audio_ref.txt");
    check(reference.size() == 22, "Referenz für 22 Filme");
    uint64_t compared = 0, equal = 0, far_off = 0;
    double total = 0;
    int worst = 0;
    for (const auto& entry : reference) {
        const std::string path = movie_path(game_dir, entry.first);
        if (!nfsu::file_exists(path)) continue;
        const EaMovie movie(nfsu::read_file(path));
        const std::vector<std::string>& head = entry.second.head;  // Rate, Kanäle, Proben, CRC
        const size_t channels = size_t(movie.audio_channels());
        const size_t expected = size_t(std::strtoul(head[2].c_str(), nullptr, 10));
        const nfsu::audio::PcmSound game = movie.decode_audio();

        std::vector<int16_t> integer;  // wie ffmpeg
        std::vector<int16_t> aligned;  // Spielausgabe an denselben Stellen
        std::vector<IntegerXa> state(channels);
        size_t at = 0;  // Proben je Kanal vor diesem Block
        for (size_t b = 0; b < movie.audio_block_count(); ++b) {
            const ByteView chunk = movie.audio_block(b);
            const size_t samples = chunk.read<uint32_t>(8) & 0x7fffffffu;
            const size_t whole = samples / 28 * 28;
            const size_t first = integer.size() / channels;
            integer.resize(integer.size() + whole * channels);
            for (size_t c = 0; c < channels; ++c) state[c].block(chunk, c, channels, integer, first, whole);
            aligned.insert(aligned.end(), game.samples.begin() + ptrdiff_t(at * channels),
                           game.samples.begin() + ptrdiff_t((at + whole) * channels));
            at += samples;
        }
        check(movie.audio_rate() == uint32_t(std::atoi(head[0].c_str())) && int(channels) == std::atoi(head[1].c_str()),
              entry.first + ": Rate und Kanäle wie ffmpeg");
        check(game.frames() == at, entry.first + ": " + std::to_string(at) + " Proben dekodiert, ffmpeg " +
                                       std::to_string(expected) + " (ganze Rahmen)");

        const size_t step = movie.audio_rate() * channels;
        size_t bad = size_t(-1);
        for (size_t s = 0; s < entry.second.sums.size(); ++s) {
            const size_t from = (std::min)(s * step, integer.size());
            const size_t n = (std::min)(step, integer.size() - from);
            if (crc32(integer.data() + from, n * 2) != entry.second.sums[s] && bad == size_t(-1)) bad = s;
        }
        check(integer.size() == expected * channels && bad == size_t(-1) &&
                  crc32(integer.data(), integer.size() * 2) == uint32_t(std::strtoul(head[3].c_str(), nullptr, 16)),
              entry.first + ": Tonblöcke bitgleich zu ffmpeg" +
                  (bad == size_t(-1) ? "" : ", erste abweichende Sekunde " + std::to_string(bad)));

        for (size_t i = 0; i < integer.size(); ++i) {
            const int d = std::abs(int(aligned[i]) - int(integer[i]));
            equal += d == 0;
            far_off += d > 64;
            total += d;
            worst = (std::max)(worst, d);
        }
        compared += integer.size();
    }
    if (!compared) {
        std::printf("     keine Filme im Spielverzeichnis\n");
        return;
    }
    const double mean = total / double(compared);
    std::printf(
        "     Spiel-Dekoder gegen ffmpeg: %.2f %% gleich, Mittel %.2f Stufen, %u von %u Proben mehr als 64 "
        "daneben, größte Abweichung %d\n",
        100.0 * double(equal) / double(compared), mean, unsigned(far_off), unsigned(compared), worst);
    check(mean < 32.0, "mittlere Abweichung unter 32 von 32768 (Rundung von ffmpeg)");
    check(far_off < 200, "mehr als 64 Stufen daneben nur an Übersteuerungen");
}

NFSU_TEST_DATA(movie_player_timing) {
    const std::string path = movie_path(game_dir, "THX_logo");
    if (!nfsu::file_exists(path)) return;
    const EaMovie movie(nfsu::read_file(path));
    check(movie.width() == 512 && movie.height() == 256 && movie.frame_count() == 151, "THX: 512 x 256, 151 Bilder");
    check(
        std::fabs(movie.frame_seconds() - 1001.0 / 30000.0) < 1e-12 && movie.duration() > 5.9 && movie.duration() < 6.1,
        "29,97 Bilder je Sekunde, der Ton bestimmt die Länge (6 s)");
    MoviePlayer p(movie);
    check(!p.frame() && p.advance(0) && p.decoded_frames() == 1, "erstes Bild sofort");
    check(!p.advance(0.02) && p.advance(0.02) && p.decoded_frames() == 2, "zweites Bild nach 33 ms");
    p.advance(1.0);
    check(p.decoded_frames() == 32 && !p.finished(), "nach 1,04 s das 32. Bild, Rückstand wird aufgeholt");
    p.follow_audio(1.1);
    check(std::fabs(p.seconds() - 1.04) < 1e-9, "kleine Abweichung vom Ton bleibt");
    p.follow_audio(2.0);
    check(p.seconds() == 2.0, "große wird übernommen");
    p.advance(10.0);
    check(p.decoded_frames() == 151 && p.finished(), "am Ende alle Bilder");
}
