// bmp_handler.cpp
#include "bmp_handler.h"
#include <sstream>
#include "file_utils.h"
#include "huffman.h"

// Reads a number from a fixed place inside the BMP header.
static uint32_t numberAt(const Bytes& data, size_t offset, int howMany) {
    uint32_t number = 0;
    for (int i = 0; i < howMany; ++i)
        number |= static_cast<uint32_t>(data[offset + i]) << (8 * i);
    return number;
}

static std::string imageTypeName(uint32_t bitsPerPixel) {
    if (bitsPerPixel == 8) return "8-bit BMP (uses a color palette)";
    if (bitsPerPixel == 24) return "24-bit BMP (true color)";
    return "32-bit BMP (true color + transparency)";
}

// A BMP file is a "label" (the header, and the color palette for 8-bit images)
// followed by the pixels. This function checks the label and tells us where the
// pixels start. We keep everything before that point exactly as it is.
uint32_t BmpHandler::checkBmp(const Bytes& data, uint32_t* bitsPerPixel) {
    if (data.size() < 54)
        throw std::runtime_error("This file is too small to be a BMP image.");
    if (data[0] != 'B' || data[1] != 'M')
        throw std::runtime_error("Wrong file type: this is not a BMP image (no 'BM' mark at the start).");
    if (numberAt(data, 14, 4) < 40)
        throw std::runtime_error("This BMP uses an old header format that is not supported.");

    uint32_t bpp = numberAt(data, 28, 2);
    if (bpp != 8 && bpp != 24 && bpp != 32) {
        std::ostringstream message;
        message << "Supported BMP types are 8-bit, 24-bit and 32-bit (this one is " << bpp << "-bit).";
        throw std::runtime_error(message.str());
    }

    // 0 means no compression, 3 only means "bit masks" (a detail of the header).
    uint32_t compression = numberAt(data, 30, 4);
    if (compression != 0 && compression != 3)
        throw std::runtime_error("This BMP is already compressed inside; only uncompressed BMPs are supported.");

    uint32_t pixelStart = numberAt(data, 10, 4);
    if (pixelStart < 54 || pixelStart > data.size())
        throw std::runtime_error("The BMP header is damaged (bad pixel data position).");

    if (bitsPerPixel) *bitsPerPixel = bpp;
    return pixelStart;
}

// A compressed BMP looks like this:
// [HUFF][type 2][label length, 4 bytes][the label, unchanged][Huffman data of the pixels]
Bytes BmpHandler::pack(const Bytes& original, Report* report) {
    uint32_t bpp = 0;
    uint32_t labelLength = checkBmp(original, &bpp);
    Bytes label(original.begin(), original.begin() + labelLength);
    Bytes pixels(original.begin() + labelLength, original.end());

    HuffmanEngine engine;
    Bytes out;
    writeFileMark(out, bmpType);
    writeNumber(out, labelLength, 4);
    out.insert(out.end(), label.begin(), label.end());

    Bytes block = engine.encode(pixels);
    out.insert(out.end(), block.begin(), block.end());

    if (report) {
        report->codes = engine.codeRows();
        report->avgBitsPerByte = averageBits(report->codes);
        report->imageType = imageTypeName(bpp);
    }
    return out;
}

Bytes BmpHandler::unpack(const Bytes& packed) {
    size_t pos = 0;
    checkFileMark(packed, bmpType, pos);

    uint64_t labelLength = readNumber(packed, pos, 4);
    if (labelLength < 54 || pos + labelLength > packed.size())
        throw std::runtime_error("The compressed file is damaged (bad BMP header).");

    // first the label, then the pixels
    Bytes result(packed.begin() + pos, packed.begin() + pos + static_cast<size_t>(labelLength));
    pos += static_cast<size_t>(labelLength);

    HuffmanEngine engine;
    Bytes pixels = engine.decode(packed, pos);
    result.insert(result.end(), pixels.begin(), pixels.end());
    return result;
}

Report BmpHandler::compressFile(const std::string& inPath, const std::string& outPath) {
    if (!fileutils::hasExtension(inPath, ".bmp"))
        throw std::runtime_error("Wrong file type: image mode needs a .bmp file.");

    Bytes original = fileutils::readFile(inPath);

    Report report;
    Clock::time_point startCompress = Clock::now();
    Bytes packed = pack(original, &report);
    report.compressTime = millisecondsSince(startCompress);

    report.sizeBefore = original.size();
    report.sizeAfter = packed.size();
    double ratio = static_cast<double>(packed.size()) / static_cast<double>(original.size());
    report.savedPercent = (1.0 - ratio) * 100.0;

    // Unpack it again right now and compare, to be sure that nothing was lost.
    Clock::time_point startDecompress = Clock::now();
    Bytes check = unpack(packed);
    report.decompressTime = millisecondsSince(startDecompress);
    report.lossless = (check == original);

    fileutils::writeFile(outPath, packed);
    report.savedAs = outPath;
    return report;
}

Report BmpHandler::decompressFile(const std::string& inPath, const std::string& outPath) {
    if (!fileutils::hasExtension(inPath, ".huf"))
        throw std::runtime_error("Wrong file type: please choose a compressed .huf file.");

    Bytes packed = fileutils::readFile(inPath);

    Report report;
    Clock::time_point start = Clock::now();
    Bytes original = unpack(packed);
    report.decompressTime = millisecondsSince(start);

    fileutils::writeFile(outPath, original);
    report.sizeBefore = packed.size();
    report.sizeAfter = original.size();
    report.lossless = true;
    report.savedAs = outPath;
    return report;
}
