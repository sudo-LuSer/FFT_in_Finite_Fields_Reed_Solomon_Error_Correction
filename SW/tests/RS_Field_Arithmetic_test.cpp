#include "RS_tools.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef RS_USE_MIPP
#include <mipp.h>
#endif

static void require(bool condition, const std::string& message)
{
    if (!condition) throw std::runtime_error(message);
}

static void test_field_degree(int m, std::mt19937_64& rng)
{
    GaloisField gf(m);
    const int limit = gf.get_size();
    std::uniform_int_distribution<int> symbol(0, limit - 1);

    constexpr std::size_t count = 2049; // Deliberately includes a SIMD tail.
    std::vector<int> a(count), b(count), output(count);

    for (std::size_t i = 0; i < count; ++i) {
        a[i] = symbol(rng);
        b[i] = symbol(rng);

        const int reference = gf.mul_log(a[i], b[i]);
        require(gf.mul_barrett(a[i], b[i]) == reference,
                "Barrett mismatch in GF(2^" + std::to_string(m) + ")");
        require(gf.mul(a[i], b[i]) == reference,
                "default multiplication mismatch in GF(2^" + std::to_string(m) + ")");

        const int a_mont = gf.to_montgomery(a[i]);
        const int b_mont = gf.to_montgomery(b[i]);
        require(gf.from_montgomery(a_mont) == a[i],
                "Montgomery round-trip mismatch in GF(2^" + std::to_string(m) + ")");

        const int mont_product = gf.montgomery_mul(a_mont, b_mont);
        require(gf.from_montgomery(mont_product) == reference,
                "Montgomery product mismatch in GF(2^" + std::to_string(m) + ")");
        require(gf.mul_montgomery(a[i], b[i]) == reference,
                "Montgomery convenience product mismatch in GF(2^" + std::to_string(m) + ")");
    }

    gf.mul_batch(a.data(), b.data(), output.data(), count);
    for (std::size_t i = 0; i < count; ++i) {
        const int reference = gf.mul_log(a[i], b[i]);
        require(output[i] == reference,
                "batch Barrett mismatch in GF(2^" + std::to_string(m) + ")");
    }

    // Exhaustively validate the smaller fields, which catches representation
    // and polynomial-reduction edge cases that random sampling can miss.
    if (m <= 8) {
        for (int x = 0; x < limit; ++x)
            for (int y = 0; y < limit; ++y)
                require(gf.mul_barrett(x, y) == gf.mul_log(x, y),
                        "exhaustive Barrett mismatch in GF(2^" + std::to_string(m) + ")");
    }
}

int main()
{
#ifdef RS_USE_MIPP
    std::cout << "MIPP field arithmetic: " << mipp::InstructionFullType
              << ", uint64 lanes=" << mipp::N<std::uint64_t>() << '\n';
#else
    std::cout << "Scalar field arithmetic reference\n";
#endif

    try {
        std::mt19937_64 rng(0xB4AEE77ULL);
        for (int m = 2; m <= 20; ++m)
            test_field_degree(m, rng);
        std::cout << "All Barrett and Montgomery field tests passed.\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& e) {
        std::cerr << "FIELD TEST FAILURE: " << e.what() << '\n';
        return EXIT_FAILURE;
    }
}
