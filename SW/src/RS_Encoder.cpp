#include "RS_Encoder.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>

#ifdef RS_USE_MIPP
#include <mipp.h>
#endif

RS_Encoder::RS_Encoder(int n, int k, const GaloisField &gf)
    : GaloisField(gf), n(n), k(k), r(n - k), t((n - k) / 2)
{
    if (n <= k)
        throw std::invalid_argument("n must be greater than k");

    parity.resize(static_cast<std::size_t>(r));
}

void RS_Encoder::encode(const std::vector<int>& message,
                        std::vector<int>& codeword)
{
    if (message.size() != static_cast<std::size_t>(k))
        throw std::invalid_argument("RS_Encoder: message length must equal k");

    const std::vector<int>& multiplication_table = get_mul_table();
    if (multiplication_table.size() !=
        static_cast<std::size_t>(get_size()) * static_cast<std::size_t>(r))
        throw std::logic_error("RS_Encoder: call GaloisField::define_generator(n-k) before encoding");

    std::fill(parity.begin(), parity.end(), 0);

    int* __restrict par = parity.data();
    const int* __restrict mt = multiplication_table.data();
    const int* __restrict msg = message.data();

    for (int i = k - 1; i >= 0; --i) {
        const int feedback = GF_ADD(msg[i], par[r - 1]);
        const int* __restrict products = mt + static_cast<std::size_t>(feedback) * r;

#ifdef RS_USE_MIPP
        // The recurrence is sequential over message symbols, but for one
        // feedback value the generator products are a contiguous table row.
        // Process parity positions from high to low so par[j-1] is still the
        // previous recurrence state when each SIMD block is loaded.
        constexpr int lanes = mipp::N<int>();
        int end = r;
        while (end - 1 >= lanes) {
            const int start = end - lanes;
            mipp::Reg<int> previous;
            mipp::Reg<int> generator_product;
            previous.load(par + start - 1);
            generator_product.load(products + start);
            (previous ^ generator_product).store(par + start);
            end = start;
        }

        for (int j = end - 1; j > 0; --j)
            par[j] = GF_ADD(par[j - 1], products[j]);
#else
        for (int j = r - 1; j > 0; --j)
            par[j] = GF_ADD(par[j - 1], products[j]);
#endif
        par[0] = products[0];
    }

    codeword.resize(static_cast<std::size_t>(n));
    std::memcpy(codeword.data(), par, static_cast<std::size_t>(r) * sizeof(int));
    std::memcpy(codeword.data() + r, msg, static_cast<std::size_t>(k) * sizeof(int));
}
