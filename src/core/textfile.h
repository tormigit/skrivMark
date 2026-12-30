#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// Reading, writing and encoding of text files. In memory, text is always UTF-8.
enum class Encoding { Utf8, Utf8Bom, Utf16LE, Utf16BE, CodePage };
enum class Eol { Lf, CrLf, Cr };

struct Decoded {
    std::string text;
    Encoding encoding = Encoding::Utf8;
    // False when saving could not give back the same bytes. Such a file is opened read-only.
    bool lossless = true;
};

Decoded decodeText(std::string_view bytes);
// Empty when a character does not exist in the encoding.
std::optional<std::string> encodeText(std::string_view text, Encoding encoding);
std::wstring encodingName(Encoding encoding);

Eol dominantEol(std::string_view text);  // LF when there are no line endings

std::wstring toWide(std::string_view utf8);
std::string toUtf8(std::wstring_view wide);

// These return a Windows error code; 0 is success.
unsigned long readFile(const std::wstring& path, std::string& bytes);
// Writes a temporary file next to the target and swaps it in.
unsigned long writeFileAtomic(const std::wstring& path, std::string_view bytes);

// Size and time of a file, to notice changes made by others.
struct FileStamp {
    uint64_t time = 0, size = 0;
    bool exists = false;
    bool operator==(const FileStamp&) const = default;
};
FileStamp fileStamp(const std::wstring& path);
uint64_t hashBytes(std::string_view bytes);

std::wstring fullPath(const std::wstring& path);
std::wstring finalPath(const std::wstring& path);  // with links resolved; same as fullPath if that fails
std::wstring folderOf(const std::wstring& path);   // without the last backslash, except for "C:\"
std::wstring fileNameOf(const std::wstring& path);

// The image file that `src` in a document refers to, or empty unless it is an
// image inside `folder`. Never touches paths outside the folder.
std::wstring localImage(const std::wstring& folder, std::string_view src);
std::string imageType(const std::wstring& path);  // MIME type, or empty
