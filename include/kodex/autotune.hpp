#pragma once
// autotune.hpp — Compile-time corpus profiler (@autotune) for KODEX v1.0

#include "ast.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

namespace kodex {

inline double shannon_entropy(const std::vector<uint8_t>& buf) {
    if (buf.empty()) return 0.0;
    size_t n = std::min<size_t>(buf.size(), 65536);
    uint32_t freq[256]{};
    for (size_t i = 0; i < n; ++i) ++freq[buf[i]];
    double h = 0.0, inv = 1.0 / double(n);
    for (uint32_t f : freq) {
        if (f) { double p = f * inv; h -= p * std::log2(p); }
    }
    return h;
}

inline std::string autotune_recommend(const std::vector<uint8_t>& sample) {
    if (sample.empty()) return "raw";
    size_t n = std::min<size_t>(sample.size(), 65536);
    std::vector<uint8_t> base(sample.begin(), sample.begin() + n);

    double h_raw = shannon_entropy(base);

    // Test delta1
    std::vector<uint8_t> d1 = base;
    for (size_t i = n; i > 1; --i) d1[i - 1] = uint8_t(d1[i - 1] - d1[i - 2]);
    double h_d1 = shannon_entropy(d1);

    // Test transpose 4 + xor
    std::vector<uint8_t> t4(n);
    size_t cols4 = n / 4;
    for (size_t s = 0; s < 4; ++s)
        for (size_t c = 0; c < cols4; ++c)
            t4[s * cols4 + c] = base[c * 4 + s];
    for (size_t i = n; i > 1; --i) t4[i - 1] ^= t4[i - 2];
    double h_t4 = shannon_entropy(t4);

    // Test transpose 2 + sub
    std::vector<uint8_t> t2(n);
    size_t cols2 = n / 2;
    for (size_t s = 0; s < 2; ++s)
        for (size_t c = 0; c < cols2; ++c)
            t2[s * cols2 + c] = base[c * 2 + s];
    for (size_t i = n; i > 1; --i) t2[i - 1] = uint8_t(t2[i - 1] - t2[i - 2]);
    double h_t2 = shannon_entropy(t2);

    std::cout << "KODEX @autotune entropy analysis (" << n << " B sample):\n"
              << "  raw            : " << h_raw << " bpb\n"
              << "  delta1         : " << h_d1 << " bpb\n"
              << "  transpose4+xor : " << h_t4 << " bpb\n"
              << "  transpose2+sub : " << h_t2 << " bpb\n";

    double best = h_raw;
    std::string winner = "raw";
    if (h_d1 < best) { best = h_d1; winner = "delta1"; }
    if (h_t4 < best) { best = h_t4; winner = "transpose4+xor"; }
    if (h_t2 < best) { best = h_t2; winner = "transpose2+sub"; }
    std::cout << "  => Recommended transform: " << winner << " (" << best << " bpb)\n";
    return winner;
}

inline std::string format_kdx(const Program& prog) {
    std::ostringstream out;
    for (const auto& f : prog.fields) {
        out << "field " << f.name << " = gf(" << f.bits << ", 0x" << std::hex << std::uppercase << f.poly << std::dec << ")";
        if (f.isa_gfni || f.isa_avx2 || f.isa_neon) {
            out << " @isa(";
            bool first = true;
            if (f.isa_gfni) { out << "gfni"; first = false; }
            if (f.isa_avx2) { if (!first) out << ", "; out << "avx2"; first = false; }
            if (f.isa_neon) { if (!first) out << ", "; out << "neon"; }
            out << ")";
        }
        out << ";\n";
    }
    if (!prog.fields.empty()) out << "\n";

    for (const auto& r : prog.reversibles) {
        out << "reversible " << r.name << " {\n";
        for (const auto& op : r.ops) {
            out << "    ";
            switch (op.kind) {
                case RevOp::TRANSPOSE:      out << "transpose " << op.arg1 << ";\n"; break;
                case RevOp::TRANSPOSE_BITS: out << "transpose_bits;\n"; break;
                case RevOp::BCJ_X86:        out << "bcj_x86;\n"; break;
                case RevOp::BWT:            out << "bwt;\n"; break;
                case RevOp::SCAN_SUB:       out << "scan_rev sub;\n"; break;
                case RevOp::SCAN_XOR:       out << "scan_rev xor;\n"; break;
                case RevOp::XOR_CONST:      out << "xor_const 0x" << std::hex << op.arg1 << std::dec << ";\n"; break;
                case RevOp::ADD_CONST:      out << "add_const " << op.arg1 << ";\n"; break;
                case RevOp::ROT_BYTES:      out << "rot_bytes " << op.arg1 << ";\n"; break;
                case RevOp::FEISTEL:        out << "feistel " << op.arg1 << " 0x" << std::hex << op.arg2 << std::dec << ";\n"; break;
                case RevOp::ARX_MIX:        out << "arx_mix " << op.arg1 << ";\n"; break;
                case RevOp::YCC_R:          out << "ycc_r;\n"; break;
                case RevOp::GRAY_CODE:      out << "gray_code;\n"; break;
                case RevOp::NIBBLE_SWAP:    out << "nibble_swap;\n"; break;
                case RevOp::STRIDE_XOR:     out << "stride_xor " << op.arg1 << ";\n"; break;
            }
        }
        out << "}\n\n";
    }

    for (const auto& c : prog.ciphers) {
        out << "cipher " << c.name << " {\n"
            << "    key: " << (c.key_is_secret ? "secret " : "") << "u8[" << c.key_bytes << "];\n"
            << "    nonce: u8[" << c.nonce_bytes << "];\n"
            << "    mode: " << c.mode << ";\n"
            << "}\n\n";
    }

    for (const auto& c : prog.codecs) {
        out << "codec " << c.name << " {\n";
        if (!c.transform.empty()) out << "    transform: " << c.transform << ";\n";
        out << "    coder: " << c.coder << ";\n"
            << "    table_bits: " << c.table_bits << ";\n"
            << "    apm: " << (c.apm ? "true" : "false") << ";\n"
            << "    lrm: " << (c.lrm ? "true" : "false") << ";\n"
            << "}\n\n";
    }

    for (const auto& pl : prog.pipelines) {
        out << "pipeline " << pl.name << " {\n"
            << "    tile_size: " << (pl.tile_size / 1024) << "KB;\n";
        if (!pl.codec_name.empty()) out << "    compress(" << pl.codec_name << ");\n";
        out << "    pad_align(" << pl.pad_align << ");\n";
        if (!pl.cipher_name.empty()) out << "    aead_seal(" << pl.cipher_name << ");\n";
        if (!pl.par_field.empty()) {
            out << "    par_external(" << pl.par_field << ", parity = " << pl.parity_pct << "%, hash = " << pl.par_hash << ");\n";
        }
        out << "}\n\n";
    }
    return out.str();
}

} // namespace kodex
