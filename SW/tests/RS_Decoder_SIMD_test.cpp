#include "RS_tools.hpp"
#include "RS_Encoder.hpp"
#include "RS_Decoder.hpp"

#ifdef RS_USE_MIPP
#include <mipp.h>
#endif

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

static void require(bool condition, const std::string& message)
{
    if (!condition) throw std::runtime_error(message);
}

static void test_code(int m, int n, int k, int trials, unsigned seed)
{
    GaloisField gf(m);
    gf.define_generator(n - k);

    RS_Encoder encoder(n, k, gf);
    RS_Decoder decoder(n, k, gf);

    const int t = (n - k) / 2;
    std::mt19937 rng(seed);
    std::uniform_int_distribution<int> symbol(0, gf.get_size() - 1);
    std::uniform_int_distribution<int> nonzero_error(1, gf.get_size() - 1);

    std::vector<int> positions(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) positions[static_cast<std::size_t>(i)] = i;

    for (int trial = 0; trial < trials; ++trial)
    {
        std::vector<int> message(static_cast<std::size_t>(k));
        for (int& value : message) value = symbol(rng);

        std::vector<int> codeword;
        encoder.encode(message, codeword);
        require(codeword.size() == static_cast<std::size_t>(n), "encoder returned an invalid codeword length");
        const std::vector<int> clean_syndromes = decoder.compute_syndromes(codeword);
        require(std::all_of(clean_syndromes.begin(), clean_syndromes.end(),
                            [](int value) { return value == 0; }),
                "encoder output is not a valid RS codeword");

        std::vector<int> received = codeword;
        std::shuffle(positions.begin(), positions.end(), rng);

        // Exercise every error weight from 0 through the guaranteed correction radius.
        const int error_count = trial % (t + 1);
        for (int i = 0; i < error_count; ++i)
            received[static_cast<std::size_t>(positions[static_cast<std::size_t>(i)])] ^= nonzero_error(rng);

        const std::vector<int> corrected = decoder.decode(received);
        require(corrected == codeword,
                "decoder mismatch for GF(2^" + std::to_string(m) +
                "), RS(" + std::to_string(n) + "," + std::to_string(k) +
                "), error_count=" + std::to_string(error_count));

        const std::vector<int> syndromes = decoder.compute_syndromes(corrected);
        require(std::all_of(syndromes.begin(), syndromes.end(),
                            [](int value) { return value == 0; }),
                "decoded codeword has nonzero syndromes");
    }
}

int main()
{
#ifdef RS_USE_MIPP
    std::cout << "MIPP enabled: " << mipp::InstructionFullType
              << ", lanes<int>=" << mipp::N<int>() << '\n';
#else
    std::cout << "MIPP disabled: scalar decoder path\n";
#endif

    try
    {
        test_code(3, 7, 3, 30, 0x1234u);
        test_code(4, 15, 10, 35, 0x2345u);   // odd redundancy
        test_code(8, 255, 223, 85, 0x3456u); // common byte-oriented RS code
        std::cout << "All Reed-Solomon SIMD decoder tests passed.\n";
        return EXIT_SUCCESS;
    }
    catch (const std::exception& e)
    {
        std::cerr << "TEST FAILURE: " << e.what() << '\n';
        return EXIT_FAILURE;
    }
}
