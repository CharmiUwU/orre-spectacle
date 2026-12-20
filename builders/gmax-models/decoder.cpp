// Portable command-line entry for the locally compiled ooz decompressor.
#include <fstream>
#include <vector>
int main(int argc, char **argv) {
    if (argc != 4) return 2;
    const size_t size = strtoull(argv[3], nullptr, 10);
    std::ifstream in(argv[1], std::ios::binary | std::ios::ate);
    const auto len = in.tellg();
    if (!in || len <= 0 || len > (1L<<29) || !size || size > (1UL<<29)) return 3;
    std::vector<byte> input(size_t(len)+64), output(size+64);
    if (!in.seekg(0).read((char*)input.data(),len)) return 4;
    if (Kraken_Decompress(input.data(),size_t(len),output.data(),size) != int(size)) return 5;
    std::ofstream out(argv[2],std::ios::binary);
    return out.write((const char*)output.data(),size) ? 0 : 6;
}
