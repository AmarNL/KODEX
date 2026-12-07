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

## 2. Language Syntax & Reference (v1.0)

### `field` — Finite-Field SIMD Primitives (`GF(2^8)` & `GF(2^16)`)
```kodex
field GF256   = gf(8, 0x11B) @isa(gfni, avx2, neon);
field GF65536 = gf(16, 0x1100B);
```
- `GF(2^8)` lowers `mac_simd` to hardware **GFNI** (`_mm256_gf2p8mul_epi8`), **AVX2** (`vpshufb`), or **ARM64 NEON** (`vqtbl1q_u8`).
- `GF(2^16)` unlocks up to 65,535 erasure-coding shards.

### `reversible` — Compile-Time Verified Bijective Transforms
Every operation inside `reversible { ... }` is verified invertible at compile time and auto-inverted into `<Name>_encode` / `<Name>_decode`:
- `transpose <stride>;` / `transpose_bits;`
- `bwt;` (64 KB block Burrows-Wheeler Transform + Move-To-Front)
- `bcj_x86;`
- `scan_rev sub;` / `scan_rev xor;`
- `xor_const <u8>;` / `add_const <u8>;` / `rot_bytes <0..7>;`
- `feistel <rounds> <key_u32>;` / `arx_mix <rounds>;`

### `cipher` — Constant-Time `secret` Tainting
```kodex
cipher XChaCha20_Poly1305 {
    key: secret u8[32];
    nonce: u8[24];
    mode: constant_time_arx;
}
```
Keys must be marked `secret` and mode must be `constant_time_arx`; generated code automatically wipes secret buffers with `secure_wipe()`.

### `codec` — Coupled `arith32` (Neural+LRM+APM) or `rans4` (4-Way rANS)
```kodex
codec UltraFloat {
    transform: FloatAndStruct;
    coder: arith32;   // or rans4
    table_bits: 18;
    apm: true;
    lrm: true;
}
```

### `pipeline` — L2-Cache-Tiled `seal` / `repair` / `open`
```kodex
pipeline VaultArchive {
    tile_size: 256KB;
    compress(UltraFloat);
    pad_align(4096);
    aead_seal(XChaCha20_Poly1305);
    par_external(GF256, parity = 25%, hash = blake3);
}
```

### CLI Commands
```bash
kodexc examples/secure_vault.kdx build/generated_codec.hpp
kodexc examples/secure_vault.kdx --emit-llvm build/secure_vault.ll
kodexc examples/secure_vault.kdx --autotune sample.bin build/generated_codec.hpp
kodexc check examples/secure_vault.kdx
kodexc fmt examples/secure_vault.kdx
```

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
