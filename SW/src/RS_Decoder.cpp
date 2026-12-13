#include "RS_Decoder.hpp"
#include <algorithm>
#include <vector>

#ifdef RS_USE_MIPP
#include <mipp.h>
#endif

#define GF_ADD(a,b) ((a) ^ (b))
#define GF_SUB(a,b) ((a) ^ (b))

#ifdef RS_USE_MIPP
namespace {

// Carry-less polynomial multiplication in GF(2^m), performed lane-wise.
// The primitive polynomial's x^m term is omitted from the reduction mask.
// Every lane remains in [0, 2^m-1]. This avoids scalar log-table lookups and
// keeps the field arithmetic portable across the SIMD backends supported by
// MIPP (SSE/AVX/AVX-512/NEON).
inline mipp::Reg<int> gf_mul_simd(mipp::Reg<int> a,
                                  mipp::Reg<int> b,
                                  const int m,
                                  const int reduction)
{
    const mipp::Reg<int> zero(0);
    const mipp::Reg<int> one(1);
    const mipp::Reg<int> red(reduction);
    const mipp::Reg<int> field_mask((1 << m) - 1);
    mipp::Reg<int> product(0);

    for (int bit = 0; bit < m; ++bit)
    {
        const mipp::Reg<int> b_mask = zero - (b & one);
        product ^= (a & b_mask);

        const mipp::Reg<int> high_bit = (a >> (m - 1)) & one;
        const mipp::Reg<int> reduction_mask = zero - high_bit;
        // Discard the x^m bit before applying the low m reduction terms.\n        a = ((a << 1) & field_mask) ^ (red & reduction_mask);
        b = b >> 1;
    }
    return product;
}

// dst[i] ^= scalar * src[i], vectorized over polynomial coefficients.
inline void gf_mul_xor_scalar_range(const int scalar,
                                    const int* src,
                                    int* dst,
                                    const int count,
                                    const GaloisField& gf)
{
    const int m = gf.get_m();
    const int reduction = gf.get_prim_poly() & ((1 << m) - 1);
    constexpr int lanes = mipp::N<int>();
    const int vector_end = (count / lanes) * lanes;
    const mipp::Reg<int> scalar_reg(scalar);

    int i = 0;
    for (; i < vector_end; i += lanes)
    {
        mipp::Reg<int> values;
        mipp::Reg<int> accum;
        values.load(src + i);
        accum.load(dst + i);
        accum ^= gf_mul_simd(scalar_reg, values, m, reduction);
        accum.store(dst + i);
    }
    for (; i < count; ++i)
        dst[i] ^= gf.mul(scalar, src[i]);
}

// dst[i] = scalar * src[i], vectorized over polynomial coefficients.
inline void gf_mul_scalar_range(const int scalar,
                                const int* src,
                                int* dst,
                                const int count,
                                const GaloisField& gf)
{
    const int m = gf.get_m();
    const int reduction = gf.get_prim_poly() & ((1 << m) - 1);
    constexpr int lanes = mipp::N<int>();
    const int vector_end = (count / lanes) * lanes;
    const mipp::Reg<int> scalar_reg(scalar);

    int i = 0;
    for (; i < vector_end; i += lanes)
    {
        mipp::Reg<int> values;
        values.load(src + i);
        gf_mul_simd(scalar_reg, values, m, reduction).store(dst + i);
    }
    for (; i < count; ++i)
        dst[i] = gf.mul(scalar, src[i]);
}

} // namespace
#endif

RS_Decoder::RS_Decoder(int n, int k, GaloisField &gf)
    : n(n), k(k), gf(gf)
{
    t = (n - k) / 2;

    AlphaPow_reg.resize(2*t);
    AlphaInv_reg.resize(n);

    int* a_pow = AlphaPow_reg.data();
    int* a_inv = AlphaInv_reg.data();

    for (int i = 0; i < 2*t; ++i)
        a_pow[i] = gf.get_alpha_to()[i+1];

    for (int i = 0; i < n; ++i)
        a_inv[i] = gf.inv(gf.get_alpha_to()[i]);
}

inline int RS_Decoder::poly_eval(const std::vector<int>& poly, int x)
{
    int result = 0;
    for (int i = static_cast<int>(poly.size()) - 1; i >= 0; --i)
        result = GF_ADD(gf.mul(result, x), poly[static_cast<std::size_t>(i)]);
    return result;
}

std::vector<int> RS_Decoder::compute_syndromes(const std::vector<int>& received)
{
    std::vector<int> synd(2*t, 0);

#ifdef RS_USE_MIPP
    // One SIMD lane evaluates one syndrome root. Horner's recurrence is
    // independent across roots, so the codeword scan is shared by each batch.
    const int m = gf.get_m();
    const int reduction = gf.get_prim_poly() & ((1 << m) - 1);
    constexpr int lanes = mipp::N<int>();
    const int vector_end = ((2*t) / lanes) * lanes;

    for (int base = 0; base < vector_end; base += lanes)
    {
        mipp::Reg<int> x;
        x.load(AlphaPow_reg.data() + base);
        mipp::Reg<int> value(0);

        for (int j = n - 1; j >= 0; --j)
        {
            value = gf_mul_simd(value, x, m, reduction);
            value ^= mipp::Reg<int>(received[static_cast<std::size_t>(j)]);
        }
        value.store(synd.data() + base);
    }

    for (int i = vector_end; i < 2*t; ++i)
        synd[static_cast<std::size_t>(i)] = poly_eval(received, AlphaPow_reg[static_cast<std::size_t>(i)]);
#else
    for (int i = 0; i < 2*t; ++i)
        synd[static_cast<std::size_t>(i)] = poly_eval(received, AlphaPow_reg[static_cast<std::size_t>(i)]);
#endif

    return synd;
}

std::vector<int> RS_Decoder::berlekamp_massey(const std::vector<int>& s)
{
    const int N = 2*t;

    std::vector<int> C(N+1, 0), B(N+1, 0), D(N+1);

#ifdef RS_USE_MIPP
    // Reused scratch space for the discrepancy dot product. The syndrome
    // terms are packed in reverse order to make both operands contiguous.
    std::vector<int> discrepancy_c(static_cast<std::size_t>(N), 0);
    std::vector<int> discrepancy_s(static_cast<std::size_t>(N), 0);
    std::vector<int> discrepancy_products(static_cast<std::size_t>(N), 0);
    constexpr int lanes = mipp::N<int>();
    const int m_field = gf.get_m();
    const int reduction = gf.get_prim_poly() & ((1 << m_field) - 1);
#endif

    C[0] = 1;
    B[0] = 1;

    int L = 0, m = 1;

    for (int r = 0; r < N; ++r)
    {
        int d = s[static_cast<std::size_t>(r)];

#ifdef RS_USE_MIPP
        for (int i = 0; i < L; ++i)
        {
            discrepancy_c[static_cast<std::size_t>(i)] = C[static_cast<std::size_t>(i + 1)];
            discrepancy_s[static_cast<std::size_t>(i)] = s[static_cast<std::size_t>(r - i - 1)];
        }

        const int vector_end = (L / lanes) * lanes;
        int i = 0;
        for (; i < vector_end; i += lanes)
        {
            mipp::Reg<int> c_values, s_values;
            c_values.load(discrepancy_c.data() + i);
            s_values.load(discrepancy_s.data() + i);
            gf_mul_simd(c_values, s_values, m_field, reduction)
                .store(discrepancy_products.data() + i);
        }
        for (; i < L; ++i)
            discrepancy_products[static_cast<std::size_t>(i)] =
                gf.mul(discrepancy_c[static_cast<std::size_t>(i)],
                       discrepancy_s[static_cast<std::size_t>(i)]);
        for (i = 0; i < L; ++i)
            d ^= discrepancy_products[static_cast<std::size_t>(i)];
#else
        for (int i = 1; i <= L; ++i)
            if (C[static_cast<std::size_t>(i)] && s[static_cast<std::size_t>(r-i)])
                d ^= gf.mul(C[static_cast<std::size_t>(i)], s[static_cast<std::size_t>(r-i)]);
#endif

        if (d != 0)
        {
            D = C;

#ifdef RS_USE_MIPP
            gf_mul_xor_scalar_range(d, B.data(), C.data() + m, N - m + 1, gf);
#else
            for (int i = 0; i <= N-m; ++i)
                if (B[static_cast<std::size_t>(i)])
                    C[static_cast<std::size_t>(i+m)] ^= gf.mul(d, B[static_cast<std::size_t>(i)]);
#endif

            if (2*L <= r)
            {
                L = r + 1 - L;
                const int inv_d = gf.inv(d);

#ifdef RS_USE_MIPP
                gf_mul_scalar_range(inv_d, D.data(), B.data(), N + 1, gf);
#else
                for (int i = 0; i <= N; ++i)
                    B[static_cast<std::size_t>(i)] = gf.mul(D[static_cast<std::size_t>(i)], inv_d);
#endif
                m = 1;
            }
            else
                ++m;
        }
        else
            ++m;
    }

    C.resize(static_cast<std::size_t>(L + 1));
    return C;
}

std::vector<int> RS_Decoder::chien_search(
    const std::vector<int>& lambda,
    std::vector<int>& error_positions)
{
    error_positions.clear();

    std::vector<int> X;
    X.reserve(static_cast<std::size_t>(t));

    const int L = static_cast<int>(lambda.size()) - 1;

#ifdef RS_USE_MIPP
    // One SIMD lane tests one codeword position. Each lane performs a Horner
    // evaluation at alpha^(-position); scalar code handles the incomplete tail.
    const int m = gf.get_m();
    const int reduction = gf.get_prim_poly() & ((1 << m) - 1);
    constexpr int lanes = mipp::N<int>();
    const int vector_end = (n / lanes) * lanes;
    std::vector<int> evaluations(static_cast<std::size_t>(lanes), 0);

    for (int base = 0; base < vector_end; base += lanes)
    {
        mipp::Reg<int> x;
        x.load(AlphaInv_reg.data() + base);
        mipp::Reg<int> value(lambda[static_cast<std::size_t>(L)]);

        for (int j = L - 1; j >= 0; --j)
        {
            value = gf_mul_simd(value, x, m, reduction);
            value ^= mipp::Reg<int>(lambda[static_cast<std::size_t>(j)]);
        }
        value.store(evaluations.data());

        for (int lane = 0; lane < lanes; ++lane)
        {
            if (evaluations[static_cast<std::size_t>(lane)] == 0)
            {
                const int position = base + lane;
                error_positions.push_back(position);
                X.push_back(AlphaInv_reg[static_cast<std::size_t>(position)]);
            }
        }
    }

    for (int position = vector_end; position < n; ++position)
    {
        const int x = AlphaInv_reg[static_cast<std::size_t>(position)];
        if (poly_eval(lambda, x) == 0)
        {
            error_positions.push_back(position);
            X.push_back(x);
        }
    }
#else
    std::vector<int> reg(lambda);

    for (int i = 0; i < n; ++i)
    {
        int sum = 0;
        for (int j = 0; j <= L; ++j)
            sum ^= reg[static_cast<std::size_t>(j)];

        if (sum == 0)
        {
            error_positions.push_back(i);
            X.push_back(AlphaInv_reg[static_cast<std::size_t>(i)]);
        }

        for (int j = 1; j <= L; ++j)
            reg[static_cast<std::size_t>(j)] =
                gf.mul(reg[static_cast<std::size_t>(j)], AlphaInv_reg[static_cast<std::size_t>(j)]);
    }
#endif

    return X;
}

static std::vector<int> formal_derivative(const std::vector<int>& poly)
{
    std::vector<int> d(poly.size() - 1, 0);
    for (std::size_t i = 1; i < poly.size(); i += 2)
        d[i-1] = poly[i];
    return d;
}

std::vector<int> RS_Decoder::forney(
    const std::vector<int>& lambda,
    const std::vector<int>& omega,
    const std::vector<int>& error_positions,
    const std::vector<int>& X)
{
    std::vector<int> error_values(X.size(), 0);
    const std::vector<int> lambda_prime = formal_derivative(lambda);

#ifdef RS_USE_MIPP
    // Numerator and derivative are evaluated in parallel over error locations.
    const int m = gf.get_m();
    const int reduction = gf.get_prim_poly() & ((1 << m) - 1);
    constexpr int lanes = mipp::N<int>();
    const int vector_end = (static_cast<int>(X.size()) / lanes) * lanes;
    std::vector<int> numerator(X.size(), 0), denominator(X.size(), 0);

    for (int base = 0; base < vector_end; base += lanes)
    {
        mipp::Reg<int> x;
        x.load(X.data() + base);
        mipp::Reg<int> num(omega.empty() ? 0 : omega.back());
        mipp::Reg<int> den(lambda_prime.empty() ? 0 : lambda_prime.back());

        for (int j = static_cast<int>(omega.size()) - 2; j >= 0; --j)
        {
            num = gf_mul_simd(num, x, m, reduction);
            num ^= mipp::Reg<int>(omega[static_cast<std::size_t>(j)]);
        }
        for (int j = static_cast<int>(lambda_prime.size()) - 2; j >= 0; --j)
        {
            den = gf_mul_simd(den, x, m, reduction);
            den ^= mipp::Reg<int>(lambda_prime[static_cast<std::size_t>(j)]);
        }
        num.store(numerator.data() + base);
        den.store(denominator.data() + base);
    }

    for (int i = vector_end; i < static_cast<int>(X.size()); ++i)
    {
        numerator[static_cast<std::size_t>(i)] = poly_eval(omega, X[static_cast<std::size_t>(i)]);
        denominator[static_cast<std::size_t>(i)] = poly_eval(lambda_prime, X[static_cast<std::size_t>(i)]);
    }
    for (std::size_t i = 0; i < X.size(); ++i)
    {
        const int den = denominator[i];
        if (den != 0)
            error_values[i] = gf.mul(numerator[i], gf.inv(den));
    }
#else
    for (std::size_t i = 0; i < X.size(); ++i)
    {
        const int Xi = X[i];
        const int num = poly_eval(omega, Xi);
        const int den = poly_eval(lambda_prime, Xi);
        if (den != 0)
            error_values[i] = gf.mul(num, gf.inv(den));
    }
#endif

    (void)error_positions;
    return error_values;
}

std::vector<int> RS_Decoder::poly_mult(
    const std::vector<int>& a,
    const std::vector<int>& b)
{
    if (a.empty() || b.empty())
        return {};

    std::vector<int> res(a.size() + b.size() - 1, 0);

#ifdef RS_USE_MIPP
    // For each coefficient of a, multiply a broadcast scalar by a SIMD block
    // of b coefficients and XOR-accumulate into the corresponding result block.
    constexpr int lanes = mipp::N<int>();
    const int m = gf.get_m();
    const int reduction = gf.get_prim_poly() & ((1 << m) - 1);
    const int vector_end = (static_cast<int>(b.size()) / lanes) * lanes;

    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (a[i] == 0) continue;
        const mipp::Reg<int> scalar(a[i]);
        int j = 0;
        for (; j < vector_end; j += lanes)
        {
            mipp::Reg<int> values, accum;
            values.load(b.data() + j);
            accum.load(res.data() + i + static_cast<std::size_t>(j));
            accum ^= gf_mul_simd(scalar, values, m, reduction);
            accum.store(res.data() + i + static_cast<std::size_t>(j));
        }
        for (; j < static_cast<int>(b.size()); ++j)
            res[i + static_cast<std::size_t>(j)] ^= gf.mul(a[i], b[static_cast<std::size_t>(j)]);
    }
#else
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (!a[i]) continue;
        for (std::size_t j = 0; j < b.size(); ++j)
            if (b[j]) res[i+j] ^= gf.mul(a[i], b[j]);
    }
#endif

    return res;
}

std::vector<int> RS_Decoder::decode(const std::vector<int>& received)
{
    const std::vector<int> synd = compute_syndromes(received);

    bool all_zero = true;
    for (int s : synd) all_zero &= (s == 0);
    if (all_zero) return received;

    const std::vector<int> lambda = berlekamp_massey(synd);
    std::vector<int> omega = poly_mult(synd, lambda);
    omega.resize(static_cast<std::size_t>(2*t));

    std::vector<int> error_positions;
    const std::vector<int> X = chien_search(lambda, error_positions);
    const std::vector<int> error_values = forney(lambda, omega, error_positions, X);

    std::vector<int> corrected = received;
    for (std::size_t i = 0; i < error_positions.size(); ++i)
        corrected[static_cast<std::size_t>(error_positions[i])] ^= error_values[i];

    return corrected;
}
