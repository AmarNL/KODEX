// test_kodex.cpp — Verifies KODEX-generated SIMD fields, auto-inverted transforms, and neural codecs
#include "generated_codec.hpp"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

int main() {
    using namespace kodex_gen;

    // 1. Test auto-inverted FloatAndStruct transform
    {
        std::vector<uint8_t> raw(4096);
        for (size_t i = 0; i < raw.size(); ++i) raw[i] = static_cast<uint8_t>((i * 37 + 13) & 0xFFu);
        auto work = raw;
        FloatAndStruct_encode(work);
        assert(work != raw);
        FloatAndStruct_decode(work);
        assert(work == raw);
        std::cout << "[PASS] FloatAndStruct_encode / decode\n";
    }

    // 2. Test auto-inverted ExecutableX86 transform
    {
        std::vector<uint8_t> exe(2048, 0x90);
        for (size_t i = 16; i + 5 < exe.size(); i += 24) {
            exe[i] = (i & 1) ? 0xE9 : 0xE8;
            uint32_t rel = static_cast<uint32_t>(0x4000u - (i + 5));
            std::memcpy(&exe[i + 1], &rel, 4);
        }
        auto work = exe;
        ExecutableX86_encode(work);
        ExecutableX86_decode(work);
        assert(work == exe);
        std::cout << "[PASS] ExecutableX86_encode / decode\n";
    }

    // 3. Test coupled neural codec UltraFloat_compress / decompress
    {
        std::vector<uint8_t> floats(32768);
        for (size_t i = 0; i < floats.size() / 4; ++i) {
            float val = 100.0f + float(i % 256) * 0.01f;
            std::memcpy(&floats[i * 4], &val, 4);
        }
        auto comp = UltraFloat_compress(floats);
        assert(comp.size() < floats.size() / 4);
        auto dec = UltraFloat_decompress(comp);
        assert(dec == floats);
        std::cout << "[PASS] UltraFloat_compress / decompress (" << floats.size() << " -> " << comp.size() << " B)\n";
    }

    // 4. Test lowered GF256 SIMD mac_simd
    {
        GF256 gf;
        std::vector<uint8_t> dst(1024, 0x33), src(1024);
        for (size_t i = 0; i < src.size(); ++i) src[i] = static_cast<uint8_t>(i & 0xFFu);
        auto orig = dst;
        gf.mac_simd(dst.data(), src.data(), dst.size(), 0x5Au);
        assert(dst != orig);
        gf.mac_simd(dst.data(), src.data(), dst.size(), 0x5Au);
        assert(dst == orig);
        std::cout << "[PASS] GF256::mac_simd involution\n";
    }

    std::cout << "ALL KODEX TESTS PASSED\n";
    return 0;
}
