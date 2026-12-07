// kodexc.cpp — KODEX v1.0 Compiler CLI
// Usage:
//   kodexc <input.kdx> [output.hpp]
//   kodexc <input.kdx> --emit-llvm <output.ll>
//   kodexc <input.kdx> --autotune <corpus_file> [output.hpp]
//   kodexc check <input.kdx>
//   kodexc fmt <input.kdx>

#include "kodex/lexer.hpp"
#include "kodex/ast.hpp"
#include "kodex/codegen_cpp.hpp"
#include "kodex/codegen_llvm.hpp"
#include "kodex/autotune.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

std::string read_text(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("Cannot open file: " + path);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

std::vector<uint8_t> read_bytes(const std::string& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) throw std::runtime_error("Cannot open corpus file: " + path);
    size_t sz = static_cast<size_t>(f.tellg());
    f.seekg(0);
    std::vector<uint8_t> buf(sz);
    if (sz) f.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(sz));
    return buf;
}

void write_text(const std::string& path, const std::string& content) {
    std::ofstream out(path);
    if (!out) throw std::runtime_error("Cannot write file: " + path);
    out << content;
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc >= 2 && (std::string(argv[1]) == "--version" || std::string(argv[1]) == "-v")) {
            std::cout << "KODEX v1.1.0 - Made by Amar Rassam\n";
            return 0;
        }
        if (argc >= 3 && std::string(argv[1]) == "check") {
            auto src = read_text(argv[2]);
            auto toks = kodex::lex(src);
            kodex::Parser parser(toks);
            auto prog = parser.parse();
            std::cout << "KODEX check OK: " << argv[2]
                      << " (" << prog.fields.size() << " fields, "
                      << prog.reversibles.size() << " reversibles, "
                      << prog.ciphers.size() << " ciphers, "
                      << prog.codecs.size() << " codecs, "
                      << prog.pipelines.size() << " pipelines)\n";
            return 0;
        }

        if (argc >= 3 && std::string(argv[1]) == "fmt") {
            auto src = read_text(argv[2]);
            auto toks = kodex::lex(src);
            kodex::Parser parser(toks);
            auto prog = parser.parse();
            std::cout << kodex::format_kdx(prog);
            return 0;
        }

        std::string src;
        std::string out_hpp = "generated_codec.hpp";
        std::string out_ll;
        std::string corpus_path;

        if (argc >= 2) {
            src = read_text(argv[1]);
            for (int i = 2; i < argc; ++i) {
                std::string a = argv[i];
                if (a == "--emit-llvm" && i + 1 < argc) {
                    out_ll = argv[++i];
                } else if (a == "--autotune" && i + 1 < argc) {
                    corpus_path = argv[++i];
                } else {
                    out_hpp = a;
                }
            }
        } else {
            src = R"(
                field GF256 = gf(8, 0x11B) @isa(gfni, avx2, neon);
                reversible FloatAndStruct {
                    transpose 4;
                    scan_rev xor;
                    rot_bytes 1;
                }
                codec UltraFloat {
                    transform: FloatAndStruct;
                    coder: arith32;
                    table_bits: 18;
                    apm: true;
                    lrm: true;
                }
            )";
        }

        if (!corpus_path.empty()) {
            auto sample = read_bytes(corpus_path);
            kodex::autotune_recommend(sample);
        }

        auto tokens = kodex::lex(src);
        kodex::Parser parser(tokens);
        auto prog = parser.parse();

        if (!out_ll.empty()) {
            write_text(out_ll, kodex::emit_llvm_ir(prog));
            std::cout << "KODEX emitted LLVM IR -> " << out_ll << "\n";
        }

        write_text(out_hpp, kodex::emit_cpp(prog));
        std::cout << "KODEX compiled successfully -> " << out_hpp << "\n"
                  << "  Fields lowered (GF8/GF16)      : " << prog.fields.size() << "\n"
                  << "  Bijective transforms inverted  : " << prog.reversibles.size() << "\n"
                  << "  Constant-time ciphers verified : " << prog.ciphers.size() << "\n"
                  << "  Codecs (arith32 / rans4) built : " << prog.codecs.size() << "\n"
                  << "  L2-tiled pipelines generated   : " << prog.pipelines.size() << "\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "KODEX Compile Error: " << e.what() << "\n";
        return 1;
    }
}
