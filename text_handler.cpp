// text_handler.cpp
#include "text_handler.h"
#include "file_utils.h"
#include "huffman.h"

// A compressed text file looks like this: [HUFF][type 1][Huffman data of the whole file]
Bytes TextHandler::pack(const Bytes& original, Report* report) {
    HuffmanEngine engine;
    Bytes out;
    writeFileMark(out, textType);

    Bytes block = engine.encode(original);
    out.insert(out.end(), block.begin(), block.end());

    if (report) {
        report->codes = engine.codeRows();
        report->avgBitsPerByte = averageBits(report->codes);
    }
    return out;
}

Bytes TextHandler::unpack(const Bytes& packed) {
    size_t pos = 0;
    checkFileMark(packed, textType, pos);
    HuffmanEngine engine;
    return engine.decode(packed, pos);
}

Report TextHandler::compressFile(const std::string& inPath, const std::string& outPath) {
    if (!fileutils::hasExtension(inPath, ".txt"))
        throw std::runtime_error("Wrong file type: text mode needs a .txt file.");

    Bytes original = fileutils::readFile(inPath);

    Report report;
    Clock::time_point startCompress = Clock::now();
    Bytes packed = pack(original, &report);
    report.compressTime = millisecondsSince(startCompress);

    report.sizeBefore = original.size();
    report.sizeAfter = packed.size();
    if (!original.empty()) {
        double ratio = static_cast<double>(packed.size()) / static_cast<double>(original.size());
        report.savedPercent = (1.0 - ratio) * 100.0;
    }

    // Unpack it again right now and compare, to be sure that nothing was lost.
    Clock::time_point startDecompress = Clock::now();
    Bytes check = unpack(packed);
    report.decompressTime = millisecondsSince(startDecompress);
    report.lossless = (check == original);

    fileutils::writeFile(outPath, packed);
    report.savedAs = outPath;
    return report;
}

Report TextHandler::decompressFile(const std::string& inPath, const std::string& outPath) {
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
