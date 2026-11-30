#pragma once
// Kleiner PNG-Schreiber für die Bilder der Validierung (XP hat keinen PNG-Kodierer außer GDI+,
// das nicht zu den erlaubten Systembibliotheken gehört). RGB, 8 Bit je Kanal, ohne Zeilensprung.
// Kompression: zlib/Deflate mit festen Huffman-Codes (RFC 1951 Abschnitt 3.2.6) und LZ77 über eine
// Hash-Kette, Zeilenfilter je Zeile nach kleinster Betragssumme (PNG-Spezifikation Abschnitt 12.8).
#include <cstdint>
#include <string>
#include <vector>

namespace nfsu::validation {

uint32_t crc32(const uint8_t* data, size_t size, uint32_t crc = 0);  // PNG/zlib-CRC (Polynom 0xEDB88320)
uint32_t adler32(const uint8_t* data, size_t size);

// zlib-Strom (RFC 1950) mit einem festen Huffman-Block.
std::vector<uint8_t> zlib_compress(const uint8_t* data, size_t size);

// rgb: height Zeilen zu width * 3 Byte, oben beginnend.
std::vector<uint8_t> encode_png(uint32_t width, uint32_t height, const std::vector<uint8_t>& rgb);
bool write_png(const std::string& path, uint32_t width, uint32_t height, const std::vector<uint8_t>& rgb);

}  // namespace nfsu::validation
