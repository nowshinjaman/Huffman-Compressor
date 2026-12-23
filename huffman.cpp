// huffman.cpp - how the Huffman engine works
#include "huffman.h"
#include <algorithm>
#include <queue>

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
