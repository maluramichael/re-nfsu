#pragma once
// Internal file stream helpers shared by file.cpp and the platform implementations.
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>

namespace nfsu::detail {

enum class StreamMode { Read, Write };

// Opens a file in binary mode, nullptr if that fails. Write empties it.
std::FILE* open_stream(const std::string& path, StreamMode mode);

enum class SeekOrigin { Begin, End };

// Moves a file stream to an absolute offset from the given origin.
bool seek_file(std::FILE* file, uint64_t offset, SeekOrigin origin);

// Returns the current file position or nullopt if it cannot be determined.
std::optional<uint64_t> tell_file(std::FILE* file);

}  // namespace nfsu::detail
