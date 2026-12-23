// text_handler.h - compressing and decompressing .txt files
#ifndef TEXT_HANDLER_H
#define TEXT_HANDLER_H

#include <string>
#include "common.h"

class TextHandler {
public:
    // If 'report' is given, it gets the code table and the average code length.
    static Bytes pack(const Bytes& original, Report* report = 0);
    static Bytes unpack(const Bytes& packed);
    static Report compressFile(const std::string& inPath, const std::string& outPath);
    static Report decompressFile(const std::string& inPath, const std::string& outPath);
};

#endif
