// common.h - things every other file needs
#ifndef COMMON_H
#define COMMON_H

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

// A file is just a long list of bytes (numbers from 0 to 255).
typedef std::vector<uint8_t> Bytes;

// Every compressed file starts with the letters HUFF so we can recognise our own files.
// The next byte says what is inside: 1 = text file, 2 = BMP image.
static const uint8_t magicLetters[4] = {'H', 'U', 'F', 'F'};
static const uint8_t textType = 1;
static const uint8_t bmpType = 2;

// One row of the code table: a byte value, how many times it appears, and its code.
struct CodeRow {
    uint8_t symbol;
    uint64_t count;
    std::string code;
    CodeRow() : symbol(0), count(0) {}
};

// Everything we want to tell the user after compressing or decompressing a file.
struct Report {
    uint64_t sizeBefore;
    uint64_t sizeAfter;
    double savedPercent;
    bool lossless;               // true if decompressing gave back exactly the original
    std::string savedAs;         // name of the file we wrote
    double compressTime;         // in milliseconds
    double decompressTime;       // in milliseconds
    double avgBitsPerByte;       // average code length (a normal byte uses 8 bits)
    std::string imageType;       // for example "24-bit BMP (true color)"
    std::vector<CodeRow> codes;  // most common byte first

    Report() : sizeBefore(0), sizeAfter(0), savedPercent(0.0), lossless(false),
               compressTime(0.0), decompressTime(0.0), avgBitsPerByte(0.0) {}
};

// For measuring how long something takes.
typedef std::chrono::steady_clock Clock;

inline double millisecondsSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

// Average number of bits the codes use for one original byte.
inline double averageBits(const std::vector<CodeRow>& codes) {
    double totalBits = 0.0;
    double totalBytes = 0.0;
    for (size_t i = 0; i < codes.size(); ++i) {
        totalBits += static_cast<double>(codes[i].count) * static_cast<double>(codes[i].code.size());
        totalBytes += static_cast<double>(codes[i].count);
    }
    if (totalBytes == 0.0) return 0.0;
    return totalBits / totalBytes;
}

// Writes a number as 'howMany' bytes, smallest part first.
inline void writeNumber(Bytes& out, uint64_t number, int howMany) {
    for (int i = 0; i < howMany; ++i)
        out.push_back(static_cast<uint8_t>((number >> (8 * i)) & 0xFF));
}

// Reads a number written by writeNumber and moves 'pos' forward.
inline uint64_t readNumber(const Bytes& in, size_t& pos, int howMany) {
    if (pos + static_cast<size_t>(howMany) > in.size())
        throw std::runtime_error("The compressed file is damaged (data ends too early).");
    uint64_t number = 0;
    for (int i = 0; i < howMany; ++i)
        number |= static_cast<uint64_t>(in[pos + i]) << (8 * i);
    pos += howMany;
    return number;
}

// Puts the HUFF letters and the type byte at the start of a new compressed file.
inline void writeFileMark(Bytes& out, uint8_t type) {
    for (int i = 0; i < 4; ++i) out.push_back(magicLetters[i]);
    out.push_back(type);
}

// Checks the letters and the type, then moves 'pos' past these 5 bytes.
inline void checkFileMark(const Bytes& in, uint8_t expectedType, size_t& pos) {
    bool lettersOk = in.size() >= 5 && in[0] == magicLetters[0] && in[1] == magicLetters[1] &&
                     in[2] == magicLetters[2] && in[3] == magicLetters[3];
    if (!lettersOk)
        throw std::runtime_error("This is not a file made by this compressor.");

    uint8_t type = in[4];
    if (type != expectedType) {
        if (type == textType)
            throw std::runtime_error("This archive holds a TEXT file. Use the text decompressor (option 2).");
        if (type == bmpType)
            throw std::runtime_error("This archive holds a BMP image. Use the image decompressor (option 4).");
        throw std::runtime_error("Unknown archive type.");
    }
    pos = 5;
}

#endif
