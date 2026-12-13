# Reed–Solomon Error Correction on Finite Fields  
### FFT in Finite Fields – Application to Digital Architecture

This project focuses on the **design and implementation of a Reed–Solomon error-correcting code over finite fields**.  
The project combines **software simulation in C++**, **validation using MATLAB**, and prepares the ground for a **future hardware implementation on FPGA within a RISC-V architecture**.

Reed–Solomon codes are widely used in **digital communication and storage systems**, including satellite communications, QR codes, CDs/DVDs, and deep-space communication.

---

# Project Structure

```
projet_ECC/
│
├── doc/                # Documentation (subject,proposition , references)
├── SW/ 
      ── include/            # C++ header files (.hpp)
      ── src/                # C++ source files (.cpp)
      ── rs/                 # Updated files (use them on piriority but before you need to install & copy them on your hulotte file and change the CMake then Run) <a href = 'https://github.com/sudo-LuSer/hulotte'>Here myFork of hulotte</a>
      ── matlab/             # MATLAB validation scripts
├── HW/ 
      ── rs_enc/               # VHDL implementation for FPGA for simple polynomial & extensions to CHIMERE
└── README.md           # Project documentation
```

---

# Project Objectives

The main objectives of this project are:

- Implement arithmetic over **finite fields GF(2^m)**
- Implement a **Reed–Solomon encoder**
- Implement a **Reed–Solomon decoder capable of correcting errors**
- Validate the implementation using **MATLAB**
- Prepare the architecture for **FPGA implementation using VHDL**
- Evaluate **algorithm performance and execution time**

---

# Requirements

To compile and run the project, you need:

### Required

- **C++ compiler supporting C++17**
  - GCC ≥ 7
  - Clang ≥ 5
  - MSVC ≥ 2017

- **Program supporting VHDL simulations**
  - Vivado

- **Make**

### Optional

- **MATLAB** with *Communications Toolbox* for validation

---

# Compilation

A **Makefile** is provided at the root of the project.

### Linux / macOS

```bash
mkdir build && cd build 
cmake .. 
make 
```

### Windows (MinGW)

```bash
mingw32-cmake (I guess else use wsl)
```

This generates:

- object files in `build/`
- executable `RS_RUN` (or `RS_RUN.exe`)

---

# Cleaning Generated Files

```bash
make clean
```

---

# Running the Program

After compilation:

### Linux / macOS

```bash
./RS_RUN
```

### Windows

```bash
RS_RUN.exe
```

---

# Demonstration Workflow

The program performs the following steps:

1. Construction of the **Galois Field GF(2³)**
2. Encoding of a **message of length k = 3**
3. Generation of a **Reed–Solomon codeword (7,3)**
4. Injection of an artificial error
5. Computation of **syndromes**
6. Error location using **Berlekamp–Massey algorithm**
7. Error search using **Chien search**
8. Error magnitude computation using **Forney algorithm**
9. Correction of the corrupted symbol

Execution times for major operations are displayed in the console.

---

# Reed–Solomon Parameters

Example parameters used in the demonstration:

| Parameter | Value |
|----------|------|
| Field | GF(2³) |
| Code | RS(7,3) |
| Message length | k = 3 |
| Codeword length | n = 7 |
| Error correction capability | t = 2 |

Where:

```
t = (n - k) / 2
```

---

# Implemented Algorithms

## Finite Field Arithmetic

- Galois Field generation **GF(2^m)**
- Primitive polynomial tables
- Log / Anti-log tables

Supported range:

```
2 ≤ m ≤ 20
```

---

## Reed–Solomon Encoder

- Systematic encoding
- Generator polynomial construction
- Polynomial division over GF(2^m)

---

## Reed–Solomon Decoder

The decoder includes:

1. **Syndrome computation**
2. **Berlekamp–Massey algorithm** (error locator polynomial)
3. **Chien search** (error position detection)
4. **Forney algorithm** (error magnitude evaluation)
5. **Error correction**

---

# MATLAB Validation

The script:

```
matlab/rs_test.m
```

reproduces the same Reed–Solomon encoding and decoding process using MATLAB’s **Communications Toolbox**.

Run in MATLAB:

```matlab
rs_test
```

This allows verification of:

- encoder correctness
- decoder correctness
- finite field arithmetic

---

# VHDL implementation

Testbench :
VHDL/EncoderDecoderRS/EncoderDecoderRS.srcs/sim_1/new/tb_rs_encoder.vhd

This will test the encoding process for a simple polynomial :
RS(7, 3)
G(x) = x^4 + 3x^3 + x^2 + 2x + 3
Primitif polynomial : x^3 + x + 1

We send the following message : "1, 2, 3"

The output simulates the encoded message - for each cycle we output 1 symbol (data_out)

valid_out stays high while we output the encoded message : 1,2,3,5,6,1,6

# Performance Measurement

The program measures execution time for:

- Polynomial division
- Encoding
- Decoding

This helps evaluate algorithm efficiency and potential **hardware acceleration on FPGA**.

---

# Future Work

A simple test in a large base of digital communication circuit can be amusing : 

```mermaid
flowchart LR
    A["Message (PC)"] -->|Ethernet| B["ENIGMA ENC FPGA"]
    B --> C["Encodeur_RS FPGA"]
    C --> D["Injecteur d'erreurs FPGA"]
    D --> |Ethernet| E["Décodeur C++"]
    E --> |Ethernet| F["ENIGMA DEC FPGA"]
    F --> |Ethernet| G["Message d'origine PC"]
```

Planned extensions include:

- Implementation of **FFT over finite fields** : Impossible because n = 1 << m -1 so doesn't work 
- **VHDL hardware implementation** : We have already a hardware encoder 
- Integration into a **RISC-V processor** : I have no idea how 
- FPGA deployment and benchmarking : the circuit above may be very amusing 
- Support for larger codes (e.g. **RS(255,223)**) : our encodec can support to : 2^20 so very performative

---

# Applications

Reed–Solomon codes are used in:

- Digital communications
- Optical storage (CD/DVD/Blu-ray)
- Satellite communication
- QR codes
- Data storage systems
- Space communication

---

# Authors

**Nasr-Allah HITAR**  
**Khalil BITAR**

ENSEIRB-MATMECA – Bordeaux INP

Project developed within the course:

**UE Projet Thématique**

Supervisor:  
**Camille Leroux**

---

# License

This project is intended for **academic and research purposes**.


## MIPP SIMD acceleration

The original algebraic decoder pipeline is retained: syndrome computation,
Berlekamp–Massey, Chien search, Forney magnitudes, and the final correction.
When MIPP is available, independent syndrome roots and Chien positions are
evaluated in SIMD lanes. Berlekamp–Massey polynomial updates, discrepancy
products, Forney polynomial evaluations, and the syndrome-locator product also
use MIPP vector operations where the data layout permits it.

The vector finite-field multiplier uses carry-less polynomial arithmetic over
the same `GF(2^m)` and the configured primitive polynomial. This avoids
per-lane scalar table lookups. Non-vector tails use the original scalar field
operations. The implementation therefore remains usable when MIPP is not
available, but the MIPP build is required to enable explicit SIMD instructions.

### Build with MIPP

MIPP is header-only for the operations used by this decoder. Pass the directory
that contains `mipp.h` to CMake:

```bash
cmake -S SW -B SW/build -DMIPP_INCLUDE_DIR=/path/to/MIPP/include -DCMAKE_BUILD_TYPE=Release
cmake --build SW/build -j
ctest --test-dir SW/build --output-on-failure
```

For x86, use an appropriate compiler target such as `-march=native` to enable
the best instruction set supported by the build machine. The SIMD path can be
disabled for comparison by omitting MIPP from the include path; benchmark both
builds on the target hardware before drawing performance conclusions.

## Finite-field multiplication: Barrett and Montgomery

The field is represented in the polynomial basis. Therefore the modulus is the
primitive polynomial p(x) over GF(2), and multiplication is a carry-less
polynomial product followed by polynomial reduction. This is not integer
multiplication modulo 2^m or modulo 2^m-1.

GaloisField::mul() now uses polynomial Barrett reduction. The implementation
precomputes the polynomial quotient mu(x) = floor(x^(2m) / p(x)) and reduces
a carry-less product using shifts, carry-less products and one final
polynomial correction. GaloisField::mul_log() retains the log/antilog
implementation as a reference. GaloisField::mul_batch() applies the same
Barrett reduction to independent products and uses MIPP uint64_t lanes when
RS_USE_MIPP is enabled.

Polynomial Montgomery arithmetic is also exposed for sustained computations
whose operands can remain in Montgomery representation:

- to_montgomery(a) converts a into the representation associated with R(x) = x^m.
- montgomery_mul(a_mont, b_mont) multiplies values already in Montgomery form.
- from_montgomery(a_mont) converts the result back to the polynomial basis.
- mul_montgomery(a, b) is a convenience/reference operation that includes both
  conversions; it is not expected to beat one Barrett multiplication.

For the current encoder, the hot loop uses a precomputed multiplication-table
row for each feedback symbol. MIPP vectorizes the contiguous parity update
across generator coefficients, processing parity positions from high to low
to preserve the original recurrence. Both the standalone RS_Encoder and the
StreamPU Encoder_RS use this implementation. The Montgomery API is available
for future kernels where values can stay in Montgomery form across many
operations; converting every isolated symbol product would add overhead.

### Field arithmetic tests

The test suite compares Barrett multiplication against the log/antilog
reference, checks Montgomery round trips/products, and exercises the MIPP batch
path against scalar results for every supported field degree. Smaller fields
are checked exhaustively.

```bash
cmake -S SW -B SW/build -DMIPP_INCLUDE_DIR=/path/to/MIPP/include -DCMAKE_BUILD_TYPE=Release
cmake --build SW/build -j
ctest --test-dir SW/build --output-on-failure
```
