// huffman.h - the Huffman coding engine, shared by text and BMP files
#ifndef HUFFMAN_H
#define HUFFMAN_H

#include <memory>
#include <string>
#include <unordered_map>
#include "common.h"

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

#endif
