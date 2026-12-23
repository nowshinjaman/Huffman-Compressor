# Text and BMP Image Compressor Using Huffman Coding (C++)

Console program that compresses and decompresses `.txt` files and uncompressed `.bmp` images
(8-bit, 24-bit and 32-bit) with no data loss. One shared Huffman engine is used for both file types.

## Two versions of the same program
| Version | Where | Build |
|---|---|---|
| Multi-file (clean design) | the `.cpp` / `.h` files in this folder | `g++ -std=c++11 -O2 -o huffman *.cpp` |
| Single file (easy to submit) | `single_file/huffman_compressor.cpp` | `g++ -std=c++11 -O2 -o huffman single_file/huffman_compressor.cpp` |

Do not put both versions in one Code::Blocks project (the same code would be defined twice).

## Files (multi-file version)
| File | Job |
|---|---|
| `huffman.h/.cpp` | Engine: count bytes, build tree (min-heap), make codes (hash map), encode, decode |
| `text_handler.h/.cpp` | .txt mode |
| `bmp_handler.h/.cpp` | .bmp mode: checks the header, saves header (+ palette) as-is, compresses only the pixel data |
| `file_utils.h/.cpp` | Binary file I/O, extension check, file-exists check, output file names |
| `common.h` | Shared types, timing helper, compressed-file layout |
| `main.cpp` | Console menu |
| `samples/` | sample.txt, sample.bmp (24-bit), sample_8bit.bmp, sample_32bit.bmp |

## Features
- Compress / decompress `.txt` and `.bmp` (8, 24, 32-bit), lossless, checked automatically after every compression
- Menu option 5 compares any two files byte by byte
- Shows original size, compressed size, space saved (%), average bits per byte, compress and decompress time
- Prints the Huffman code table (15 most frequent values with their codes)
- Asks "Overwrite? (y/n)" if the output file already exists
- Clear messages for wrong file types, 16-bit BMPs, BMPs already compressed inside, damaged archives

## Compressed file layout
    'HUFF' | type (1=text, 2=bmp) | [BMP only: header length + raw header/palette] |
    original length (8) | distinct byte count (2) | (byte, count) pairs (5 each) | packed bits

## Test results (included samples)
| File | Original | Compressed | Saved |
|---|---|---|---|
| sample.txt | 33,829 B | 18,551 B | 45.16 % (avg 4.35 bits/byte) |
| sample.bmp (24-bit) | 90,054 B | 33,968 B | 62.28 % |
| sample_8bit.bmp | | | 77.51 % |
| sample_32bit.bmp | | | 72.37 % |
Also tested: empty file, one repeated character, random data (grows slightly, as expected).
All decompressed back identical.
