// test_kodex.cpp — Comprehensive verification for KODEX v1.0 generated code
#include "generated_codec.hpp"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

int main() {
    using namespace kodex_gen;

    // 1. FloatAndStruct encode/decode
    {
        std::vector<uint8_t> raw(4096);
        for (size_t i = 0; i < raw.size(); ++i) raw[i] = static_cast<uint8_t>((i * 37 + 13) & 0xFFu);
        auto work = raw;
        FloatAndStruct_encode(work);
        assert(work != raw);
        FloatAndStruct_decode(work);
        assert(work == raw);
        std::cout << "[PASS] FloatAndStruct (transpose4 + xor + rot_bytes)\n";
    }

    // 2. TextBWT (Burrows-Wheeler Transform + Move-To-Front)
    {
        std::string s = "KODEX Burrows-Wheeler Transform + Move-To-Front bijective test! ";
        std::vector<uint8_t> raw;
        for (int i = 0; i < 200; ++i) raw.insert(raw.end(), s.begin(), s.end());
        auto work = raw;
        TextBWT_encode(work);
        TextBWT_decode(work);
        assert(work == raw);
        std::cout << "[PASS] TextBWT (BWT + MTF)\n";
    }

    // 3. CryptoScramble (transpose_bits + feistel + arx_mix + add_const)
    {
        std::vector<uint8_t> raw(1024);
        for (size_t i = 0; i < raw.size(); ++i) raw[i] = static_cast<uint8_t>(i & 0xFFu);
        auto work = raw;
        CryptoScramble_encode(work);
        assert(work != raw);
        CryptoScramble_decode(work);
        assert(work == raw);
        std::cout << "[PASS] CryptoScramble (transpose_bits + feistel + arx_mix + add_const)\n";
    }

    // 4. UltraFloat (arith32 + Neural Mixer + LRM + APM)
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
        std::cout << "[PASS] UltraFloat arith32+LRM+APM (" << floats.size() << " -> " << comp.size() << " B)\n";
    }

    // 5. FastBWT (BWT + 4-way interleaved rANS)
    {
        std::string s = "banana_bandana_cabana_kodex_rans4_bwt! ";
        std::vector<uint8_t> raw;
        for (int i = 0; i < 300; ++i) raw.insert(raw.end(), s.begin(), s.end());
        auto comp = FastBWT_compress(raw);
        assert(comp.size() < raw.size() / 4);
        auto dec = FastBWT_decompress(comp);
        assert(dec == raw);
        std::cout << "[PASS] FastBWT bwt+rans4 (" << raw.size() << " -> " << comp.size() << " B)\n";
    }

    // 6. GF256 SIMD + GF65536
    {
        GF256 gf8;
        std::vector<uint8_t> dst(1024, 0x33), src(1024);
        for (size_t i = 0; i < src.size(); ++i) src[i] = static_cast<uint8_t>(i & 0xFFu);
        auto orig = dst;
        gf8.mac_simd(dst.data(), src.data(), dst.size(), 0x5Au);
        assert(dst != orig);
        gf8.mac_simd(dst.data(), src.data(), dst.size(), 0x5Au);
        assert(dst == orig);

        GF65536 gf16;
        uint16_t a = 0x1234, b = 0xABCD;
        uint16_t prod = gf16.mul(a, b);
        assert(gf16.mul(prod, gf16.inv(b)) == a);
        std::cout << "[PASS] GF256::mac_simd + GF65536::mul/inv\n";
    }

    // 7. Full Pipeline VaultArchive: seal -> corrupt 2 shards -> repair -> open
    {
        std::vector<uint8_t> plain(16384);
        for (size_t i = 0; i < plain.size() / 4; ++i) {
            float val = 50.0f + float(i % 128) * 0.25f;
            std::memcpy(&plain[i * 4], &val, 4);
        }
        uint8_t key[32]{ 0x11, 0x22, 0x33, 0x44 };
        uint8_t nonce[24]{ 0xAA, 0xBB, 0xCC, 0xDD };

        auto bundle = VaultArchive::seal(plain, key, nonce);
        assert(bundle.archive.size() >= 4096); // pad_align(4096)

        // Destroy 2 full shards (within 25% parity = 2 parity shards of 8)
        for (uint32_t bad : {1u, 5u}) {
            size_t off = bad * bundle.shard_size;
            for (size_t i = off; i < std::min(off + bundle.shard_size, bundle.archive.size()); ++i) {
                bundle.archive[i] ^= 0xFFu;
            }
        }
        assert(VaultArchive::repair(bundle));
        auto restored = VaultArchive::open(bundle, key);
        assert(restored == plain);
        std::cout << "[PASS] Pipeline VaultArchive (seal -> 2-shard corruption -> repair -> open)\n";
    }

    // 8. MediaRGB (ycc_r + stride_xor + gray_code + nibble_swap)
    {
        std::vector<uint8_t> rgb(3000);
        for (size_t i = 0; i < rgb.size(); ++i) rgb[i] = static_cast<uint8_t>((i * 19 + 7) & 0xFFu);
        auto work = rgb;
        MediaRGB_encode(work);
        assert(work != rgb);
        MediaRGB_decode(work);
        assert(work == rgb);
        std::cout << "[PASS] MediaRGB (ycc_r + stride_xor + gray_code + nibble_swap)\n";
    }

    std::cout << "ALL KODEX v1.1 TESTS PASSED\n";
    return 0;
}
