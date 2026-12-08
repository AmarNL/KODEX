# KODEX (`v1.1.0`) — Domain-Specific Language for Compression, Finite-Field SIMD & Deterministic Systems

> **Guide & Preview:** [amarnl.github.io/guides/kodex.html](https://amarnl.github.io/guides/kodex.html) · **Hub:** [amarnl.github.io](https://amarnl.github.io/)

**KODEX** (`.kdx`) is a zero-dependency domain-specific systems language and compiler (`kodexc`) built for **lossless compression, Galois Field SIMD, cryptography, and bit-exact deterministic systems** across **Windows, macOS, and Linux**.

---

## Why KODEX Was Built

General-purpose languages (C++, Rust) and hand-written Assembly force you to:
1. **Write every transform twice** (encoder + decoder), risking subtle bit-corruption bugs when the inverse drifts out of sync.
2. **Maintain 4+ Assembly/SIMD implementations** (Windows x64, SysV Linux/macOS x64, Apple Silicon ARM64, Linux ARM64) for finite-field math (`GF(2^8)`, `GF(2^16)`).
3. **Fight floating-point non-determinism** across CPUs/GPUs when building neural probability models or lockstep simulations.

**KODEX solves all three at compile time:**
- Write a `reversible` transform **once** → `kodexc` verifies bijectivity at compile time and auto-synthesizes the exact inverse `_decode`.
- Declare a `field` (`GF(2^8)` / `GF(2^16)`) **once** → `kodexc` lowers `mac_simd` to **hardware GFNI**, **AVX2 (`vpshufb`)**, or **ARM64 NEON (`vqtbl1q_u8`)**.
- Declare a `cipher` or `codec` **once** → `kodexc` enforces `secret` key tainting and emits 100% bit-exact fixed-point arithmetic across Windows, macOS, and Linux.

---

## What KODEX Is Uniquely Good At

| Domain | How KODEX Helps | Example |
| :--- | :--- | :--- |
| **Extreme Data Compression** | Auto-inverted pre-transforms (`bwt`, `bcj_x86`, `ycc_r`, `transpose`, `gray_code`) + `arith32` (Neural+LRM+APM) or `rans4` | [ultra_archive.kdx](examples/ultra_archive.kdx), [image_audio.kdx](examples/image_audio.kdx) |
| **Lossless Media & Telemetry** | Bijective 8-bit `ycc_r` (RGB ↔ YCoCg-R), `stride_xor`, `gray_code`, and `transpose` | [image_audio.kdx](examples/image_audio.kdx) |
| **RAID, Backups & Erasure Coding** | `GF(2^8)` (GFNI/AVX2/NEON) and `GF(2^16)` (up to 65,535 shards) Cauchy Reed-Solomon parity | [erasure_raid.kdx](examples/erasure_raid.kdx) |
| **Cryptography & Vault Pipelines** | `feistel`, `arx_mix`, `secret` key tainting, constant-time `XChaCha20-Poly1305`, and `secure_wipe()` | [secure_vault.kdx](examples/secure_vault.kdx) |
| **Bit-Exact Lockstep Simulation** | Zero-float integer fixed-point math guarantees identical outputs across x86-64 and ARM64 | `NeuralArithCore` / `FixedAct` |
| **Zero-Drift Binary Codecs** | Single-source `encode`/`decode` and `seal`/`repair`/`open` generation | `VaultArchive::seal` / `open` |

---

## Language Reference (`v1.1.0`)

### 1. `field` — Finite-Field SIMD Primitives
```kodex
field GF256   = gf(8, 0x11B) @isa(gfni, avx2, neon); // AES/GFNI polynomial
field GF65536 = gf(16, 0x1100B);                      // 16-bit field (up to 65,535 shards)
```

### 2. `reversible` — Compile-Time Verified Bijective Transforms
Every operation inside `reversible { ... }` is proven invertible at compile time and emits both `<Name>_encode` and `<Name>_decode`:
- **Structural & Media**: `transpose <stride>;`, `transpose_bits;`, `ycc_r;`, `stride_xor <stride>;`
- **Text & Executables**: `bwt;` (64 KB Burrows-Wheeler + Move-To-Front), `bcj_x86;`
- **Scans & Bitwise**: `scan_rev sub;`, `scan_rev xor;`, `gray_code;`, `nibble_swap;`, `rot_bytes <0..7>;`, `xor_const <u8>;`, `add_const <u8>;`
- **Cryptographic Mixers**: `feistel <rounds> <key_u32>;`, `arx_mix <rounds>;`

### 3. `cipher`, `codec`, and `pipeline`
```kodex
cipher XChaCha20_Poly1305 {
    key: secret u8[32];
    nonce: u8[24];
    mode: constant_time_arx;
}

codec UltraFloat {
    transform: FloatAndStruct;
    coder: arith32;   // or rans4 (4-way interleaved division-free rANS)
    table_bits: 18;
    apm: true;
    lrm: true;
}

pipeline VaultArchive {
    tile_size: 256KB;
    compress(UltraFloat);
    pad_align(4096);
    aead_seal(XChaCha20_Poly1305);
    par_external(GF256, parity = 25%, hash = blake3);
}
```

---

## Building & Running

### Windows (MSVC x64)
```powershell
.\build.ps1
```

### macOS & Linux (Clang / GCC)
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

### CLI Commands
```bash
kodexc --version
kodexc examples/secure_vault.kdx build/generated_codec.hpp
kodexc examples/secure_vault.kdx --emit-llvm build/secure_vault.ll
kodexc examples/secure_vault.kdx --autotune README.md build/generated_codec.hpp
kodexc check examples/image_audio.kdx
kodexc fmt examples/image_audio.kdx
```

---

**Made by Amar Rassam**
