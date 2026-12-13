#include "RS_tools.hpp"

#include <algorithm>
#include <limits>

#ifdef RS_USE_MIPP
#include <mipp.h>
#endif

// Primitive polynomials are monic and have degree exactly m.
// The degree-17..20 entries are kept aligned with their actual field degree.
const uint32_t poly_masks[21] = {
    0,0,0x7,0xB,0x13,0x25,0x43,0x83,0x11D,
    0x211,0x409,0x805,0x1053,0x201B,0x4443,
    0x8003,0x1100B,0x20009,0x40081,0x80027,0x100009
};

int GaloisField::polynomial_degree(std::uint64_t value) {
    if (value == 0) return -1;
    int degree = -1;
    while (value != 0) {
        ++degree;
        value >>= 1;
    }
    return degree;
}

std::uint64_t GaloisField::carryless_multiply(std::uint64_t a, std::uint64_t b) {
    std::uint64_t product = 0;
    while (b != 0) {
        if (b & 1u) product ^= a;
        a <<= 1;
        b >>= 1;
    }
    return product;
}

std::uint64_t GaloisField::polynomial_quotient(std::uint64_t dividend,
                                                std::uint64_t divisor) {
    if (divisor == 0) throw std::invalid_argument("Polynomial division by zero");

    std::uint64_t quotient = 0;
    const int divisor_degree = polynomial_degree(divisor);
    while (dividend != 0) {
        const int shift = polynomial_degree(dividend) - divisor_degree;
        if (shift < 0) break;
        quotient ^= (std::uint64_t{1} << shift);
        dividend ^= (divisor << shift);
    }
    return quotient;
}

std::uint64_t GaloisField::polynomial_remainder(std::uint64_t dividend,
                                                  std::uint64_t divisor) {
    if (divisor == 0) throw std::invalid_argument("Polynomial division by zero");

    const int divisor_degree = polynomial_degree(divisor);
    while (dividend != 0) {
        const int shift = polynomial_degree(dividend) - divisor_degree;
        if (shift < 0) break;
        dividend ^= (divisor << shift);
    }
    return dividend;
}

// Extended Euclid in GF(2)[x], retaining only the low m coefficients of the
// Bezout coefficient because the Montgomery inverse is modulo x^m.
std::uint64_t GaloisField::polynomial_inverse_mod_xm(std::uint64_t value,
                                                      int degree) {
    const std::uint64_t mask = (std::uint64_t{1} << degree) - 1;
    std::uint64_t u = value & mask;
    std::uint64_t v = std::uint64_t{1} << degree;
    std::uint64_t g1 = 1;
    std::uint64_t g2 = 0;

    while (u != 1) {
        if (u == 0)
            throw std::invalid_argument("Polynomial is not invertible modulo x^m");

        int shift = polynomial_degree(u) - polynomial_degree(v);
        if (shift < 0) {
            std::swap(u, v);
            std::swap(g1, g2);
            shift = -shift;
        }

        u ^= (v << shift);
        g1 = (g1 ^ (g2 << shift)) & mask;
    }
    return g1;
}

GaloisField::GaloisField(int degree)
    : m(degree),
      prim_poly(0),
      field_mask(0),
      barrett_mu(0),
      montgomery_p_inverse(0),
      montgomery_r2(0),
      size(0)
{
    if (m < 2 || m > 20)
        throw std::invalid_argument("m must be between 2 and 20");

    prim_poly = static_cast<int>(poly_masks[m]);
    size = 1 << m;
    field_mask = (std::uint64_t{1} << m) - 1;

    if (polynomial_degree(static_cast<std::uint64_t>(prim_poly)) != m ||
        (prim_poly & 1) == 0)
        throw std::logic_error("Invalid primitive polynomial for the requested GF(2^m)");

    // Polynomial Barrett constant mu(x) = floor(x^(2m) / p(x)).
    barrett_mu = polynomial_quotient(std::uint64_t{1} << (2 * m),
                                     static_cast<std::uint64_t>(prim_poly));

    // Polynomial Montgomery constants for R(x) = x^m.
    // Since p(0) = 1, p(x) is invertible modulo x^m.
    montgomery_p_inverse = polynomial_inverse_mod_xm(
        static_cast<std::uint64_t>(prim_poly), m);
    montgomery_r2 = polynomial_remainder(std::uint64_t{1} << (2 * m),
                                         static_cast<std::uint64_t>(prim_poly));

    alpha_to.resize(static_cast<std::size_t>(size));
    index_of.resize(static_cast<std::size_t>(size));

    int value = 1;
    for (int i = 0; i < size - 1; ++i) {
        alpha_to[static_cast<std::size_t>(i)] = value;
        index_of[static_cast<std::size_t>(value)] = i;
        value <<= 1;
        if (value & size) value ^= prim_poly;
    }
    index_of[0] = -1;
}

std::uint64_t GaloisField::montgomery_reduce_product(std::uint64_t product) const {
    const std::uint64_t q =
        carryless_multiply(product & field_mask, montgomery_p_inverse) & field_mask;
    const std::uint64_t reduced =
        (product ^ carryless_multiply(q, static_cast<std::uint64_t>(prim_poly))) >> m;
    return reduced & field_mask;
}

int GaloisField::mul_barrett(int a, int b) const {
    if (a == 0 || b == 0) return 0;

    const std::uint64_t product = carryless_multiply(
        static_cast<std::uint64_t>(a), static_cast<std::uint64_t>(b));

    const std::uint64_t q1 = product >> (m - 1);
    const std::uint64_t q2 = carryless_multiply(q1, barrett_mu);
    const std::uint64_t q3 = q2 >> (m + 1);

    const std::uint64_t remainder_mask =
        (std::uint64_t{1} << (m + 1)) - 1;
    std::uint64_t remainder =
        (product & remainder_mask) ^
        (carryless_multiply(q3, static_cast<std::uint64_t>(prim_poly)) & remainder_mask);

    // Barrett leaves a remainder of degree at most m; one correction is enough.
    if (remainder & (std::uint64_t{1} << m))
        remainder ^= static_cast<std::uint64_t>(prim_poly);

    return static_cast<int>(remainder & field_mask);
}

int GaloisField::mul(int a, int b) const {
    return mul_barrett(a, b);
}

int GaloisField::mul_log(int a, int b) const {
    if (a == 0 || b == 0) return 0;
    return alpha_to[static_cast<std::size_t>(
        (index_of[static_cast<std::size_t>(a)] +
         index_of[static_cast<std::size_t>(b)]) % (size - 1))];
}

int GaloisField::to_montgomery(int value) const {
    if (value == 0) return 0;
    return static_cast<int>(montgomery_reduce_product(
        carryless_multiply(static_cast<std::uint64_t>(value), montgomery_r2)));
}

int GaloisField::from_montgomery(int value_mont) const {
    if (value_mont == 0) return 0;
    return static_cast<int>(montgomery_reduce_product(
        static_cast<std::uint64_t>(value_mont)));
}

int GaloisField::montgomery_mul(int a_mont, int b_mont) const {
    if (a_mont == 0 || b_mont == 0) return 0;
    return static_cast<int>(montgomery_reduce_product(
        carryless_multiply(static_cast<std::uint64_t>(a_mont),
                           static_cast<std::uint64_t>(b_mont))));
}

int GaloisField::mul_montgomery(int a, int b) const {
    const int a_mont = to_montgomery(a);
    const int b_mont = to_montgomery(b);
    return from_montgomery(montgomery_mul(a_mont, b_mont));
}

void GaloisField::mul_batch(const int* a,
                            const int* b,
                            int* output,
                            std::size_t count) const {
    if (count == 0) return;
    if (a == nullptr || b == nullptr || output == nullptr)
        throw std::invalid_argument("mul_batch received a null buffer");

#ifdef RS_USE_MIPP
    constexpr int lanes = mipp::N<std::uint64_t>();
    alignas(64) std::uint64_t a_lanes[lanes];
    alignas(64) std::uint64_t b_lanes[lanes];
    alignas(64) std::uint64_t out_lanes[lanes];

    const mipp::Reg<std::uint64_t> zero(std::uint64_t{0});
    const mipp::Reg<std::uint64_t> one(std::uint64_t{1});
    const mipp::Reg<std::uint64_t> primitive(static_cast<std::uint64_t>(prim_poly));
    const mipp::Reg<std::uint64_t> field_mask_reg(field_mask);
    const mipp::Reg<std::uint64_t> remainder_mask_reg(
        (std::uint64_t{1} << (m + 1)) - 1);
    const mipp::Reg<std::uint64_t> mu_reg(barrett_mu);

    auto clmul_lanes = [&](mipp::Reg<std::uint64_t> lhs,
                           mipp::Reg<std::uint64_t> rhs,
                           const int bits) {
        mipp::Reg<std::uint64_t> product(std::uint64_t{0});
        for (int bit = 0; bit < bits; ++bit) {
            const mipp::Reg<std::uint64_t> select = ((rhs & one) != zero).toReg<std::uint64_t>();
            product ^= (lhs & select);
            lhs <<= 1;
            rhs >>= 1;
        }
        return product;
    };

    std::size_t i = 0;
    for (; i + static_cast<std::size_t>(lanes) <= count;
         i += static_cast<std::size_t>(lanes)) {
        for (int lane = 0; lane < lanes; ++lane) {
            a_lanes[lane] = static_cast<std::uint64_t>(a[i + static_cast<std::size_t>(lane)]);
            b_lanes[lane] = static_cast<std::uint64_t>(b[i + static_cast<std::size_t>(lane)]);
        }

        mipp::Reg<std::uint64_t> av, bv;
        av.load(a_lanes);
        bv.load(b_lanes);

        const mipp::Reg<std::uint64_t> product =
            clmul_lanes(av, bv, m);
        const mipp::Reg<std::uint64_t> q1 = product >> (m - 1);
        const mipp::Reg<std::uint64_t> q2 =
            clmul_lanes(q1, mu_reg, m + 1);
        const mipp::Reg<std::uint64_t> q3 = q2 >> (m + 1);

        mipp::Reg<std::uint64_t> remainder =
            (product & remainder_mask_reg) ^
            (clmul_lanes(q3, primitive, m + 1) & remainder_mask_reg);
        const mipp::Reg<std::uint64_t> high_bit =
            (remainder >> m) & one;
        const mipp::Reg<std::uint64_t> correction_mask = (high_bit != zero).toReg<std::uint64_t>();
        remainder ^= (primitive & correction_mask);
        remainder &= field_mask_reg;

        remainder.store(out_lanes);
        for (int lane = 0; lane < lanes; ++lane)
            output[i + static_cast<std::size_t>(lane)] =
                static_cast<int>(out_lanes[lane]);
    }

    for (; i < count; ++i)
        output[i] = mul_barrett(a[i], b[i]);
#else
    for (std::size_t i = 0; i < count; ++i)
        output[i] = mul_barrett(a[i], b[i]);
#endif
}

void GaloisField::dp_mt(const int r, const std::vector<int>& generator) {
    if (r <= 0 || generator.size() < static_cast<std::size_t>(r))
        throw std::invalid_argument("Invalid generator polynomial for multiplication table");

    mul_table.resize(static_cast<std::size_t>(size) * static_cast<std::size_t>(r));
    int* table = mul_table.data();

    for (int x = 0; x < size; ++x)
        for (int j = 0; j < r; ++j)
            table[static_cast<std::size_t>(x) * r + j] = mul(x, generator[static_cast<std::size_t>(j)]);
}

void GaloisField::define_generator(const int r) {
    if (r <= 0 || r >= size)
        throw std::invalid_argument("Invalid Reed-Solomon redundancy");

    generator.assign(static_cast<std::size_t>(r + 1), 0);
    generator[0] = 1;

    for (int i = 1; i <= r; ++i) {
        const int alpha_i = alpha_to[static_cast<std::size_t>(i)];
        for (int j = i; j > 0; --j)
            generator[static_cast<std::size_t>(j)] =
                GF_ADD(generator[static_cast<std::size_t>(j - 1)],
                       mul(generator[static_cast<std::size_t>(j)], alpha_i));
        generator[0] = mul(generator[0], alpha_i);
    }
    dp_mt(r, generator);
}

int GaloisField::get_m() const { return m; }
int GaloisField::get_prim_poly() const { return prim_poly; }
int GaloisField::get_size() const { return size; }
const std::vector<int>& GaloisField::get_alpha_to() const { return alpha_to; }
const std::vector<int>& GaloisField::get_index_of() const { return index_of; }
const std::vector<int>& GaloisField::get_generator() const { return generator; }
const std::vector<int>& GaloisField::get_mul_table() const { return mul_table; }
