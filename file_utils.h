// file_utils.h - small helpers for files and file names
#ifndef FILE_UTILS_H
#define FILE_UTILS_H

#include <string>
#include "common.h"

namespace fileutils {

Bytes readFile(const std::string& path);
void writeFile(const std::string& path, const Bytes& data);
bool fileExists(const std::string& path);
bool hasExtension(const std::string& path, const std::string& ext);   // for example ".txt"
std::string trim(const std::string& text);                             // removes spaces and quote marks
std::string compressedName(const std::string& inputPath);              // notes.txt -> notes.txt.huf
std::string decompressedName(const std::string& inputPath);            // notes.txt.huf -> notes_decompressed.txt
bool filesIdentical(const std::string& a, const std::string& b);

}

#endif
