// core/file.h helpers: reading, writing, ranged reads, FileWriter lifetime and case-insensitive path resolution.
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <fcntl.h>
#include <sys/types.h>
#include <unistd.h>
#endif

#include "audio/mapped_file.h"
#include "check.h"
#include "core/file.h"
#include "temp_folder.h"

namespace nfsu::test {
namespace {

constexpr bool kKeepTarget = false;
constexpr bool kReplaceTarget = true;

bool range_read_throws(const std::string& path, uint64_t offset, size_t size) {
    try {
        (void)read_file_range(path, offset, size);
    } catch (const std::runtime_error&) {
        return true;
    } catch (...) {
        return false;
    }
    return false;
}

bool file_read_throws(const std::string& path) {
    try {
        (void)read_file(path);
    } catch (const std::runtime_error&) {
        return true;
    } catch (...) {
        return false;
    }
    return false;
}

#ifndef _WIN32
// Writes an exact file name, bypassing case-insensitive lookup, to create a case-sensitive ambiguity fixture.
bool create_exact_file(const std::string& path, const std::string& text) {
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return false;
    const ssize_t written = ::write(fd, text.data(), text.size());
    const bool ok = written == static_cast<ssize_t>(text.size());
    ::close(fd);
    return ok;
}

// Cases only a case-sensitive file system with symlinks can show.
void check_posix_lookup(const TempFolder& dir, const std::string& file_path) {
    if (create_exact_file(dir.file("Foo"), "upper") && create_exact_file(dir.file("foo"), "lower")) {
        const std::optional<std::string> upper = read_text_file(dir.file("Foo"));
        const std::optional<std::string> lower = read_text_file(dir.file("foo"));
        if (upper && lower && *upper != *lower) {
            check(read_text_file(dir.file("FOO")) == upper, "ambiguous case resolves deterministically");
            check(read_text_file(dir.file("fOo")) == upper, "ambiguous case picks lexicographically smallest");
        }
    }

    const std::string target = dir.file("target");
    const std::string target_deep = path_join(target, "deep");
    const std::string link = dir.file("link");
    check(make_directory(target), "symlink target directory created");
    check(make_directory(target_deep), "symlink target subdirectory created");
    check(write_text_file(path_join(target, "file.txt"), "from target"), "symlink target file written");
    check(write_text_file(dir.file("file.txt"), "from root"), "root file for symlink test written");
    if (::symlink(target_deep.c_str(), link.c_str()) == 0) {
        check(read_text_file(link + "/../file.txt") == std::optional<std::string>("from target"),
              "parent after symlink follows link target");
        check(read_text_file(link + "/../FILE.TXT") == std::optional<std::string>("from target"),
              "case-insensitive parent after symlink follows link target");
    }
    check(!file_exists(dir.file("missing") + "/../file.txt"), "missing component before parent does not resolve");
    check(!file_exists(file_path + "/../CaseName.TXT"), "parent after file does not resolve");
    check(!file_exists(file_path + "/."), "dot after file does not resolve");
    remove_file(link);
    remove_file(path_join(target, "file.txt"));
    remove_directory(target_deep);
    remove_directory(target);
}
#endif

}  // namespace

NFSU_TEST(file_read_write_helpers) {
    const TempFolder dir("nfsu_test_file");
    const std::string text_path = dir.file("text.txt");
    check(read_text_file(text_path) == std::nullopt, "missing file returns nullopt");
    check(read_text_file(dir.path()) == std::nullopt, "directory read as text returns nullopt");
    check(write_text_file(text_path, "hello"), "text written");
    check(read_text_file(text_path) == std::optional<std::string>("hello"), "text round trip");
    check(write_text_file(text_path, ""), "empty file written");
    check(read_text_file(text_path) == std::optional<std::string>(""), "empty file read as empty string");
    check(write_text_file(text_path, "first\r\nsecond\r\n"), "CRLF text written");
    check(read_text_file(text_path) == std::optional<std::string>("first\r\nsecond\r\n"),
          "CRLF preserved byte-for-byte");
    check(write_text_file(text_path, "overwritten"), "existing text overwritten");
    check(read_text_file(text_path) == std::optional<std::string>("overwritten"), "overwrite round trip");

    const std::vector<uint8_t> bytes = {1, 2, 3, 4, 5, 6};
    const std::string bin_path = dir.file("data.bin");
    check(write_file(bin_path, bytes.data(), bytes.size()), "binary written");
    check(read_file(bin_path) == bytes, "binary round trip");
    uint64_t size = 0;
    check(file_size(bin_path, size) && size == bytes.size(), "file_size reports binary size");
    check(!file_size(dir.path(), size), "file_size rejects a directory");
    check(!file_size(dir.file("missing.bin"), size), "file_size rejects a missing file");

    const std::vector<uint8_t> other = {9, 8};
    check(write_file(bin_path, other.data(), other.size()), "binary overwritten");
    check(read_file(bin_path) == other, "binary overwrite round trip");
    check(!write_file(bin_path, nullptr, 3), "null data with non-zero size fails");
    check(read_file(bin_path) == other, "failed write leaves existing content untouched");

    const std::string empty_path = dir.file("empty.bin");
    check(write_file(empty_path, nullptr, 0), "zero-size write accepts null data");
    check(file_exists(empty_path) && read_file(empty_path).empty(), "empty binary file created");

    check(!write_file(dir.file("missingdir/out.bin"), bytes.data(), bytes.size()),
          "write into missing directory fails");
    check(!file_exists(dir.file("missingdir/out.bin")), "failed write creates no file");
}

NFSU_TEST(file_range_reads) {
    const TempFolder dir("nfsu_test_file_range");
    const std::vector<uint8_t> bytes = {0, 1, 2, 3, 4, 5};
    const std::string path = dir.file("data.bin");
    check(write_file(path, bytes.data(), bytes.size()), "binary written");

    check(read_file_range(path, 0, bytes.size()) == bytes, "whole range read");
    check(read_file_range(path, 0, 0).empty(), "empty range at start");
    check(read_file_range(path, 2, 3) == std::vector<uint8_t>({2, 3, 4}), "middle range read");
    check(read_file_range(path, 6, 0).empty(), "empty range at end of file");
    check(read_file_range(path, 4, 2) == std::vector<uint8_t>({4, 5}), "range ending exactly at EOF");

    check(range_read_throws(path, 6, 1), "range starting at EOF throws");
    check(range_read_throws(path, 7, 0), "range starting after EOF throws");
    check(range_read_throws(path, 4, 3), "range crossing EOF throws");
    check(range_read_throws(path, (std::numeric_limits<uint64_t>::max)(), 1), "huge offset throws runtime_error");
    check(range_read_throws(path, 3, (std::numeric_limits<size_t>::max)()), "huge size throws runtime_error");
    check(range_read_throws(dir.file("missing.bin"), 0, 1), "missing file throws runtime_error");
}

NFSU_TEST(file_writer_lifecycle) {
    const TempFolder dir("nfsu_test_file_writer");
    {
        FileWriter writer;
        check(!writer.is_open(), "default FileWriter is closed");
        check(!writer.write("x", 1), "closed writer rejects write");
        check(!writer.flush(), "closed writer rejects flush");
        check(writer.close(), "closing a closed writer succeeds");
    }

    const std::string path = dir.file("stream.bin");
    {
        FileWriter writer(path);
        check(writer.is_open(), "FileWriter opens output file");
        check(writer.write("abc", 3), "FileWriter writes");
        check(writer.flush(), "FileWriter flushes");
        FileWriter moved(std::move(writer));
        // The moved-from state is what is tested here and below.
        // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
        check(!writer.is_open() && moved.is_open(), "move construction transfers ownership");
        // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
        check(!writer.write("x", 1), "moved-from writer is closed");
        check(moved.write("def", 3), "moved-to writer writes");
        check(moved.close(), "moved-to writer closes");
        check(!moved.is_open() && moved.close(), "close is idempotent");
    }
    check(read_text_file(path) == std::optional<std::string>("abcdef"), "FileWriter result readable");

    FileWriter first(dir.file("first.bin"));
    FileWriter second(dir.file("second.bin"));
    check(first.is_open() && second.is_open(), "two writers open");
    first = std::move(second);
    // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
    check(!second.is_open() && first.is_open(), "move assignment transfers ownership");
    check(first.write("moved", 5), "move-assigned writer writes");
    check(first.close(), "move-assigned writer closes");
    check(read_text_file(dir.file("second.bin")) == std::optional<std::string>("moved"),
          "move-assigned writer writes to new path");

    FileWriter empty;
    first = std::move(empty);
    check(!first.is_open(), "move assignment from closed writer closes target");

    FileWriter failed(dir.file("missing/out.bin"));
    check(!failed.is_open(), "FileWriter open failure leaves closed state");
    check(!failed.write("x", 1), "failed writer rejects write");
    check(!failed.flush(), "failed writer rejects flush");
    check(failed.close(), "closing failed writer succeeds");

    FileWriter null_write(dir.file("empty.bin"));
    check(null_write.is_open() && !null_write.write(nullptr, 1), "null data with non-zero size is rejected");
    check(null_write.write(nullptr, 0), "zero-size write accepts null data");
    check(null_write.close(), "zero-size writer closes");
    check(file_exists(dir.file("empty.bin")) && read_file(dir.file("empty.bin")).empty(),
          "zero-size write creates empty file");
}

NFSU_TEST(file_copy_and_directories) {
    const TempFolder dir("nfsu_test_file_copy");
    const std::string source = dir.file("source.txt");
    const std::string destination = dir.file("destination.txt");
    check(write_text_file(source, "copy me"), "copy source written");
    check(copy_file(source, destination, kKeepTarget), "copy to new destination");
    check(read_text_file(destination) == std::optional<std::string>("copy me"), "copied content matches");

    check(write_text_file(destination, "existing"), "existing destination written");
    check(!copy_file(source, destination, kKeepTarget), "copy without overwrite refuses existing target");
    check(read_text_file(destination) == std::optional<std::string>("existing"),
          "refused copy leaves target untouched");
    check(copy_file(source, destination, kReplaceTarget), "copy with overwrite replaces target");
    check(read_text_file(destination) == std::optional<std::string>("copy me"), "overwritten copy content matches");
    check(!copy_file(dir.file("missing.txt"), dir.file("out.txt"), kReplaceTarget), "copy with missing source fails");
    check(!file_exists(dir.file("out.txt")), "failed copy creates no target");

    const std::string nested = dir.file("nested");
    check(make_directory(nested), "directory created");
    check(make_directory(nested), "making existing directory succeeds");
    check(!file_exists(nested), "directory is not a regular file");
    check(!remove_directory(dir.path()), "non-empty directory is not removed");
    check(!remove_directory(source), "regular file is not a directory to remove");
    const std::string inner = path_join(nested, "inner.txt");
    check(write_text_file(inner, "x"), "nested file written");
    check(!remove_directory(nested), "non-empty subdirectory is not removed");
    check(remove_file(inner), "nested file removed");
    check(remove_directory(nested), "empty directory removed");
    check(!remove_directory(nested), "removing missing directory fails");
    check(!remove_file(dir.file("missing.txt")), "removing missing file fails");
}

// A player's folder that the code page of Windows cannot spell. The standard library creates and looks: a function
// that took the bytes for another code page would find its own wrongly named files again.
NFSU_TEST(report_folder_names_file_helpers) {
    const TempFolder root("nfsu_test_file_names");
    const std::string folder = root.file(kForeignName);
    const std::filesystem::path on_disk = system_path(folder);
    std::filesystem::create_directory(on_disk);
    const std::string file = path_join(folder, kForeignName);
    std::ofstream(system_path(file)) << "12345";

    uint64_t size = 0;
    check(file_exists(file) && file_size(file, size) && size == 5, "the file is found");
    check(read_text_file(file) == std::optional<std::string>("12345"), "read as text");
    if (file_exists(file)) {
        check(read_file(file).size() == 5 && read_file_range(file, 1, 2) == std::vector<uint8_t>{'2', '3'}, "read");
        check(audio::MappedFile(file).view().size == 5, "mapped");
    }
    check(audio::MappedFile(audio::Utf8Path{file}).view().size == 5, "mapped as Utf8Path");
    for (const std::vector<DirEntry>& entries :
         {list_directory(folder), list_directory(folder, "Spiele*"), list_directory_utf8(folder)})
        check(entries.size() == 1 && entries[0].name == kForeignName && entries[0].size == 5, "listed in UTF-8");

    const std::string copy = path_join(folder, "copy \xd0\x96"), moved = path_join(folder, "moved \xd0\x96");
    check(copy_file(file, copy, kKeepTarget) && std::filesystem::exists(system_path(copy)), "copied");
    check(replace_file(copy, moved) && std::filesystem::exists(system_path(moved)), "renamed");
    check(remove_file(moved) && !std::filesystem::exists(system_path(moved)), "removed");
    check(write_text_file(copy, "x") && std::filesystem::exists(system_path(copy)), "written");
    const std::string inner = path_join(folder, "inner \xd0\x96");
    check(make_directory(inner) && std::filesystem::is_directory(system_path(inner)), "folder made");
    check(remove_directory(inner) && !std::filesystem::exists(system_path(inner)), "folder removed");

    std::filesystem::remove_all(on_disk);
}

NFSU_TEST(file_path_case_insensitive) {
    const TempFolder dir("nfsu_test_file_case");
    dir.write("CaseName.TXT", "Payload");
    check(file_exists(dir.file("casename.txt")), "file_exists ignores case");
    check(read_text_file(dir.file("CASENAME.txt")) == std::optional<std::string>("Payload"),
          "read_text_file resolves case-insensitively");
    const std::vector<uint8_t> expected = {'P', 'a', 'y', 'l', 'o', 'a', 'd'};
    check(read_file(dir.file("casename.TXT")) == expected, "read_file resolves case-insensitively");

    const std::string sub = dir.file("SubDir");
    const std::string inner = path_join(sub, "Inner.TXT");
    check(make_directory(sub), "mixed-case directory created");
    check(write_text_file(inner, "Nested"), "nested file written");
    check(file_exists(dir.file("subdir/inner.txt")), "nested lookup ignores case");
    check(read_text_file(dir.file("subdir/inner.txt")) == std::optional<std::string>("Nested"),
          "nested read ignores case");

    check(!file_exists(dir.file("missing.txt")), "missing file still absent");
    check(remove_file(inner), "nested file removed");
    check(remove_directory(dir.file("subdir")), "remove_directory resolves case-insensitively");
}

NFSU_TEST(file_path_spellings) {
    const TempFolder dir("nfsu_test_file_spellings");
    dir.write("CaseName.TXT", "Payload");
    const std::string sub = dir.file("SubDir");
    const std::string inner = path_join(sub, "Inner.TXT");
    check(make_directory(sub), "mixed-case directory created");
    check(write_text_file(inner, "Nested"), "nested file written");

    check(read_text_file(dir.path() + "//CaseName.TXT") == std::optional<std::string>("Payload"),
          "repeated separators are accepted");
    check(read_text_file(dir.path() + "/./casename.txt") == std::optional<std::string>("Payload"),
          "dot component is accepted");
    check(read_text_file(dir.path() + "/SubDir/../CaseName.TXT") == std::optional<std::string>("Payload"),
          "parent component is resolved");
    check(read_text_file(dir.path() + "/subdir/../casename.txt") == std::optional<std::string>("Payload"),
          "parent component with case mismatch is resolved");
    check(read_text_file(dir.path() + "\\casename.txt") == std::optional<std::string>("Payload"),
          "backslash separators are converted");

    const std::string file_path = dir.file("CaseName.TXT");
    check(!file_exists(file_path + "/"), "trailing slash does not turn a file into an existing file");
    check(!read_text_file(file_path + "/").has_value(), "trailing slash file is not readable as text");
    check(file_read_throws(file_path + "/"), "trailing slash file read throws");
    check(!write_file(file_path + "/", "x", 1), "trailing slash file is not writable");
    const std::vector<DirEntry> listed = list_directory(sub + "/");
    check(listed.size() == 1 && listed[0].name == "Inner.TXT", "directory with trailing slash can be listed");

#ifndef _WIN32
    check_posix_lookup(dir, file_path);
#endif
    check(remove_file(inner), "nested file removed");
    check(remove_directory(sub), "empty directory removed");
}

NFSU_TEST(file_write_errors) {
#ifdef __linux__
    check(!write_file("/dev/full", "x", 1), "write_file reports /dev/full failure");
    FileWriter writer("/dev/full");
    if (writer.is_open()) {
        const bool wrote = writer.write("payload", 7);
        const bool flushed = writer.flush();
        check(!wrote || !flushed, "FileWriter reports /dev/full write or flush failure");
        check(!flushed, "FileWriter flush reports /dev/full failure");
        writer.close();
    }
#endif
}

}  // namespace nfsu::test
