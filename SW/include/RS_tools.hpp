#pragma once

#ifndef RS_TOOLS_H
#define RS_TOOLS_H

#include <cstddef>
#include <cstdint>
#include <vector>
#include <stdexcept>

#define GF_ADD(a,b) ((a) ^ (b))
#define GF_SUB(a,b) ((a) ^ (b))

extern const uint32_t poly_masks[21];

class GaloisField {
private:
    int m;
    int prim_poly;
    std::uint64_t field_mask;
    std::uint64_t barrett_mu;
    std::uint64_t montgomery_p_inverse;
    std::uint64_t montgomery_r2;

    static int polynomial_degree(std::uint64_t value);
    static std::uint64_t carryless_multiply(std::uint64_t a, std::uint64_t b);
    static std::uint64_t polynomial_quotient(std::uint64_t dividend, std::uint64_t divisor);
    static std::uint64_t polynomial_remainder(std::uint64_t dividend, std::uint64_t divisor);
    static std::uint64_t polynomial_inverse_mod_xm(std::uint64_t value, int degree);
    std::uint64_t montgomery_reduce_product(std::uint64_t product) const;

protected:
    int size;
    std::vector<int> alpha_to;
    std::vector<int> index_of;
    std::vector<int> generator;
    std::vector<int> mul_table;

public:
    explicit GaloisField(int m);

    int get_m() const;
    int get_prim_poly() const;
    int get_size() const;

    const std::vector<int>& get_alpha_to() const;
    const std::vector<int>& get_index_of() const;
    const std::vector<int>& get_mul_table() const;
    const std::vector<int>& get_generator() const;

    void define_generator(const int r);
    void dp_mt(const int r, const std::vector<int>& generator);

    // Default GF(2^m) multiplication: carry-less product + polynomial Barrett reduction.
    int mul(int a, int b) const;
    int mul_barrett(int a, int b) const;

    // Reference implementation using the precomputed log/antilog tables.
    int mul_log(int a, int b) const;

    // Polynomial Montgomery arithmetic. montgomery_mul() expects both operands
    // in Montgomery form; to_montgomery()/from_montgomery() convert representations.
    int to_montgomery(int value) const;
    int from_montgomery(int value_mont) const;
    int montgomery_mul(int a_mont, int b_mont) const;

    // Convenience check/reference: converts, multiplies in Montgomery form, converts back.
    // For a single isolated product this conversion overhead is not expected to be faster.
    int mul_montgomery(int a, int b) const;

    // Batch multiplication. MIPP vectorizes the polynomial Barrett kernel when
    // RS_USE_MIPP is enabled; otherwise this falls back to mul_barrett().
    void mul_batch(const int* a, const int* b, int* output, std::size_t count) const;

    inline int div(int a, int b) const {
        if (b == 0) throw std::invalid_argument("Division by zero");
        if (a == 0) return 0;
        return alpha_to[(index_of[a] - index_of[b] + (size - 1)) % (size - 1)];
    }

    inline int inv(int a) const {
        if (a <= 0 || a >= size)
            throw std::invalid_argument("inverse requires a nonzero GF element");
        const int exponent = ((size - 1) - index_of[a]) % (size - 1);
        return alpha_to[static_cast<std::size_t>(exponent)];
    }
};

#endif
