// file_utils.cpp
#include "file_utils.h"
#include <cctype>
#include <fstream>

namespace fileutils {

// Reads the whole file as raw bytes (binary mode, so nothing gets changed on the way).
Bytes readFile(const std::string& path) {
    std::ifstream file(path.c_str(), std::ios::binary);
    if (!file) throw std::runtime_error("Cannot open file: " + path);

    file.seekg(0, std::ios::end);
    std::streamoff size = file.tellg();
    file.seekg(0, std::ios::beg);

    Bytes data(static_cast<size_t>(size));
    if (size > 0) file.read(reinterpret_cast<char*>(&data[0]), size);
    if (!file && size > 0) throw std::runtime_error("Could not read the whole file: " + path);
    return data;
}

void writeFile(const std::string& path, const Bytes& data) {
    std::ofstream file(path.c_str(), std::ios::binary | std::ios::trunc);
    if (!file) throw std::runtime_error("Cannot create file: " + path);
    if (!data.empty())
        file.write(reinterpret_cast<const char*>(&data[0]), static_cast<std::streamsize>(data.size()));
    if (!file) throw std::runtime_error("Could not write file: " + path);
}

bool fileExists(const std::string& path) {
    std::ifstream file(path.c_str(), std::ios::binary);
    return file.good();
}

// True if the name ends with the given extension. Capital letters do not matter.
bool hasExtension(const std::string& path, const std::string& ext) {
    if (path.size() < ext.size()) return false;
    std::string ending = path.substr(path.size() - ext.size());
    for (size_t i = 0; i < ending.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(ending[i])) !=
            std::tolower(static_cast<unsigned char>(ext[i])))
            return false;
    }
    return true;
}

// Removes spaces at both ends and the quote marks Windows adds with "Copy as path".
std::string trim(const std::string& text) {
    size_t start = 0;
    size_t end = text.size();
    while (start < end && std::isspace(static_cast<unsigned char>(text[start]))) ++start;
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;

    std::string result = text.substr(start, end - start);
    if (result.size() >= 2) {
        char first = result[0];
        char last = result[result.size() - 1];
        if ((first == '"' && last == '"') || (first == '\'' && last == '\''))
            result = result.substr(1, result.size() - 2);
    }
    return result;
}

std::string compressedName(const std::string& inputPath) {
    return inputPath + ".huf";
}

// notes.txt.huf becomes notes_decompressed.txt, so the original file is never overwritten.
std::string decompressedName(const std::string& inputPath) {
    std::string name = inputPath;
    if (hasExtension(name, ".huf")) name = name.substr(0, name.size() - 4);

    size_t lastSlash = name.find_last_of("/\\");
    size_t lastDot = name.find_last_of('.');
    bool noExtension = (lastDot == std::string::npos) ||
                       (lastSlash != std::string::npos && lastDot < lastSlash);
    if (noExtension) return name + "_decompressed";
    return name.substr(0, lastDot) + "_decompressed" + name.substr(lastDot);
}

bool filesIdentical(const std::string& a, const std::string& b) {
    return readFile(a) == readFile(b);
}

}
