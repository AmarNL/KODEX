# KODEX — Domain-Specific Language for Compression, Finite-Field SIMD & Deterministic Codecs

**KODEX** (`.kdx`) is a zero-dependency domain-specific systems language and compiler (`kodexc`) designed for **data compression, coding theory, cryptography, and bit-exact deterministic modeling** across **Windows, macOS, and Linux**.

Instead of writing separate encoder/decoder pairs in C++ and maintaining separate `.S` assembly files for Windows x64, SysV x64, and Apple Silicon/Linux ARM64, you write mathematical transforms, finite fields, and coupled codecs **once** in `.kdx`, and `kodexc` verifies bijectivity at compile time and lowers them into native AVX2 / ARM64 NEON C++20 headers.

---

## 1. Why KODEX Beats C++ and Hand-Written Assembly Here

| Bottleneck in C++ / Assembly | KODEX Language Primitive | What the Compiler Automatically Does |
| :--- | :--- | :--- |
| **Encoder/decoder bugs & 2x code** | `reversible` blocks | Write a transform once. `kodexc` verifies bijectivity at compile time (rejecting lossy ops) and auto-synthesizes the exact inverse `_decode` in reverse order. |
| **Hand-written `.S` files per OS/CPU** | `field F = gf(8, 0x11B)` | First-class Galois Field types auto-lower `mac_simd` multiply-accumulate loops directly into AVX2 (`vpshufb`) or ARM64 NEON (`vqtbl1q_u8` / `tbl`) with zero ABI boilerplate. |
| **Model/coder desync across OSes** | `codec` declarations | Generates both 32-bit binary arithmetic encoder and decoder from one AST using strictly deterministic integer fixed-point math (bit-exact across Windows, macOS, Linux). |

---

## 2. Language Syntax & Reference (v0.1)

### `field` — Finite-Field SIMD Primitives
Declares a `GF(2^8)` Galois Field with a primitive polynomial and emits a SIMD-accelerated `mac_simd(dst, src, n, coeff)` method:
```kodex
field GF256 = gf(8, 0x11B);
```
- `0x11B` (`x^8 + x^4 + x^3 + x + 1`): AES polynomial (uses generator `0x03`, compatible with x86-64 hardware GFNI).
- `0x11D` (`x^8 + x^4 + x^3 + x^2 + 1`): Classic Reed-Solomon / PAR2 polynomial (uses generator `0x02`).

### `reversible` — Compile-Time Verified Bijective Transforms
Every operation inside `reversible { ... }` must be mathematically invertible. `kodexc` generates both `<Name>_encode(std::vector<uint8_t>&)` and `<Name>_decode(std::vector<uint8_t>&)`:
```kodex
reversible FloatAndStruct {
    transpose 4;     // 4-byte Structure-of-Arrays byte-plane transposition
    scan_rev xor;    // Reversible XOR prefix/delta scan
    rot_bytes 1;     // Bitwise byte rotation left by 1 (inverse rotates right by 1)
}

reversible ExecutableX86 {
    bcj_x86;         // Bijective x86/x64 E8/E9 relative <-> absolute target filter
    scan_rev sub;    // Reversible byte subtraction scan (inverse uses addition)
}
```
Supported bijective operations in v0.1:
- `transpose <stride>;` (`stride > 0`)
- `bcj_x86;`
- `scan_rev sub;` / `scan_rev xor;`
- `xor_const <u8>;`
- `rot_bytes <0..7>;`

Any non-bijective or unknown operation inside `reversible` is rejected at compile time.

### `codec` — Coupled Deterministic Neural + Arithmetic Coder
Links a `reversible` transform to a deterministic integer neural context mixer (Order 0–3) + optional Adaptive Probability Map (`apm`) + 32-bit binary arithmetic coder:
```kodex
codec UltraFloat {
    transform: FloatAndStruct;
    table_bits: 18;   // 2^18 entries per context hash table (clamped to 10..22)
    apm: true;        // Secondary Symbol Estimation (Adaptive Probability Map)
}
```
Generates:
- `std::vector<uint8_t> kodex_gen::UltraFloat_compress(const std::vector<uint8_t>& raw)`
- `std::vector<uint8_t> kodex_gen::UltraFloat_decompress(const std::vector<uint8_t>& comp)`

---

## 3. Building & Testing

### Windows (MSVC x64)
```powershell
.\build.ps1
```
This builds `build\kodexc.exe`, compiles `examples\ultra_archive.kdx` into `build\generated_codec.hpp`, builds `build\kodex_tests.exe`, and runs all tests.

### macOS & Linux (Clang / GCC, x86-64 or ARM64)
```bash
chmod +x build.sh
./build.sh
```

### CMake (All Platforms)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build --output-on-failure
```

### Manual CLI Usage
```bash
# Compile a .kdx file to a C++20 SIMD header
./build/kodexc examples/ultra_archive.kdx build/generated_codec.hpp

# Or run without arguments to compile the built-in demo spec -> generated_codec.hpp
./build/kodexc
```

---

## 4. What You Can Build With KODEX

Because KODEX enforces **compile-time bijectivity**, **first-class Galois Field SIMD**, and **bit-exact fixed-point determinism**, you can use it to build:
1. **Domain-Specific Compression Codecs** — Define custom `reversible` pre-transforms (like [ultra_archive.kdx](examples/ultra_archive.kdx) or [executable_bcj.kdx](examples/executable_bcj.kdx)) and compile them into zero-dependency C++20 headers.
2. **RAID / Erasure Coding Engines** — Use `field GF256 = gf(8, 0x11B);` (see [erasure_raid.kdx](examples/erasure_raid.kdx)) to generate AVX2/NEON `mac_simd` kernels for storage clusters, backup parity, and FEC.
3. **Cryptography & Custom Ciphers** — Write Feistel or ARX transforms once as `reversible` blocks so encoder and inverse decoder can never drift out of sync.
4. **Bit-Exact Lockstep Simulation** — Multiplayer rollback netcode, physics replays, and financial ledgers that produce 100% identical outputs across Windows x64, macOS Apple Silicon, and Linux.
5. **Reversible Neural Networks & Zero-Drift Binary Protocols** — Invertible layers that save VRAM during backpropagation, and coupled encode/decode packet formats.

### Example: Using a KODEX-Generated Header in C++20
```cpp
#include "generated_codec.hpp"

int main() {
    std::vector<uint8_t> data = { /* float32 telemetry or structs */ };
    auto compressed = kodex_gen::UltraFloat_compress(data);
    auto restored   = kodex_gen::UltraFloat_decompress(compressed);

    // Use the lowered AVX2/NEON GF(2^8) kernel directly:
    kodex_gen::GF256 gf;
    std::vector<uint8_t> parity(data.size(), 0);
    gf.mac_simd(parity.data(), data.data(), data.size(), 0x5Au);
}
```

---

## 5. Planned Roadmap (v0.2+)
- **Hardware GFNI Lowering**: Emit `_mm256_gf2p8mul_epi8` automatically when compiling for Intel Ice Lake+ / AMD Zen 4+.
- **`secret` Taint Qualifier**: Compile-time rejection of secret-dependent branches and lookup tables, plus automatic `secure_wipe()` on scope exit.
- **Fused `pipeline` Blocks**: L2-cache-tiled `compress -> pad_align -> aead_seal -> par_external` code generation.
- **`@autotune(corpus)`**: Profile-guided superoptimization over a sample file corpus at compile time.
