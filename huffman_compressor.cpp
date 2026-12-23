// Text and BMP Image Compressor Using Huffman Coding (single-file version)
// Build: g++ -std=c++11 -O2 -o huffman huffman_compressor.cpp

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <queue>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

// Things every other file needs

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

// The Huffman coding engine, shared by text and BMP files

class HuffmanEngine {
public:
    // Shrinks a list of bytes. The result contains:
    //   the original length (8 bytes), how many different byte values there are (2 bytes),
    //   each different byte value with its count (5 bytes each), and then the packed codes.
    Bytes encode(const Bytes& data);

    // Does the opposite of encode. 'pos' is where our block starts inside 'in'.
    Bytes decode(const Bytes& in, size_t pos) const;

    // The code of every byte value from the last encode() call.
    const std::unordered_map<uint8_t, std::string>& codeTable() const { return codeTable_; }

    // The same codes as a list, most common byte first.
    const std::vector<CodeRow>& codeRows() const { return rows_; }

private:
    // One circle of the Huffman tree.
    struct Node {
        uint8_t symbol;
        uint64_t freq;
        uint32_t tieBreaker;   // decides who goes first when two counts are equal
        std::unique_ptr<Node> left;
        std::unique_ptr<Node> right;
        Node() : symbol(0), freq(0), tieBreaker(0) {}
        bool isLeaf() const { return !left && !right; }
    };

    static std::unique_ptr<Node> buildTree(const uint64_t freq[256]);
    static void fillCodes(const Node* node, const std::string& pathSoFar,
                          std::unordered_map<uint8_t, std::string>& table);

    std::unordered_map<uint8_t, std::string> codeTable_;   // byte -> its binary code
    std::vector<CodeRow> rows_;                             // same table, sorted for showing
};

// How the Huffman engine works

// Used to sort the code table: most common byte first, then by byte value.
static bool moreCommon(const CodeRow& a, const CodeRow& b) {
    if (a.count != b.count) return a.count > b.count;
    return a.symbol < b.symbol;
}

// Builds the Huffman tree. We keep the circles in a priority queue where the
// circle with the smallest count always comes out first. We take out the two
// smallest, join them under a new parent (count = sum of both) and put the parent
// back. When only one circle is left, that is the top of the tree.
std::unique_ptr<HuffmanEngine::Node> HuffmanEngine::buildTree(const uint64_t freq[256]) {
    struct SmallestFirst {
        bool operator()(const Node* a, const Node* b) const {
            if (a->freq != b->freq) return a->freq > b->freq;
            return a->tieBreaker > b->tieBreaker;
        }
    };
    std::priority_queue<Node*, std::vector<Node*>, SmallestFirst> queue;

    // one circle for every byte value that really appears
    for (int value = 0; value < 256; ++value) {
        if (freq[value] == 0) continue;
        Node* leaf = new Node();
        leaf->symbol = static_cast<uint8_t>(value);
        leaf->freq = freq[value];
        leaf->tieBreaker = static_cast<uint32_t>(value);
        queue.push(leaf);
    }
    if (queue.empty()) return std::unique_ptr<Node>();

    uint32_t nextTieBreaker = 256;
    while (queue.size() > 1) {
        Node* first = queue.top();
        queue.pop();
        Node* second = queue.top();
        queue.pop();

        Node* parent = new Node();
        parent->freq = first->freq + second->freq;
        parent->tieBreaker = nextTieBreaker++;
        parent->left.reset(first);
        parent->right.reset(second);
        queue.push(parent);
    }
    return std::unique_ptr<Node>(queue.top());
}

// Walks down the tree. Going left adds a 0 to the path, going right adds a 1.
// When we reach a leaf, the path we collected is the code for that byte.
void HuffmanEngine::fillCodes(const Node* node, const std::string& pathSoFar,
                              std::unordered_map<uint8_t, std::string>& table) {
    if (node->isLeaf()) {
        // If the file has only one kind of byte there is no path at all, so we use "0".
        table[node->symbol] = pathSoFar.empty() ? std::string("0") : pathSoFar;
        return;
    }
    fillCodes(node->left.get(), pathSoFar + '0', table);
    fillCodes(node->right.get(), pathSoFar + '1', table);
}

Bytes HuffmanEngine::encode(const Bytes& data) {
    // Step 1: count how many times each byte value appears.
    uint64_t freq[256];
    for (int i = 0; i < 256; ++i) freq[i] = 0;
    for (size_t i = 0; i < data.size(); ++i) ++freq[data[i]];

    // Step 2: write the counts first, so the decoder can build the very same tree later.
    Bytes out;
    writeNumber(out, data.size(), 8);

    int different = 0;
    for (int value = 0; value < 256; ++value)
        if (freq[value] > 0) ++different;
    writeNumber(out, static_cast<uint64_t>(different), 2);

    for (int value = 0; value < 256; ++value) {
        if (freq[value] == 0) continue;
        if (freq[value] > 0xFFFFFFFFULL)
            throw std::runtime_error("File is too large (one byte value appears over 4 billion times).");
        out.push_back(static_cast<uint8_t>(value));
        writeNumber(out, freq[value], 4);
    }

    codeTable_.clear();
    rows_.clear();
    if (data.empty()) return out;

    // Step 3: build the tree and get a code for every byte value.
    std::unique_ptr<Node> root = buildTree(freq);
    fillCodes(root.get(), "", codeTable_);

    // Keep a sorted copy of the table so we can show it to the user.
    for (int value = 0; value < 256; ++value) {
        if (freq[value] == 0) continue;
        CodeRow row;
        row.symbol = static_cast<uint8_t>(value);
        row.count = freq[value];
        row.code = codeTable_[row.symbol];
        rows_.push_back(row);
    }
    std::sort(rows_.begin(), rows_.end(), moreCommon);

    // Quick lookup: codeOf[value] gives the code of that byte value.
    std::vector<const std::string*> codeOf(256, static_cast<const std::string*>(0));
    for (std::unordered_map<uint8_t, std::string>::const_iterator it = codeTable_.begin();
         it != codeTable_.end(); ++it)
        codeOf[it->first] = &it->second;

    // Step 4: replace every byte by its code. A computer can only save whole bytes
    // (8 bits), so we collect the bits and save them 8 at a time.
    uint8_t current = 0;
    int bitsInCurrent = 0;
    for (size_t i = 0; i < data.size(); ++i) {
        const std::string& code = *codeOf[data[i]];
        for (size_t k = 0; k < code.size(); ++k) {
            current = static_cast<uint8_t>((current << 1) | (code[k] == '1' ? 1 : 0));
            ++bitsInCurrent;
            if (bitsInCurrent == 8) {
                out.push_back(current);
                current = 0;
                bitsInCurrent = 0;
            }
        }
    }
    // The last byte may be only partly filled, so we fill the rest with zeros.
    // This is safe because the decoder knows the original length and stops in time.
    if (bitsInCurrent > 0)
        out.push_back(static_cast<uint8_t>(current << (8 - bitsInCurrent)));
    return out;
}

Bytes HuffmanEngine::decode(const Bytes& in, size_t pos) const {
    const char* damaged = "The compressed file is damaged.";

    // Step 1: read the counts that encode() saved at the start.
    uint64_t length = readNumber(in, pos, 8);
    uint64_t different = readNumber(in, pos, 2);
    if (different > 256) throw std::runtime_error(damaged);

    uint64_t freq[256];
    for (int i = 0; i < 256; ++i) freq[i] = 0;
    uint64_t total = 0;
    for (uint64_t n = 0; n < different; ++n) {
        uint64_t value = readNumber(in, pos, 1);
        uint64_t count = readNumber(in, pos, 4);
        if (count == 0 || freq[value] != 0) throw std::runtime_error(damaged);
        freq[value] = count;
        total += count;
    }

    Bytes result;
    if (length == 0) return result;
    if (different == 0 || total != length) throw std::runtime_error(damaged);

    // Every original byte needs at least one bit, so a bigger length means a broken file.
    uint64_t bitsAvailable = static_cast<uint64_t>(in.size() - pos) * 8;
    if (length > bitsAvailable) throw std::runtime_error(damaged);

    // Step 2: build the same tree as the encoder did.
    std::unique_ptr<Node> root = buildTree(freq);
    result.reserve(static_cast<size_t>(length));

    // Step 3: read the bits one by one. Start at the top of the tree, go left for 0
    // and right for 1 until we reach a leaf. That leaf is the next original byte.
    uint64_t bitNumber = 0;
    for (uint64_t i = 0; i < length; ++i) {
        const Node* node = root.get();
        if (node->isLeaf()) {
            ++bitNumber;    // only one kind of byte: each one used a single bit
        } else {
            while (!node->isLeaf()) {
                if (bitNumber >= bitsAvailable) throw std::runtime_error(damaged);
                int bit = (in[pos + static_cast<size_t>(bitNumber / 8)] >> (7 - bitNumber % 8)) & 1;
                ++bitNumber;
                node = bit ? node->right.get() : node->left.get();
            }
        }
        result.push_back(node->symbol);
    }
    return result;
}

// Small helpers for files and file names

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

// Compressing and decompressing .txt files

class TextHandler {
public:
    // If 'report' is given, it gets the code table and the average code length.
    static Bytes pack(const Bytes& original, Report* report = 0);
    static Bytes unpack(const Bytes& packed);
    static Report compressFile(const std::string& inPath, const std::string& outPath);
    static Report decompressFile(const std::string& inPath, const std::string& outPath);
};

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

// Compressing and decompressing BMP images (8, 24 and 32-bit)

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

// The menu you see on the screen

// Prints a question and reads the answer. Returns false if there is no more input.
static bool ask(const std::string& question, std::string& answer) {
    std::cout << question;
    std::string line;
    if (!std::getline(std::cin, line)) return false;
    answer = fileutils::trim(line);
    return true;
}

static void showMenu() {
    std::cout << "\nHuffman Coding File Compressor\n\n"
              << "1. Compress a text file (.txt)\n"
              << "2. Decompress a text file (.huf)\n"
              << "3. Compress a BMP image (.bmp, 8, 24 or 32-bit)\n"
              << "4. Decompress a BMP image (.huf)\n"
              << "5. Compare two files (are they identical?)\n"
              << "0. Exit\n\n";
}

// A readable name for a byte value, like 'e', SPACE, \n or 0xFF.
static std::string symbolName(uint8_t c) {
    if (c == ' ') return "SPACE";
    if (c == '\n') return "\\n (newline)";
    if (c == '\r') return "\\r (return)";
    if (c == '\t') return "\\t (tab)";
    if (c > 32 && c < 127) return std::string("'") + static_cast<char>(c) + "'";

    std::ostringstream hex;
    hex << "0x" << std::hex << std::uppercase << std::setw(2) << std::setfill('0') << static_cast<int>(c);
    return hex.str();
}

// Shows the most common bytes and the short codes they got.
static void showCodeTable(const std::vector<CodeRow>& codes) {
    if (codes.empty()) return;

    const size_t maxRows = 15;
    std::cout << "\nHuffman code table (most common first)\n"
              << std::left
              << std::setw(14) << "Symbol"
              << std::setw(12) << "Count"
              << std::setw(6) << "Bits"
              << "Code\n";

    for (size_t i = 0; i < codes.size() && i < maxRows; ++i) {
        std::string code = codes[i].code;
        if (code.size() > 32) code = code.substr(0, 32) + "...";
        std::cout << std::setw(14) << symbolName(codes[i].symbol)
                  << std::setw(12) << codes[i].count
                  << std::setw(6) << codes[i].code.size()
                  << code << "\n";
    }
    if (codes.size() > maxRows)
        std::cout << "... and " << (codes.size() - maxRows)
                  << " more (rarer values get longer codes)\n";
    std::cout << std::right;
}

static void showCompressReport(const Report& r) {
    std::cout << "\nCompression result\n";
    if (!r.imageType.empty())
        std::cout << "Image type      : " << r.imageType << "\n";
    std::cout << "Original size   : " << r.sizeBefore << " bytes\n"
              << "Compressed size : " << r.sizeAfter << " bytes\n"
              << std::fixed << std::setprecision(2)
              << "Space saved     : " << r.savedPercent << " %\n";
    if (!r.codes.empty())
        std::cout << "Average code    : " << r.avgBitsPerByte << " bits per byte (a normal byte uses 8)\n";
    std::cout << "Compress time   : " << r.compressTime << " ms\n"
              << "Decompress time : " << r.decompressTime << " ms (measured during the lossless check)\n"
              << "Lossless check  : " << (r.lossless ? "PASSED (decompressed data == original)" : "FAILED") << "\n"
              << "Saved as        : " << r.savedAs << "\n";
    showCodeTable(r.codes);
}

static void showDecompressReport(const Report& r) {
    std::cout << "\nDecompression result\n"
              << "Compressed size : " << r.sizeBefore << " bytes\n"
              << "Restored size   : " << r.sizeAfter << " bytes\n"
              << std::fixed << std::setprecision(2)
              << "Decompress time : " << r.decompressTime << " ms\n"
              << "Saved as        : " << r.savedAs << "\n"
              << "Tip: use option 5 to compare it with your original file.\n";
}

// If the file already exists, ask before replacing it.
static bool okToOverwrite(const std::string& path) {
    if (!fileutils::fileExists(path)) return true;

    std::string answer;
    if (!ask("File \"" + path + "\" already exists. Overwrite? (y/n): ", answer)) return false;
    return !answer.empty() && (answer[0] == 'y' || answer[0] == 'Y');
}

static void compressMenuChoice(bool isText) {
    std::string inPath;
    if (!ask(isText ? "Path of the .txt file: " : "Path of the .bmp file: ", inPath)) return;

    if (!fileutils::hasExtension(inPath, isText ? ".txt" : ".bmp"))
        throw std::runtime_error(isText ? "Wrong file type: text mode needs a .txt file."
                                        : "Wrong file type: image mode needs a .bmp file.");

    std::string outPath = fileutils::compressedName(inPath);
    if (!okToOverwrite(outPath)) {
        std::cout << "Cancelled. Nothing was changed.\n";
        return;
    }

    Report report = isText ? TextHandler::compressFile(inPath, outPath)
                           : BmpHandler::compressFile(inPath, outPath);
    showCompressReport(report);
}

static void decompressMenuChoice(bool isText) {
    std::string inPath;
    if (!ask("Path of the compressed .huf file: ", inPath)) return;

    if (!fileutils::hasExtension(inPath, ".huf"))
        throw std::runtime_error("Wrong file type: please choose a compressed .huf file.");

    std::string outPath = fileutils::decompressedName(inPath);
    if (!okToOverwrite(outPath)) {
        std::cout << "Cancelled. Nothing was changed.\n";
        return;
    }

    Report report = isText ? TextHandler::decompressFile(inPath, outPath)
                           : BmpHandler::decompressFile(inPath, outPath);
    showDecompressReport(report);
}

static void compareMenuChoice() {
    std::string first, second;
    if (!ask("First file  (original)    : ", first)) return;
    if (!ask("Second file (decompressed): ", second)) return;

    if (fileutils::filesIdentical(first, second))
        std::cout << "\nRESULT: the files are IDENTICAL - no data was lost.\n";
    else
        std::cout << "\nRESULT: the files are DIFFERENT.\n";
}

int main() {
    while (true) {
        showMenu();

        std::string choice;
        if (!ask("Enter your choice: ", choice)) break;
        if (choice == "0") break;

        // If anything goes wrong inside, we print a friendly message instead of crashing.
        try {
            if (choice == "1") compressMenuChoice(true);
            else if (choice == "2") decompressMenuChoice(true);
            else if (choice == "3") compressMenuChoice(false);
            else if (choice == "4") decompressMenuChoice(false);
            else if (choice == "5") compareMenuChoice();
            else std::cout << "Please type a number from 0 to 5.\n";
        } catch (const std::exception& e) {
            std::cout << "\n[Error] " << e.what() << "\n";
        }
    }
    std::cout << "Goodbye!\n";
    return 0;
}
