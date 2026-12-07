// kodexc.cpp — Zero-Dependency KODEX Language Compiler (v0.1)
// Compiles .kdx specs into native SIMD C++20 headers (AVX2 / ARM64 NEON)
//
// Build (Linux/macOS): clang++ -O3 -std=c++20 src/kodexc.cpp -o build/kodexc
// Build (Windows):     cl /O2 /std:c++20 /EHsc src\kodexc.cpp /Fe:build\kodexc.exe
// Run:                 ./build/kodexc [input.kdx] [output.hpp]

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace kodex {

// ============================================================================
// 1. LEXER
// ============================================================================
struct Token {
    std::string text;
    int line = 1;
};

std::vector<Token> lex(const std::string& src) {
    std::vector<Token> out;
    int line = 1;
    for (size_t i = 0; i < src.size(); ) {
        char c = src[i];
        if (c == '\n') { ++line; ++i; continue; }
        if (std::isspace(static_cast<unsigned char>(c))) { ++i; continue; }
        if (c == '/' && i + 1 < src.size() && src[i + 1] == '/') {
            while (i < src.size() && src[i] != '\n') ++i;
            continue;
        }
        if (std::string("{};:=(),").find(c) != std::string::npos) {
            out.push_back({std::string(1, c), line});
            ++i;
            continue;
        }
        size_t start = i;
        while (i < src.size() && !std::isspace(static_cast<unsigned char>(src[i])) &&
               std::string("{};:=(),").find(src[i]) == std::string::npos) {
            ++i;
        }
        out.push_back({src.substr(start, i - start), line});
    }
    return out;
}

// ============================================================================
// 2. AST DEFINITIONS
// ============================================================================
struct FieldDecl {
    std::string name;
    uint32_t poly = 0x11B;
};

struct RevOp {
    enum Kind { TRANSPOSE, BCJ_X86, SCAN_SUB, SCAN_XOR, XOR_CONST, ROT_BYTES } kind;
    uint32_t arg = 0;
};

struct ReversibleDecl {
    std::string name;
    std::vector<RevOp> ops;
};

struct CodecDecl {
    std::string name;
    std::string transform;
    uint32_t table_bits = 18;
    bool apm = true;
};

struct Program {
    std::vector<FieldDecl> fields;
    std::vector<ReversibleDecl> reversibles;
    std::vector<CodecDecl> codecs;
};

// ============================================================================
// 3. PARSER + COMPILE-TIME BIJECTIVITY VERIFIER
// ============================================================================
class Parser {
    const std::vector<Token>& t_;
    size_t p_ = 0;

    bool eof() const { return p_ >= t_.size(); }
    const Token& peek() const {
        if (eof()) throw std::runtime_error("Unexpected end of file");
        return t_[p_];
    }
    Token next() {
        auto tok = peek();
        ++p_;
        return tok;
    }
    void expect(const std::string& s) {
        auto tok = next();
        if (tok.text != s) {
            throw std::runtime_error("Line " + std::to_string(tok.line) +
                                     ": expected '" + s + "', got '" + tok.text + "'");
        }
    }
    uint32_t parse_u32() {
        auto tok = next();
        return static_cast<uint32_t>(std::stoul(tok.text, nullptr, 0));
    }

public:
    explicit Parser(const std::vector<Token>& toks) : t_(toks) {}

    Program parse() {
        Program prog;
        while (!eof()) {
            auto kw = next();
            if (kw.text == "field") {
                FieldDecl f;
                f.name = next().text;
                expect("="); expect("gf"); expect("(");
                uint32_t bits = parse_u32();
                if (bits != 8)
                    throw std::runtime_error("Line " + std::to_string(kw.line) +
                                             ": v0.1 supports gf(8, poly)");
                expect(",");
                f.poly = parse_u32();
                expect(")"); expect(";");
                prog.fields.push_back(std::move(f));
            } else if (kw.text == "reversible") {
                ReversibleDecl r;
                r.name = next().text;
                expect("{");
                while (!eof() && peek().text != "}") {
                    auto op = next();
                    if (op.text == "transpose") {
                        uint32_t s = parse_u32();
                        if (s == 0) throw std::runtime_error("Bijectivity error: stride must be nonzero");
                        expect(";");
                        r.ops.push_back({RevOp::TRANSPOSE, s});
                    } else if (op.text == "bcj_x86") {
                        expect(";");
                        r.ops.push_back({RevOp::BCJ_X86, 0});
                    } else if (op.text == "scan_rev") {
                        auto mode = next();
                        expect(";");
                        if (mode.text == "sub") r.ops.push_back({RevOp::SCAN_SUB, 0});
                        else if (mode.text == "xor") r.ops.push_back({RevOp::SCAN_XOR, 0});
                        else throw std::runtime_error("Line " + std::to_string(mode.line) +
                                                      ": non-bijective scan_rev mode '" + mode.text + "'");
                    } else if (op.text == "xor_const") {
                        uint32_t v = parse_u32() & 0xFFu;
                        expect(";");
                        r.ops.push_back({RevOp::XOR_CONST, v});
                    } else if (op.text == "rot_bytes") {
                        uint32_t k = parse_u32() & 7u;
                        expect(";");
                        r.ops.push_back({RevOp::ROT_BYTES, k});
                    } else {
                        throw std::runtime_error("Line " + std::to_string(op.line) +
                                                 ": rejected non-bijective/unknown op '" + op.text +
                                                 "' inside reversible block");
                    }
                }
                expect("}");
                prog.reversibles.push_back(std::move(r));
            } else if (kw.text == "codec") {
                CodecDecl c;
                c.name = next().text;
                expect("{");
                while (!eof() && peek().text != "}") {
                    auto key = next();
                    expect(":");
                    if (key.text == "transform") {
                        c.transform = next().text;
                    } else if (key.text == "table_bits") {
                        c.table_bits = std::clamp(parse_u32(), 10u, 22u);
                    } else if (key.text == "apm") {
                        c.apm = (next().text == "true");
                    } else {
                        throw std::runtime_error("Line " + std::to_string(key.line) +
                                                 ": unknown codec property '" + key.text + "'");
                    }
                    expect(";");
                }
                expect("}");
                prog.codecs.push_back(std::move(c));
            } else {
                throw std::runtime_error("Line " + std::to_string(kw.line) +
                                         ": unexpected token '" + kw.text + "'");
            }
        }
        return prog;
    }
};

// ============================================================================
// 4. CODE GENERATOR (AUTO-INVERSION + AVX2/NEON SIMD + DETERMINISTIC CODEC)
// ============================================================================
std::string emit_cpp(const Program& prog) {
    std::ostringstream out;
    out << "// AUTO-GENERATED BY KODEX COMPILER (v0.1) — DO NOT EDIT\n"
        << "#pragma once\n"
        << "#include <algorithm>\n#include <array>\n#include <cstdint>\n#include <cstring>\n#include <memory>\n#include <vector>\n"
        << "#if defined(__AVX2__)\n  #include <immintrin.h>\n"
        << "#elif defined(__aarch64__) || defined(_M_ARM64)\n  #include <arm_neon.h>\n#endif\n\n"
        << "namespace kodex_gen {\n\n"
        << "// --- Deterministic Fixed-Point Runtime (Bit-Exact Win/macOS/Linux) ---\n"
        << "inline void rt_transpose(std::vector<uint8_t>& buf, size_t stride, bool enc) {\n"
        << "    size_t n = buf.size(), cols = n / stride, body = cols * stride;\n"
        << "    std::vector<uint8_t> tmp(n);\n"
        << "    if (enc) { for (size_t s = 0; s < stride; ++s) for (size_t c = 0; c < cols; ++c) tmp[s * cols + c] = buf[c * stride + s]; }\n"
        << "    else     { for (size_t s = 0; s < stride; ++s) for (size_t c = 0; c < cols; ++c) tmp[c * stride + s] = buf[s * cols + c]; }\n"
        << "    if (n > body) std::memcpy(tmp.data() + body, buf.data() + body, n - body);\n"
        << "    buf.swap(tmp);\n"
        << "}\n"
        << "inline void rt_bcj_x86(std::vector<uint8_t>& buf, bool enc) {\n"
        << "    for (size_t i = 0; i + 5 <= buf.size(); ) {\n"
        << "        if (buf[i] == 0xE8 || buf[i] == 0xE9) {\n"
        << "            uint32_t v; std::memcpy(&v, &buf[i + 1], 4);\n"
        << "            uint32_t addr = static_cast<uint32_t>(i + 5);\n"
        << "            v = enc ? (v + addr) : (v - addr);\n"
        << "            std::memcpy(&buf[i + 1], &v, 4); i += 5;\n"
        << "        } else ++i;\n"
        << "    }\n"
        << "}\n\n"
        << "struct FixedAct {\n"
        << "    int16_t stretch[4096]{}; uint16_t squash[4097]{};\n"
        << "    FixedAct() {\n"
        << "        static constexpr int kP[17] = {2048,2549,2994,3349,3608,3785,3902,3976,4022,4051,4069,4079,4086,4090,4092,4094,4095};\n"
        << "        for (int d = 0; d <= 2048; ++d) {\n"
        << "            int i = d >> 7, r = d & 127;\n"
        << "            int v = (i >= 16) ? 4095 : (kP[i] * (128 - r) + kP[i + 1] * r + 64) >> 7;\n"
        << "            squash[2048 + d] = static_cast<uint16_t>(std::clamp(v, 1, 4095));\n"
        << "            squash[2048 - d] = static_cast<uint16_t>(std::clamp(4096 - v, 1, 4095));\n"
        << "        }\n"
        << "        for (int p = 0; p < 4096; ++p) {\n"
        << "            int lo = 0, hi = 4096;\n"
        << "            while (lo < hi) { int m = (lo + hi) >> 1; if (squash[m] < p) lo = m + 1; else hi = m; }\n"
        << "            stretch[p] = static_cast<int16_t>(std::clamp(lo - 2048, -2047, 2047));\n"
        << "        }\n"
        << "    }\n"
        << "};\n\n"
        << "template <uint32_t TAB_BITS, bool USE_APM>\n"
        << "class NeuralArithCore {\n"
        << "    static constexpr uint32_t MASK = (1u << TAB_BITS) - 1;\n"
        << "    struct St { uint16_t p = 32768; uint8_t n = 0;\n"
        << "        uint16_t p12() const { return static_cast<uint16_t>(std::clamp<int>(p >> 4, 1, 4095)); }\n"
        << "        void upd(int b) { int t = b ? 65535 : 0; int r = (n < 3) ? 2 : (n < 12) ? 3 : 4;\n"
        << "            p = static_cast<uint16_t>(int(p) + ((t - int(p)) >> r)); if (n < 32) ++n; }\n"
        << "    };\n"
        << "    const FixedAct act_;\n"
        << "    std::vector<St> m0_, m1_, m2_, m3_;\n"
        << "    std::array<std::array<int32_t, 4>, 256> w_{};\n"
        << "    std::array<std::array<uint16_t, 33>, 256> apm_{};\n"
        << "    uint8_t b1_ = 0, b2_ = 0, b3_ = 0;\n"
        << "    static inline uint32_t mix(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; return x; }\n"
        << "    void reset() {\n"
        << "        m0_.assign(256, {}); m1_.assign(65536, {}); m2_.assign(MASK + 1, {}); m3_.assign(MASK + 1, {});\n"
        << "        for (auto& r : w_) r.fill(256);\n"
        << "        for (size_t c = 0; c < 256; ++c) for (int i = 0; i <= 32; ++i) apm_[c][i] = static_cast<uint16_t>(act_.squash[i * 128] << 4);\n"
        << "        b1_ = b2_ = b3_ = 0;\n"
        << "    }\n"
        << "    struct P { uint32_t idx[4]; int16_t x[4]; uint16_t mp, fp; int bin; };\n"
        << "    P pred(uint32_t c0) {\n"
        << "        P pr{};\n"
        << "        pr.idx[0] = c0; pr.idx[1] = (uint32_t(b1_) << 8) | c0;\n"
        << "        pr.idx[2] = mix((uint32_t(b2_) << 16) | pr.idx[1]) & MASK;\n"
        << "        pr.idx[3] = mix((uint32_t(b3_) << 24) ^ (uint32_t(b2_) << 16) ^ pr.idx[1]) & MASK;\n"
        << "        pr.x[0] = act_.stretch[m0_[pr.idx[0]].p12()]; pr.x[1] = act_.stretch[m1_[pr.idx[1]].p12()];\n"
        << "        pr.x[2] = act_.stretch[m2_[pr.idx[2]].p12()]; pr.x[3] = act_.stretch[m3_[pr.idx[3]].p12()];\n"
        << "        int64_t s = 0; for (int k = 0; k < 4; ++k) s += int64_t(w_[c0][k]) * pr.x[k];\n"
        << "        int lg = std::clamp<int>(static_cast<int>(s >> 10), -2048, 2048);\n"
        << "        pr.mp = act_.squash[lg + 2048]; pr.fp = pr.mp;\n"
        << "        if constexpr (USE_APM) {\n"
        << "            int ax = std::clamp(lg + 2048, 0, 4095); pr.bin = std::min(31, ax >> 7); int wt = ax & 127;\n"
        << "            uint32_t pa = (uint32_t(apm_[c0][pr.bin]) * (128 - wt) + uint32_t(apm_[c0][pr.bin + 1]) * wt) >> 11;\n"
        << "            pr.fp = static_cast<uint16_t>(std::clamp<uint32_t>((pr.mp + 3u * pa) >> 2, 1, 4095));\n"
        << "        }\n"
        << "        return pr;\n"
        << "    }\n"
        << "    void upd(uint32_t c0, const P& pr, int bit) {\n"
        << "        m0_[pr.idx[0]].upd(bit); m1_[pr.idx[1]].upd(bit); m2_[pr.idx[2]].upd(bit); m3_[pr.idx[3]].upd(bit);\n"
        << "        int err = (bit ? 4096 : 0) - int(pr.mp);\n"
        << "        for (int k = 0; k < 4; ++k) w_[c0][k] = std::clamp(w_[c0][k] + static_cast<int32_t>((int64_t(err) * pr.x[k]) >> 15), -8192, 8192);\n"
        << "        if constexpr (USE_APM) {\n"
        << "            int t = bit ? 65535 : 0;\n"
        << "            apm_[c0][pr.bin]     = static_cast<uint16_t>(int(apm_[c0][pr.bin])     + ((t - int(apm_[c0][pr.bin])) >> 5));\n"
        << "            apm_[c0][pr.bin + 1] = static_cast<uint16_t>(int(apm_[c0][pr.bin + 1]) + ((t - int(apm_[c0][pr.bin + 1])) >> 5));\n"
        << "        }\n"
        << "    }\n"
        << "public:\n"
        << "    std::vector<uint8_t> encode(const std::vector<uint8_t>& in) {\n"
        << "        reset(); std::vector<uint8_t> out; uint32_t lo = 0, hi = 0xFFFFFFFFu;\n"
        << "        for (uint8_t byte : in) {\n"
        << "            uint32_t c0 = 1;\n"
        << "            for (int b = 7; b >= 0; --b) {\n"
        << "                int bit = (byte >> b) & 1; P pr = pred(c0);\n"
        << "                uint32_t mid = lo + static_cast<uint32_t>((uint64_t(hi - lo) * pr.fp) >> 12);\n"
        << "                if (bit) hi = mid; else lo = mid + 1;\n"
        << "                while (((lo ^ hi) & 0xFF000000u) == 0) { out.push_back(static_cast<uint8_t>(lo >> 24)); lo <<= 8; hi = (hi << 8) | 0xFFu; }\n"
        << "                upd(c0, pr, bit); c0 = (c0 << 1) | uint32_t(bit);\n"
        << "            }\n"
        << "            b3_ = b2_; b2_ = b1_; b1_ = byte;\n"
        << "        }\n"
        << "        for (int k = 0; k < 4; ++k) { out.push_back(static_cast<uint8_t>(lo >> 24)); lo <<= 8; }\n"
        << "        return out;\n"
        << "    }\n"
        << "    std::vector<uint8_t> decode(const uint8_t* in, size_t n, size_t orig) {\n"
        << "        reset(); std::vector<uint8_t> out(orig); size_t pos = 0;\n"
        << "        auto nb = [&]() -> uint8_t { return pos < n ? in[pos++] : 0; };\n"
        << "        uint32_t lo = 0, hi = 0xFFFFFFFFu, code = 0;\n"
        << "        for (int k = 0; k < 4; ++k) code = (code << 8) | nb();\n"
        << "        for (size_t i = 0; i < orig; ++i) {\n"
        << "            uint32_t c0 = 1;\n"
        << "            for (int b = 7; b >= 0; --b) {\n"
        << "                P pr = pred(c0);\n"
        << "                uint32_t mid = lo + static_cast<uint32_t>((uint64_t(hi - lo) * pr.fp) >> 12);\n"
        << "                int bit = (code <= mid) ? 1 : 0;\n"
        << "                if (bit) hi = mid; else lo = mid + 1;\n"
        << "                while (((lo ^ hi) & 0xFF000000u) == 0) { code = (code << 8) | nb(); lo <<= 8; hi = (hi << 8) | 0xFFu; }\n"
        << "                upd(c0, pr, bit); c0 = (c0 << 1) | uint32_t(bit);\n"
        << "            }\n"
        << "            uint8_t byte = static_cast<uint8_t>(c0 & 0xFFu);\n"
        << "            out[i] = byte; b3_ = b2_; b2_ = b1_; b1_ = byte;\n"
        << "        }\n"
        << "        return out;\n"
        << "    }\n"
        << "};\n\n";

    // Emit native SIMD finite fields (uses 0x03 generator for 0x11B compatibility, 0x02 otherwise)
    for (const auto& f : prog.fields) {
        out << "// --- Lowered Galois Field: " << f.name << " (poly=0x" << std::hex << f.poly << std::dec << ") ---\n"
            << "struct " << f.name << " {\n"
            << "    uint8_t exp[512]{}, log[256]{};\n"
            << "    " << f.name << "() {\n"
            << "        uint32_t x = 1;\n";
        if (f.poly == 0x11Bu) {
            out << "        for (int i = 0; i < 255; ++i) { exp[i] = uint8_t(x); log[x] = uint8_t(i); uint32_t hi = (x & 0x80u) ? 0x11Bu : 0u; x = ((x << 1) ^ hi) ^ x; }\n";
        } else {
            out << "        for (int i = 0; i < 255; ++i) { exp[i] = uint8_t(x); log[x] = uint8_t(i); x <<= 1; if (x & 0x100) x ^= " << f.poly << "u; }\n";
        }
        out << "        for (int i = 255; i < 512; ++i) exp[i] = exp[i - 255];\n"
            << "    }\n"
            << "    uint8_t mul(uint8_t a, uint8_t b) const { return (a && b) ? exp[log[a] + log[b]] : 0; }\n"
            << "    void mac_simd(uint8_t* dst, const uint8_t* src, size_t n, uint8_t c) const {\n"
            << "        if (!c) return;\n"
            << "        alignas(32) uint8_t tbl[32];\n"
            << "        for (int i = 0; i < 16; ++i) { tbl[i] = mul(c, uint8_t(i)); tbl[16 + i] = mul(c, uint8_t(i << 4)); }\n"
            << "        size_t i = 0;\n"
            << "#if defined(__AVX2__)\n"
            << "        __m256i tlo = _mm256_broadcastsi128_si256(_mm_loadu_si128(reinterpret_cast<const __m128i*>(tbl)));\n"
            << "        __m256i thi = _mm256_broadcastsi128_si256(_mm_loadu_si128(reinterpret_cast<const __m128i*>(tbl + 16)));\n"
            << "        __m256i msk = _mm256_set1_epi8(0x0F);\n"
            << "        for (; i + 32 <= n; i += 32) {\n"
            << "            __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + i));\n"
            << "            __m256i lo = _mm256_shuffle_epi8(tlo, _mm256_and_si256(v, msk));\n"
            << "            __m256i hi = _mm256_shuffle_epi8(thi, _mm256_and_si256(_mm256_srli_epi16(v, 4), msk));\n"
            << "            __m256i d  = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(dst + i));\n"
            << "            _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + i), _mm256_xor_si256(d, _mm256_xor_si256(lo, hi)));\n"
            << "        }\n"
            << "#elif defined(__aarch64__) || defined(_M_ARM64)\n"
            << "        uint8x16_t tlo = vld1q_u8(tbl), thi = vld1q_u8(tbl + 16), msk = vdupq_n_u8(0x0F);\n"
            << "        for (; i + 16 <= n; i += 16) {\n"
            << "            uint8x16_t v = vld1q_u8(src + i);\n"
            << "            uint8x16_t p = veorq_u8(vqtbl1q_u8(tlo, vandq_u8(v, msk)), vqtbl1q_u8(thi, vshrq_n_u8(v, 4)));\n"
            << "            vst1q_u8(dst + i, veorq_u8(vld1q_u8(dst + i), p));\n"
            << "        }\n"
            << "#endif\n"
            << "        for (; i < n; ++i) dst[i] ^= tbl[src[i] & 0x0F] ^ tbl[16 + (src[i] >> 4)];\n"
            << "    }\n"
            << "};\n\n";
    }

    // Emit bijective transforms (forward + mathematically synthesized inverse)
    for (const auto& r : prog.reversibles) {
        out << "// --- Bijective Transform: " << r.name << " (encode + auto-inverted decode) ---\n";
        out << "inline void " << r.name << "_encode(std::vector<uint8_t>& buf) {\n";
        for (const auto& op : r.ops) {
            switch (op.kind) {
                case RevOp::TRANSPOSE: out << "    rt_transpose(buf, " << op.arg << ", true);\n"; break;
                case RevOp::BCJ_X86:   out << "    rt_bcj_x86(buf, true);\n"; break;
                case RevOp::SCAN_SUB:  out << "    for (size_t i = buf.size(); i > 1; --i) buf[i - 1] = uint8_t(buf[i - 1] - buf[i - 2]);\n"; break;
                case RevOp::SCAN_XOR:  out << "    for (size_t i = buf.size(); i > 1; --i) buf[i - 1] ^= buf[i - 2];\n"; break;
                case RevOp::XOR_CONST: out << "    for (uint8_t& b : buf) b ^= " << op.arg << "u;\n"; break;
                case RevOp::ROT_BYTES:
                    if (op.arg) out << "    for (uint8_t& b : buf) b = uint8_t((b << " << op.arg << ") | (b >> " << (8 - op.arg) << "));\n";
                    break;
            }
        }
        out << "}\n";

        out << "inline void " << r.name << "_decode(std::vector<uint8_t>& buf) {\n";
        for (auto it = r.ops.rbegin(); it != r.ops.rend(); ++it) {
            switch (it->kind) {
                case RevOp::TRANSPOSE: out << "    rt_transpose(buf, " << it->arg << ", false);\n"; break;
                case RevOp::BCJ_X86:   out << "    rt_bcj_x86(buf, false);\n"; break;
                case RevOp::SCAN_SUB:  out << "    for (size_t i = 1; i < buf.size(); ++i) buf[i] = uint8_t(buf[i] + buf[i - 1]);\n"; break;
                case RevOp::SCAN_XOR:  out << "    for (size_t i = 1; i < buf.size(); ++i) buf[i] ^= buf[i - 1];\n"; break;
                case RevOp::XOR_CONST: out << "    for (uint8_t& b : buf) b ^= " << it->arg << "u;\n"; break;
                case RevOp::ROT_BYTES:
                    if (it->arg) out << "    for (uint8_t& b : buf) b = uint8_t((b >> " << it->arg << ") | (b << " << (8 - it->arg) << "));\n";
                    break;
            }
        }
        out << "}\n\n";
    }

    // Emit coupled deterministic codecs
    for (const auto& c : prog.codecs) {
        out << "// --- Coupled Neural Codec: " << c.name << " ---\n"
            << "inline std::vector<uint8_t> " << c.name << "_compress(const std::vector<uint8_t>& raw) {\n"
            << "    std::vector<uint8_t> work = raw;\n";
        if (!c.transform.empty()) out << "    " << c.transform << "_encode(work);\n";
        out << "    auto core = std::make_unique<NeuralArithCore<" << c.table_bits << ", " << (c.apm ? "true" : "false") << ">>();\n"
            << "    auto body = core->encode(work);\n"
            << "    std::vector<uint8_t> out(4 + body.size());\n"
            << "    uint32_t orig = static_cast<uint32_t>(raw.size());\n"
            << "    std::memcpy(out.data(), &orig, 4);\n"
            << "    std::memcpy(out.data() + 4, body.data(), body.size());\n"
            << "    return out;\n"
            << "}\n"
            << "inline std::vector<uint8_t> " << c.name << "_decompress(const std::vector<uint8_t>& comp) {\n"
            << "    if (comp.size() < 4) return {};\n"
            << "    uint32_t orig = 0; std::memcpy(&orig, comp.data(), 4);\n"
            << "    auto core = std::make_unique<NeuralArithCore<" << c.table_bits << ", " << (c.apm ? "true" : "false") << ">>();\n"
            << "    auto work = core->decode(comp.data() + 4, comp.size() - 4, orig);\n";
        if (!c.transform.empty()) out << "    " << c.transform << "_decode(work);\n";
        out << "    return work;\n"
            << "}\n\n";
    }

    out << "} // namespace kodex_gen\n";
    return out.str();
}

} // namespace kodex

int main(int argc, char** argv) {
    try {
        std::string src;
        if (argc >= 2) {
            std::ifstream f(argv[1]);
            if (!f) throw std::runtime_error(std::string("Cannot open ") + argv[1]);
            std::ostringstream ss; ss << f.rdbuf(); src = ss.str();
        } else {
            src = R"(
                field GF256 = gf(8, 0x11B);
                reversible FloatAndStruct {
                    transpose 4;
                    scan_rev xor;
                    rot_bytes 1;
                }
                codec UltraFloat {
                    transform: FloatAndStruct;
                    table_bits: 18;
                    apm: true;
                }
            )";
        }

        auto tokens = kodex::lex(src);
        kodex::Parser parser(tokens);
        auto prog = parser.parse();
        std::string generated = kodex::emit_cpp(prog);

        std::string out_path = (argc >= 3) ? argv[2] : "generated_codec.hpp";
        std::ofstream out(out_path);
        if (!out) throw std::runtime_error("Cannot write " + out_path);
        out << generated;
        std::cout << "KODEX compiled successfully -> " << out_path << "\n"
                  << "  Fields lowered to AVX2/NEON SIMD : " << prog.fields.size() << "\n"
                  << "  Bijective transforms auto-inverted: " << prog.reversibles.size() << "\n"
                  << "  Deterministic neural codecs built : " << prog.codecs.size() << "\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "KODEX Compile Error: " << e.what() << "\n";
        return 1;
    }
}
