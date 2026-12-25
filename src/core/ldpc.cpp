// SPDX-License-Identifier: GPL-3.0-or-later
#include "ldpc.hpp"
#include "ldpc_tables.hpp"
#include <algorithm>
#include <bitset>
#include <numeric>
#include <vector>
#include <cmath>

namespace ft8 {
namespace {

// Graph built once from the check table.
struct Graph {
    int checkDeg[kLdpcM];
    int checkVar[kLdpcM][7];      // variable index per check edge
    int varDeg[kLdpcN];
    int varCheck[kLdpcN][3];      // check index per variable edge
    int varEdge[kLdpcN][3];       // position of this variable inside that check

    Graph()
    {
        std::fill(std::begin(varDeg), std::end(varDeg), 0);
        for (int m = 0; m < kLdpcM; ++m) {
            checkDeg[m] = 0;
            for (int k = 0; k < 7; ++k) {
                const int v = kLdpcChecks[m][k];
                if (v == 0)
                    continue;
                const int n = v - 1;
                const int e = checkDeg[m]++;
                checkVar[m][e] = n;
                varCheck[n][varDeg[n]] = m;
                varEdge[n][varDeg[n]] = e;
                ++varDeg[n];
            }
        }
    }
};

const Graph& graph()
{
    static const Graph g;
    return g;
}

inline float fastAtanh2(float x)  // 2*atanh(x) with clamping
{
    x = std::clamp(x, -0.999999f, 0.999999f);
    return std::log((1.0f + x) / (1.0f - x));
}

} // namespace

int parityErrors(const Codeword& cw)
{
    const Graph& g = graph();
    int errors = 0;
    for (int m = 0; m < kLdpcM; ++m) {
        int x = 0;
        for (int e = 0; e < g.checkDeg[m]; ++e)
            x ^= cw[g.checkVar[m][e]];
        errors += x;
    }
    return errors;
}

bool crcMatches(const Codeword& cw)
{
    Payload p{};
    std::copy(cw.begin(), cw.begin() + kPayloadBits, p.begin());
    const uint16_t want = crc14(p);
    uint16_t got = 0;
    for (int i = 0; i < kCrcBits; ++i)
        got = static_cast<uint16_t>((got << 1) | cw[kPayloadBits + i]);
    return want == got;
}

LdpcResult ldpcDecode(const Llr& llr, int maxIterations, Llr* posteriorSum)
{
    const Graph& g = graph();
    float toCheck[kLdpcM][7];   // variable -> check messages, per check edge
    float toVar[kLdpcM][7];     // check -> variable messages, per check edge

    for (int m = 0; m < kLdpcM; ++m)
        for (int e = 0; e < g.checkDeg[m]; ++e) {
            toCheck[m][e] = llr[g.checkVar[m][e]];
            toVar[m][e] = 0.0f;
        }

    if (posteriorSum)
        posteriorSum->fill(0.0f);
    LdpcResult res;
    int bestErrors = kLdpcM + 1;
    for (int it = 0; it <= maxIterations; ++it) {
        // Posterior + hard decision.
        Codeword hard{};
        for (int n = 0; n < kLdpcN; ++n) {
            float sum = llr[n];
            for (int j = 0; j < g.varDeg[n]; ++j)
                sum += toVar[g.varCheck[n][j]][g.varEdge[n][j]];
            hard[n] = sum < 0.0f ? 1 : 0;
            if (posteriorSum)
                (*posteriorSum)[n] += sum;
        }
        const int errs = parityErrors(hard);
        if (errs < bestErrors) {
            bestErrors = errs;
            res.bits = hard;
        }
        res.iterations = it;
        if (errs == 0) {
            res.parityErrors = 0;
            res.ok = crcMatches(hard);
            return res;
        }
        if (it == maxIterations)
            break;

        // Variable -> check (extrinsic).
        for (int n = 0; n < kLdpcN; ++n) {
            float sum = llr[n];
            for (int j = 0; j < g.varDeg[n]; ++j)
                sum += toVar[g.varCheck[n][j]][g.varEdge[n][j]];
            for (int j = 0; j < g.varDeg[n]; ++j) {
                const int m = g.varCheck[n][j], e = g.varEdge[n][j];
                toCheck[m][e] = sum - toVar[m][e];
            }
        }
        // Check -> variable (tanh rule).
        for (int m = 0; m < kLdpcM; ++m) {
            float t[7];
            for (int e = 0; e < g.checkDeg[m]; ++e)
                t[e] = std::tanh(0.5f * std::clamp(toCheck[m][e], -40.0f, 40.0f));
            for (int e = 0; e < g.checkDeg[m]; ++e) {
                float prod = 1.0f;
                for (int k = 0; k < g.checkDeg[m]; ++k)
                    if (k != e)
                        prod *= t[k];
                toVar[m][e] = fastAtanh2(prod);
            }
        }
    }
    res.parityErrors = bestErrors;
    res.ok = false;
    return res;
}


namespace {

using Row = std::bitset<kLdpcN>;

// Generator matrix rows: row j is the codeword of the unit message e_j.
const std::array<Row, kLdpcK>& generatorRows()
{
    static const std::array<Row, kLdpcK> rows = [] {
        std::array<Row, kLdpcK> r{};
        for (int j = 0; j < kLdpcK; ++j) {
            r[j].set(j);
            for (int i = 0; i < kLdpcM; ++i)
                if (kLdpcGenerator[i][j / 8] & (0x80 >> (j % 8)))
                    r[j].set(kLdpcK + i);
        }
        return r;
    }();
    return rows;
}

} // namespace

LdpcResult osdDecode(const Llr& llr, int order2Depth, float* distance)
{
    // Reliability order.
    std::array<int, kLdpcN> order;
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&](int a, int b) { return std::fabs(llr[a]) > std::fabs(llr[b]); });

    Row hard;
    for (int n = 0; n < kLdpcN; ++n)
        if (llr[n] < 0)
            hard.set(n);

    // Gaussian elimination choosing pivots in reliability order.
    std::array<Row, kLdpcK> g = generatorRows();
    std::array<int, kLdpcK> pivot{};
    int rank = 0;
    for (int idx = 0; idx < kLdpcN && rank < kLdpcK; ++idx) {
        const int col = order[idx];
        int r = rank;
        while (r < kLdpcK && !g[r].test(col))
            ++r;
        if (r == kLdpcK)
            continue;   // dependent column
        std::swap(g[r], g[rank]);
        for (int k = 0; k < kLdpcK; ++k)
            if (k != rank && g[k].test(col))
                g[k] ^= g[rank];
        pivot[rank] = col;
        ++rank;
    }

    // Order-0 codeword from the hard decisions on the information set.
    Row c0;
    for (int r = 0; r < rank; ++r)
        if (hard.test(pivot[r]))
            c0 ^= g[r];

    auto cost = [&](const Row& c) {
        const Row diff = c ^ hard;
        float s = 0;
        for (int n = 0; n < kLdpcN; ++n)
            if (diff.test(n))
                s += std::fabs(llr[n]);
        return s;
    };

    Row best = c0;
    float bestCost = cost(c0);
    for (int a = 0; a < rank; ++a) {
        const Row c1 = c0 ^ g[a];
        const float ca = cost(c1);
        if (ca < bestCost) {
            bestCost = ca;
            best = c1;
        }
    }
    // Order 2 among the least reliable information positions.
    const int lo = std::max(0, rank - order2Depth);
    for (int a = lo; a < rank; ++a)
        for (int b = a + 1; b < rank; ++b) {
            const Row c2 = c0 ^ g[a] ^ g[b];
            const float cb = cost(c2);
            if (cb < bestCost) {
                bestCost = cb;
                best = c2;
            }
        }

    LdpcResult res;
    for (int n = 0; n < kLdpcN; ++n)
        res.bits[n] = best.test(n) ? 1 : 0;
    res.parityErrors = parityErrors(res.bits);
    res.ok = res.parityErrors == 0 && crcMatches(res.bits);
    if (distance)
        *distance = bestCost;
    return res;
}

} // namespace ft8
