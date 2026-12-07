#pragma once
// ast.hpp — KODEX v1.0 AST & Parser (field gf8/gf16, @isa, reversible, cipher, codec, pipeline)

#include "lexer.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace kodex {

struct FieldDecl {
    std::string name;
    uint32_t bits = 8; // 8 or 16
    uint32_t poly = 0x11B;
    bool isa_gfni = true;
    bool isa_avx2 = true;
    bool isa_neon = true;
};

struct RevOp {
    enum Kind {
        TRANSPOSE,
        TRANSPOSE_BITS,
        BCJ_X86,
        BWT,
        SCAN_SUB,
        SCAN_XOR,
        XOR_CONST,
        ADD_CONST,
        ROT_BYTES,
        FEISTEL,
        ARX_MIX,
        YCC_R,
        GRAY_CODE,
        NIBBLE_SWAP,
        STRIDE_XOR
    } kind;
    uint32_t arg1 = 0;
    uint32_t arg2 = 0;
};

struct ReversibleDecl {
    std::string name;
    std::vector<RevOp> ops;
};

struct CipherDecl {
    std::string name;
    bool key_is_secret = true;
    uint32_t key_bytes = 32;
    uint32_t nonce_bytes = 24;
    std::string mode = "constant_time_arx";
};

struct CodecDecl {
    std::string name;
    std::string transform;
    std::string coder = "arith32"; // "arith32" or "rans4"
    uint32_t table_bits = 18;
    bool apm = true;
    bool lrm = true;
};

struct PipelineDecl {
    std::string name;
    uint32_t tile_size = 262144; // 256KB default
    std::string codec_name;
    uint32_t pad_align = 4096;
    std::string cipher_name;
    std::string par_field;
    uint32_t parity_pct = 25;
    std::string par_hash = "fnv1a64";
};

struct Program {
    std::vector<FieldDecl> fields;
    std::vector<ReversibleDecl> reversibles;
    std::vector<CipherDecl> ciphers;
    std::vector<CodecDecl> codecs;
    std::vector<PipelineDecl> pipelines;
};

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
            throw std::runtime_error("Line " + std::to_string(tok.line) + ":" + std::to_string(tok.col) +
                                     ": expected '" + s + "', got '" + tok.text + "'");
        }
    }
    uint32_t parse_u32() {
        auto tok = next();
        try {
            return static_cast<uint32_t>(std::stoul(tok.text, nullptr, 0));
        } catch (...) {
            throw std::runtime_error("Line " + std::to_string(tok.line) + ": invalid integer '" + tok.text + "'");
        }
    }
    uint32_t parse_size_unit() {
        auto tok = next();
        std::string s = tok.text;
        uint32_t mul = 1;
        if (s.size() > 2 && (s.substr(s.size() - 2) == "KB" || s.substr(s.size() - 2) == "kb")) {
            mul = 1024u; s = s.substr(0, s.size() - 2);
        } else if (s.size() > 2 && (s.substr(s.size() - 2) == "MB" || s.substr(s.size() - 2) == "mb")) {
            mul = 1024u * 1024u; s = s.substr(0, s.size() - 2);
        } else if (s.size() > 1 && (s.back() == 'B' || s.back() == 'b')) {
            s.pop_back();
        }
        return static_cast<uint32_t>(std::stoul(s, nullptr, 0)) * mul;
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
                f.bits = parse_u32();
                if (f.bits != 8 && f.bits != 16)
                    throw std::runtime_error("Line " + std::to_string(kw.line) + ": gf(bits, poly) supports 8 or 16 bits");
                expect(",");
                f.poly = parse_u32();
                expect(")");
                if (!eof() && peek().text == "@isa") {
                    next(); expect("(");
                    f.isa_gfni = f.isa_avx2 = f.isa_neon = false;
                    while (!eof() && peek().text != ")") {
                        auto isa = next().text;
                        if (isa == "gfni") f.isa_gfni = true;
                        else if (isa == "avx2") f.isa_avx2 = true;
                        else if (isa == "neon") f.isa_neon = true;
                        else throw std::runtime_error("Unknown @isa target '" + isa + "'");
                        if (!eof() && peek().text == ",") next();
                    }
                    expect(")");
                }
                expect(";");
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
                        r.ops.push_back({RevOp::TRANSPOSE, s, 0});
                    } else if (op.text == "transpose_bits") {
                        expect(";");
                        r.ops.push_back({RevOp::TRANSPOSE_BITS, 0, 0});
                    } else if (op.text == "bcj_x86") {
                        expect(";");
                        r.ops.push_back({RevOp::BCJ_X86, 0, 0});
                    } else if (op.text == "bwt") {
                        expect(";");
                        r.ops.push_back({RevOp::BWT, 0, 0});
                    } else if (op.text == "scan_rev") {
                        auto mode = next();
                        expect(";");
                        if (mode.text == "sub") r.ops.push_back({RevOp::SCAN_SUB, 0, 0});
                        else if (mode.text == "xor") r.ops.push_back({RevOp::SCAN_XOR, 0, 0});
                        else throw std::runtime_error("Line " + std::to_string(mode.line) +
                                                      ": non-bijective scan_rev mode '" + mode.text + "'");
                    } else if (op.text == "xor_const") {
                        uint32_t v = parse_u32() & 0xFFu;
                        expect(";");
                        r.ops.push_back({RevOp::XOR_CONST, v, 0});
                    } else if (op.text == "add_const") {
                        uint32_t v = parse_u32() & 0xFFu;
                        expect(";");
                        r.ops.push_back({RevOp::ADD_CONST, v, 0});
                    } else if (op.text == "rot_bytes") {
                        uint32_t k = parse_u32() & 7u;
                        expect(";");
                        r.ops.push_back({RevOp::ROT_BYTES, k, 0});
                    } else if (op.text == "feistel") {
                        uint32_t rounds = std::clamp(parse_u32(), 1u, 32u);
                        uint32_t key32 = parse_u32();
                        expect(";");
                        r.ops.push_back({RevOp::FEISTEL, rounds, key32});
                    } else if (op.text == "arx_mix") {
                        uint32_t rounds = std::clamp(parse_u32(), 1u, 16u);
                        expect(";");
                        r.ops.push_back({RevOp::ARX_MIX, rounds, 0});
                    } else if (op.text == "ycc_r") {
                        expect(";");
                        r.ops.push_back({RevOp::YCC_R, 0, 0});
                    } else if (op.text == "gray_code") {
                        expect(";");
                        r.ops.push_back({RevOp::GRAY_CODE, 0, 0});
                    } else if (op.text == "nibble_swap") {
                        expect(";");
                        r.ops.push_back({RevOp::NIBBLE_SWAP, 0, 0});
                    } else if (op.text == "stride_xor") {
                        uint32_t s = std::max<uint32_t>(1u, parse_u32());
                        expect(";");
                        r.ops.push_back({RevOp::STRIDE_XOR, s, 0});
                    } else {
                        throw std::runtime_error("Line " + std::to_string(op.line) +
                                                 ": rejected non-bijective/unknown op '" + op.text +
                                                 "' inside reversible block");
                    }
                }
                expect("}");
                prog.reversibles.push_back(std::move(r));
            } else if (kw.text == "cipher") {
                CipherDecl c;
                c.name = next().text;
                expect("{");
                while (!eof() && peek().text != "}") {
                    auto key = next();
                    expect(":");
                    if (key.text == "key") {
                        if (peek().text == "secret") { c.key_is_secret = true; next(); }
                        else { c.key_is_secret = false; }
                        auto ty = next().text; // e.g. u8
                        if (!eof() && peek().text == "[") {
                            next(); c.key_bytes = parse_u32(); expect("]");
                        }
                        if (ty != "u8" || c.key_bytes != 32) {
                            throw std::runtime_error("Line " + std::to_string(key.line) + ": cipher key must be secret u8[32]");
                        }
                    } else if (key.text == "nonce") {
                        auto ty = next().text;
                        if (!eof() && peek().text == "[") {
                            next(); c.nonce_bytes = parse_u32(); expect("]");
                        }
                        if (ty != "u8" || c.nonce_bytes != 24) {
                            throw std::runtime_error("Line " + std::to_string(key.line) + ": cipher nonce must be u8[24]");
                        }
                    } else if (key.text == "mode") {
                        c.mode = next().text;
                        if (c.mode != "constant_time_arx") {
                            throw std::runtime_error("Line " + std::to_string(key.line) +
                                                     ": rejected non-constant-time cipher mode '" + c.mode + "'");
                        }
                    } else {
                        throw std::runtime_error("Line " + std::to_string(key.line) + ": unknown cipher property '" + key.text + "'");
                    }
                    expect(";");
                }
                expect("}");
                if (!c.key_is_secret) {
                    throw std::runtime_error("Security error in cipher '" + c.name + "': key must be marked 'secret'");
                }
                prog.ciphers.push_back(std::move(c));
            } else if (kw.text == "codec") {
                CodecDecl c;
                c.name = next().text;
                expect("{");
                while (!eof() && peek().text != "}") {
                    auto key = next();
                    expect(":");
                    if (key.text == "transform") {
                        c.transform = next().text;
                    } else if (key.text == "coder") {
                        c.coder = next().text;
                        if (c.coder != "arith32" && c.coder != "rans4") {
                            throw std::runtime_error("Line " + std::to_string(key.line) + ": coder must be 'arith32' or 'rans4'");
                        }
                    } else if (key.text == "table_bits") {
                        c.table_bits = std::clamp(parse_u32(), 10u, 22u);
                    } else if (key.text == "apm") {
                        c.apm = (next().text == "true");
                    } else if (key.text == "lrm") {
                        c.lrm = (next().text == "true");
                    } else {
                        throw std::runtime_error("Line " + std::to_string(key.line) +
                                                 ": unknown codec property '" + key.text + "'");
                    }
                    expect(";");
                }
                expect("}");
                prog.codecs.push_back(std::move(c));
            } else if (kw.text == "pipeline") {
                PipelineDecl pl;
                pl.name = next().text;
                expect("{");
                while (!eof() && peek().text != "}") {
                    auto tok = next();
                    if (tok.text == "tile_size") {
                        expect(":");
                        pl.tile_size = std::max<uint32_t>(4096u, parse_size_unit());
                        expect(";");
                    } else if (tok.text == "compress") {
                        expect("("); pl.codec_name = next().text; expect(")"); expect(";");
                    } else if (tok.text == "pad_align") {
                        expect("("); pl.pad_align = std::max<uint32_t>(1u, parse_u32()); expect(")"); expect(";");
                    } else if (tok.text == "aead_seal") {
                        expect("("); pl.cipher_name = next().text; expect(")"); expect(";");
                    } else if (tok.text == "par_external") {
                        expect("(");
                        pl.par_field = next().text;
                        while (!eof() && peek().text == ",") {
                            next();
                            auto k = next().text;
                            expect("=");
                            if (k == "parity") {
                                pl.parity_pct = std::clamp(parse_u32(), 5u, 100u);
                                if (!eof() && peek().text == "%") next();
                            } else if (k == "hash") {
                                pl.par_hash = next().text;
                            }
                        }
                        expect(")"); expect(";");
                    } else {
                        throw std::runtime_error("Line " + std::to_string(tok.line) + ": unknown pipeline step '" + tok.text + "'");
                    }
                }
                expect("}");
                prog.pipelines.push_back(std::move(pl));
            } else {
                throw std::runtime_error("Line " + std::to_string(kw.line) + ": unexpected token '" + kw.text + "'");
            }
        }
        return prog;
    }
};

} // namespace kodex
