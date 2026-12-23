// main.cpp - the menu you see on the screen
#include <iomanip>
#include <iostream>
#include <sstream>
#include "bmp_handler.h"
#include "file_utils.h"
#include "text_handler.h"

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
