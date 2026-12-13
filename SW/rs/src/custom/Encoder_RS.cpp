#include "Encoder_RS.hpp"
#include "RS_tools.hpp"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>

#include <streampu.hpp>
#include <aff3ct.hpp>

#ifdef RS_USE_MIPP
#include <mipp.h>
#endif

using namespace spu;
using namespace spu::module;

Encoder_RS::Encoder_RS(const int n, const int k, const int m, const GaloisField& gf)
    : Stateful(), n(n), k(k), m(m), gf(gf), t((n - k) / 2), r(n - k)
{
    if (n <= k)
        throw std::invalid_argument("n must be greater than k");

    const std::string name = "Encoder_RS";
    this->set_name(name);
    this->set_short_name(name);

    auto &task = this->create_task("process");
    auto p_in  = this->create_socket_in<int>(task, "in", k * m);
    auto p_out = this->create_socket_out<int>(task, "out", n * m);

    this->create_codelet(task, [p_in, p_out](Module &module, runtime::Task &task, const size_t frame_id) -> int
    {
        auto &encoder = static_cast<Encoder_RS&>(module);
        encoder._process(static_cast<int*>(task[p_in].get_dataptr()),
                         static_cast<int*>(task[p_out].get_dataptr()),
                         static_cast<int>(frame_id));
        return runtime::status_t::SUCCESS;
    });

    parity.assign(static_cast<std::size_t>(r), 0);
    messages.resize(static_cast<std::size_t>(k));
    CodeWord.resize(static_cast<std::size_t>(n));
}

Encoder_RS* Encoder_RS::clone() const
{
    auto module = new Encoder_RS(*this);
    module->deep_copy(*this);
    return module;
}

void Encoder_RS::encode(const std::vector<int>& message,
                        std::vector<int>& codeword)
{
    if (message.size() != static_cast<std::size_t>(k))
        throw std::invalid_argument("Encoder_RS: message length must equal k");

    const std::vector<int>& multiplication_table = gf.get_mul_table();
    if (multiplication_table.size() !=
        static_cast<std::size_t>(gf.get_size()) * static_cast<std::size_t>(r))
        throw std::logic_error("Encoder_RS: call GaloisField::define_generator(n-k) before encoding");

    std::fill(parity.begin(), parity.end(), 0);

    int* __restrict par = parity.data();
    const int* __restrict mt = multiplication_table.data();
    const int* __restrict msg = message.data();

    for (int i = k - 1; i >= 0; --i) {
        const int feedback = GF_ADD(msg[i], par[r - 1]);
        const int* __restrict products = mt + static_cast<std::size_t>(feedback) * r;

#ifdef RS_USE_MIPP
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

void Encoder_RS::_process(const int* in, int* out, const int frame_id)
{
    (void)frame_id;
    spu::tools::Bit_packer::pack(in, messages.data(), k * m, 1, false, m);
    encode(messages, CodeWord);
    spu::tools::Bit_packer::unpack(CodeWord.data(), out, n * m, 1, false, m);
}
