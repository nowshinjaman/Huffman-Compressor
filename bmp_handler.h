// bmp_handler.h - compressing and decompressing BMP images (8, 24 and 32-bit)
#ifndef BMP_HANDLER_H
#define BMP_HANDLER_H

#include <string>
#include "common.h"

class BmpHandler {
public:
    // If 'report' is given, it gets the code table, the average code length and the image type.
    static Bytes pack(const Bytes& original, Report* report = 0);
    static Bytes unpack(const Bytes& packed);
    static Report compressFile(const std::string& inPath, const std::string& outPath);
    static Report decompressFile(const std::string& inPath, const std::string& outPath);

private:
    // Checks the BMP header and returns where the pixels start.
    // 'bitsPerPixel' is set to 8, 24 or 32.
    static uint32_t checkBmp(const Bytes& data, uint32_t* bitsPerPixel);
};

#endif
