#include "algoritmo_cambio.h"
#include <algorithm>
#include <limits>
#include <string>
#include <vector>
#include <memory>
#include <unordered_map>
#include <queue>
#include <tuple>
#include <numeric>
#include <map>
#include <iostream>
#include <cstdint>
#include <stdexcept>
#include <functional>

static int solve_near_minimum_residue(const BigInt *amount, const BigIntArray *denom,
                                      std::size_t minimum, BigInt *covered, BigIntArray *result,
                                      bool nearest);

namespace
{
constexpr std::size_t kMaxAmount = 500000;
constexpr std::size_t kInf = std::numeric_limits<std::size_t>::max() / 4;

bool to_size(const BigInt *n, std::size_t limit, std::size_t *out)
{
    if (!n || !n->digits || !out || !*n->digits)
        return false;
    std::size_t v = 0;
    for (const char *p = n->digits; *p; ++p)
    {
        if (*p < '0' || *p > '9')
            return false;
        std::size_t d = static_cast<std::size_t>(*p - '0');
        if (v > limit / 10 || (v == limit / 10 && d > limit % 10))
            return false;
        v = v * 10 + d;
    }
    *out = v;
    return true;
}

bool set_result(const std::vector<std::size_t> &counts, BigIntArray *out)
{
    if (!out || counts.empty() || !bigint_array_create(out, counts.size()))
        return false;
    for (std::size_t i = 0; i < counts.size(); ++i)
    {
        BigInt n{nullptr};
        std::string s = std::to_string(counts[i]);
        if (!bigint_init(&n, s.c_str()) || !bigint_array_set(out, i, &n))
        {
            bigint_free(&n);
            bigint_array_free(out);
            return false;
        }
        bigint_free(&n);
    }
    return true;
}

bool read_values(const BigIntArray *a, std::size_t amount, std::vector<std::size_t> *out)
{
    if (!a || !a->items || !a->len || !out)
        return false;
    out->assign(a->len, 0);
    for (std::size_t i = 0; i < a->len; ++i)
    {
        const char *p = a->items[i].digits;
        if (!p || !*p)
            return false;
        for (const char *c = p; *c; ++c)
            if (*c < '0' || *c > '9')
                return false;
        if (!to_size(&a->items[i], amount, &(*out)[i]))
            (*out)[i] = amount + 1;
    }
    return true;
}

bool solve_unlimited(std::size_t amount, const std::vector<std::size_t> &values,
                     std::size_t min_coins, std::size_t max_coins, std::vector<std::size_t> *counts)
{
    max_coins = std::min(max_coins, amount + 1);
    if (min_coins > max_coins)
        return false;
    std::vector<std::size_t> best(amount + 1, kInf), prev(amount + 1),
        coin(amount + 1, values.size());
    best[0] = 0;
    for (std::size_t sum = 1; sum <= amount; ++sum)
    {
        for (std::size_t i = 0; i < values.size(); ++i)
        {
            std::size_t v = values[i];
            if (!v || v > sum || best[sum - v] == kInf)
                continue;
            if (best[sum - v] + 1 < best[sum])
            {
                best[sum] = best[sum - v] + 1;
                prev[sum] = sum - v;
                coin[sum] = i;
            }
        }
    }
    if (best[amount] == kInf || best[amount] < min_coins || best[amount] > max_coins)
        return false;
    counts->assign(values.size(), 0);
    for (std::size_t sum = amount; sum; sum = prev[sum])
    {
        if (coin[sum] >= values.size() || prev[sum] >= sum)
            return false;
        ++(*counts)[coin[sum]];
    }
    return true;
}

bool solve_limited(std::size_t amount, const std::vector<std::size_t> &values,
                   const std::vector<std::size_t> &stock, std::size_t min_coins,
                   std::size_t max_coins, std::vector<std::size_t> *counts)
{
    max_coins = std::min(max_coins, amount + 1);
    if (values.size() != stock.size() || min_coins > max_coins)
        return false;
    struct Node
    {
        std::shared_ptr<const Node> prev;
        std::size_t index, quantity;
    };
    std::vector<std::shared_ptr<const Node>> plans(amount + 1);
    std::vector<std::size_t> best(amount + 1, kInf);
    best[0] = 0;
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        std::size_t v = values[i];
        if (!v || v > amount)
            continue;
        std::size_t copies = std::min(stock[i], amount / v);
        // Binary grouping makes bounded knapsack O(amount * log(stock)).
        for (std::size_t chunk = 1; copies;)
        {
            std::size_t take = std::min(chunk, copies);
            copies -= take;
            std::size_t cost = take * v;
            for (std::size_t sum = amount; sum >= cost; --sum)
            {
                if (best[sum - cost] != kInf && best[sum - cost] + take < best[sum])
                {
                    best[sum] = best[sum - cost] + take;
                    plans[sum] = std::make_shared<Node>(Node{plans[sum - cost], i, take});
                }
                if (sum == cost)
                    break;
            }
            if (chunk > amount / 2)
                chunk = amount;
            else
                chunk *= 2;
        }
    }
    if (best[amount] == kInf || best[amount] < min_coins || best[amount] > max_coins)
        return false;
    counts->assign(values.size(), 0);
    auto plan = plans[amount];
    while (plan)
    {
        (*counts)[plan->index] += plan->quantity;
        plan = plan->prev;
    }
    return true;
}

// Exact two-denomination Diophantine solver using the native arbitrary-size
// BigInt implementation. All modular-inverse arithmetic uses small (<=50000)
// coprime coefficients; money, stock, quotient and coin counts stay BigInt.
struct ManagedBig
{
    BigInt number{nullptr};
    ManagedBig() = default;
    explicit ManagedBig(const std::string &digits)
    {
        if (!bigint_init(&number, digits.c_str()))
            throw std::runtime_error("BigInt initialization failed");
    }
    ManagedBig(const ManagedBig &) = delete;
    ManagedBig &operator=(const ManagedBig &) = delete;
    ~ManagedBig()
    {
        bigint_free(&number);
    }
};

long long inverse_mod(long long x, long long modulus)
{
    if (modulus == 1)
        return 0;
    long long oldR = modulus, r = x % modulus, oldT = 0, t = 1;
    while (r != 0)
    {
        long long quotient = oldR / r;
        long long nextR = oldR - quotient * r;
        long long nextT = oldT - quotient * t;
        oldR = r;
        r = nextR;
        oldT = t;
        t = nextT;
    }
    if (oldR != 1)
        return -1;
    return ((oldT % modulus) + modulus) % modulus;
}

// 1=success, 0=provably infeasible, -1=coefficients too large for this route.
int solve_large_two(const BigInt *amount, const BigIntArray *denom, const BigIntArray *stock,
                    std::size_t minCoins, std::size_t maxCoins, BigIntArray *result)
{
    if (!amount || !denom || !denom->items || denom->len != 2 || !result ||
        (stock && (!stock->items || stock->len != 2)))
        return -1;
    std::size_t d0 = 0, d1 = 0;
    if (!to_size(&denom->items[0], 50000, &d0) || !to_size(&denom->items[1], 50000, &d1) ||
        d0 == 0 || d1 == 0 || d0 == d1)
        return -1;
    const std::size_t high = d0 > d1 ? 0 : 1, low = 1 - high;
    std::size_t a = std::max(d0, d1), b = std::min(d0, d1);
    std::size_t divisor = std::gcd(a, b), A = a / divisor, B = b / divisor;
    ManagedBig g(std::to_string(divisor)), highCoin(std::to_string(a)), lowCoin(std::to_string(b)),
        one("1"), period(std::to_string(B));
    ManagedBig C, remainderG;
    if (!bigint_divmod(amount, &g.number, &C.number, &remainderG.number))
        return -1;
    if (!bigint_is_zero(&remainderG.number))
        return 0;
    ManagedBig cQuotient, cResidue;
    if (!bigint_divmod(&C.number, &period.number, &cQuotient.number, &cResidue.number))
        return -1;
    std::size_t residue = 0;
    if (!to_size(&cResidue.number, B - 1, &residue))
        return -1;
    long long inverse = inverse_mod(static_cast<long long>(A), static_cast<long long>(B));
    if (inverse < 0)
        return -1;
    std::size_t x0 = static_cast<std::size_t>(
        (static_cast<std::uint64_t>(residue) * static_cast<std::uint64_t>(inverse)) % B);
    ManagedBig initial(std::to_string(x0)), qMax, remainderA;
    if (!bigint_divmod(amount, &highCoin.number, &qMax.number, &remainderA.number))
        return -1;
    ManagedBig upper;
    if (stock && bigint_compare(&qMax.number, &stock->items[high]) > 0)
    {
        if (!bigint_set(&upper.number, &stock->items[high]))
            return -1;
    }
    else
    {
        if (!bigint_set(&upper.number, &qMax.number))
            return -1;
    }
    if (bigint_compare(&upper.number, &initial.number) < 0)
        return 0;
    ManagedBig upperDelta, numberOfSteps, unused, scaled, x;
    if (!bigint_subtract(&upper.number, &initial.number, &upperDelta.number) ||
        !bigint_divmod(&upperDelta.number, &period.number, &numberOfSteps.number, &unused.number) ||
        !bigint_multiply(&numberOfSteps.number, &period.number, &scaled.number) ||
        !bigint_add(&initial.number, &scaled.number, &x.number))
        return -1;
    ManagedBig paid, remaining, y, unusedY, total;
    if (!bigint_multiply(&x.number, &highCoin.number, &paid.number) ||
        !bigint_subtract(amount, &paid.number, &remaining.number) ||
        !bigint_divmod(&remaining.number, &lowCoin.number, &y.number, &unusedY.number) ||
        !bigint_is_zero(&unusedY.number) || !bigint_add(&x.number, &y.number, &total.number))
        return -1;
    if (stock && bigint_compare(&y.number, &stock->items[low]) > 0)
        return 0;
    ManagedBig minimum(std::to_string(minCoins));
    if (bigint_compare(&total.number, &minimum.number) < 0)
    {
        // Moving one period B from x to y increases coin count by A-B.
        ManagedBig deficit, delta(std::to_string(A - B)), adjusted, division, rest, steps, withdraw,
            received, xNext, yNext, totalNext;
        if (!bigint_subtract(&minimum.number, &total.number, &deficit.number) ||
            !bigint_add(&deficit.number, &delta.number, &adjusted.number) ||
            !bigint_subtract(&adjusted.number, &one.number, &division.number) ||
            !bigint_divmod(&division.number, &delta.number, &steps.number, &rest.number) ||
            !bigint_multiply(&steps.number, &period.number, &withdraw.number))
            return -1;
        if (bigint_compare(&x.number, &withdraw.number) < 0)
            return 0;
        ManagedBig otherPeriod(std::to_string(A));
        if (!bigint_subtract(&x.number, &withdraw.number, &xNext.number) ||
            !bigint_multiply(&steps.number, &otherPeriod.number, &received.number) ||
            !bigint_add(&y.number, &received.number, &yNext.number) ||
            !bigint_add(&xNext.number, &yNext.number, &totalNext.number))
            return -1;
        if (stock && bigint_compare(&yNext.number, &stock->items[low]) > 0)
            return 0;
        if (!bigint_set(&x.number, &xNext.number) || !bigint_set(&y.number, &yNext.number) ||
            !bigint_set(&total.number, &totalNext.number))
            return -1;
    }
    if (maxCoins != std::numeric_limits<std::size_t>::max())
    {
        ManagedBig maximum(std::to_string(maxCoins));
        if (bigint_compare(&total.number, &maximum.number) > 0)
            return 0;
    }
    if (!bigint_array_create(result, 2))
        return -1;
    if (!bigint_array_set(result, high, &x.number) || !bigint_array_set(result, low, &y.number))
    {
        bigint_array_free(result);
        return -1;
    }
    return 1;
}

// 1=found (provably minimal admissible number of coins), -1=inconclusive.
// Exhausts all one-/two-/three-/four-piece combinations with meet-in-the-
// middle pair sums. No allocation proportional to the monetary amount.
int solve_large_up_to_four(const BigInt *amount, const BigIntArray *denom, const BigIntArray *stock,
                           std::size_t minimum, std::size_t maximum, BigIntArray *out)
{
    if (!amount || !denom || !denom->items || !out || !denom->len || denom->len > 64 ||
        minimum > 4 || maximum == 0 || (stock && (!stock->items || stock->len != denom->len)))
        return -1;
    std::size_t n = denom->len, limit = std::min(maximum, std::size_t(4));
    ManagedBig one("1"), two("2"), three("3"), four("4");
    const BigInt *quantities[] = {nullptr, &one.number, &two.number, &three.number, &four.number};
    auto available = [&](std::initializer_list<std::size_t> indices) -> bool
    {
        if (!stock)
            return true;
        for (std::size_t i : indices)
        {
            std::size_t used = 0;
            for (std::size_t j : indices)
                if (i == j)
                    ++used;
            if (bigint_compare(&stock->items[i], quantities[used]) < 0)
                return false;
        }
        return true;
    };
    auto finish = [&](std::initializer_list<std::size_t> indices) -> int
    {
        std::vector<std::size_t> counts(n, 0);
        for (std::size_t i : indices)
            ++counts[i];
        return set_result(counts, out) ? 1 : -1;
    };
    if (minimum <= 1 && limit >= 1)
        for (std::size_t i = 0; i < n; ++i)
            if (bigint_compare(amount, &denom->items[i]) == 0 && available({i}))
                return finish({i});
    if (limit < 2)
        return -1;
    using Pair = std::pair<std::size_t, std::size_t>;
    std::unordered_map<std::string, std::vector<Pair>> pairs;
    for (std::size_t i = 0; i < n; ++i)
        for (std::size_t j = i; j < n; ++j)
        {
            if (!available({i, j}))
                continue;
            ManagedBig sum;
            if (!bigint_add(&denom->items[i], &denom->items[j], &sum.number))
                return -1;
            int cmp = bigint_compare(&sum.number, amount);
            if (cmp > 0)
                continue;
            if (cmp == 0 && minimum <= 2)
                return finish({i, j});
            pairs[sum.number.digits].emplace_back(i, j);
        }
    if (limit >= 3 && minimum <= 3)
        for (std::size_t i = 0; i < n; ++i)
        {
            if (bigint_compare(&denom->items[i], amount) > 0)
                continue;
            ManagedBig complement;
            if (!bigint_subtract(amount, &denom->items[i], &complement.number))
                return -1;
            auto it = pairs.find(complement.number.digits);
            if (it == pairs.end())
                continue;
            for (const Pair &p : it->second)
                if (available({i, p.first, p.second}))
                    return finish({i, p.first, p.second});
        }
    if (limit >= 4 && minimum <= 4)
        for (const auto &[str, first] : pairs)
        {
            ManagedBig sum(str), complement;
            if (!bigint_subtract(amount, &sum.number, &complement.number))
                return -1;
            auto it = pairs.find(complement.number.digits);
            if (it == pairs.end())
                continue;
            for (const Pair &a : first)
                for (const Pair &b : it->second)
                    if (available({a.first, a.second, b.first, b.second}))
                        return finish({a.first, a.second, b.first, b.second});
        }
    return -1;
}

// Certify five-to-eight coins with at most eight denominations, nine-to-
// twelve with at most five, and thirteen-to-twenty with at most four.
// All searches are combinatorially bounded and independent of amount size.
// A missing witness means "inconclusive", never "impossible".
int solve_large_five_to_twenty(const BigInt *amount, const BigIntArray *denom,
                               const BigIntArray *stock, std::size_t minimum, std::size_t maximum,
                               BigIntArray *out)
{
    if (!amount || !amount->digits || !denom || !denom->items || !out || denom->len == 0 ||
        denom->len > 8 || maximum < 5 || minimum > maximum ||
        (stock && (!stock->items || stock->len != denom->len)))
        return -1;

    // No combination of the allowed number of coins can pay more
    // than maxDepth times the largest available denomination.
    // This rigorous cutoff saves large BigInt searches on 10k-digit inputs.
    const std::size_t maxDepth = std::min(maximum, std::size_t(denom->len <= 4   ? 20
                                                               : denom->len <= 5 ? 12
                                                                                 : 8));
    const BigInt *largest = &denom->items[0];
    for (std::size_t i = 0; i < denom->len; ++i)
    {
        if (!denom->items[i].digits)
            return -1;
        if (bigint_compare(&denom->items[i], largest) > 0)
            largest = &denom->items[i];
    }
    ManagedBig countLimit(std::to_string(maxDepth)), maximumCovered;
    if (!bigint_multiply(largest, &countLimit.number, &maximumCovered.number))
        return -1;
    if (bigint_compare(amount, &maximumCovered.number) > 0)
        return -1;

    ManagedBig quantities[21];
    for (std::size_t i = 1; i <= 20; ++i)
        if (!bigint_init(&quantities[i].number, std::to_string(i).c_str()))
            return -1;
    std::vector<std::size_t> counts(denom->len, 0);
    const auto find = [&](auto &&self, const BigInt *remaining, std::size_t first,
                          std::size_t left) -> int
    {
        if (!left)
            return bigint_is_zero(remaining) ? 1 : 0;
        if (bigint_is_zero(remaining))
            return 0;
        for (std::size_t i = first; i < denom->len; ++i)
        {
            if (!denom->items[i].digits || bigint_is_zero(&denom->items[i]) ||
                bigint_compare(&denom->items[i], remaining) > 0)
                continue;
            if (stock && bigint_compare(&stock->items[i], &quantities[counts[i] + 1].number) < 0)
                continue;
            ManagedBig next;
            if (!bigint_subtract(remaining, &denom->items[i], &next.number))
                return -1;
            ++counts[i];
            int found = self(self, &next.number, i, left - 1);
            if (found == 1)
                return 1;
            --counts[i];
            if (found < 0)
                return -1;
        }
        return 0;
    };
    for (std::size_t depth = std::max(minimum, std::size_t(5));
         depth <= std::min(maximum, std::size_t(denom->len <= 4   ? 20
                                                : denom->len <= 5 ? 12
                                                                  : 8));
         ++depth)
    {
        int found = find(find, amount, 0, depth);
        if (found == 1)
            return set_result(counts, out) ? 1 : -1;
        if (found < 0)
            return -1;
    }
    return -1;
}

// Sparse exact bounded BigInt change for <=512 physical coins. Every
// state carries both sum and piece count (a lower coin bound can require
// choosing a non-optimal number of pieces for the same amount).
// 1=valid, 0=provably impossible, -1=inventory too large for this route.
// Caller may pass 'covered' for closest-change semantics.
int solve_large_sparse(const BigInt *amount, const BigIntArray *denomination,
                       const BigIntArray *stock, std::size_t minCoins, std::size_t maxCoins,
                       BigIntArray *result, BigInt *covered = nullptr)
{
    if (!amount || !denomination || !denomination->items || !stock || !stock->items ||
        stock->len != denomination->len || !result)
        return -1;
    std::vector<std::size_t> amounts;
    std::size_t sumStock = 0;
    for (std::size_t i = 0; i < stock->len; ++i)
    {
        std::size_t current = 0;
        if (!to_size(&stock->items[i], 512, &current))
            return -1;
        if (current > 512 - sumStock)
            return -1;
        amounts.push_back(current);
        sumStock += current;
    }
    struct Node
    {
        std::shared_ptr<const Node> prior;
        std::size_t index, quantity;
    };
    using Plan = std::shared_ptr<const Node>;
    using Key = std::pair<std::string, std::size_t>;
    std::map<Key, Plan> states{{Key{"0", 0}, nullptr}};
    for (std::size_t i = 0; i < denomination->len; ++i)
    {
        if (bigint_is_zero(&denomination->items[i]))
            return 0;
        std::size_t remaining = amounts[i];
        for (std::size_t bundle = 1; remaining;)
        {
            const std::size_t take = std::min(bundle, remaining);
            remaining -= take;
            ManagedBig units(std::to_string(take)), contribution;
            if (!bigint_multiply(&units.number, &denomination->items[i], &contribution.number))
                return 0;
            auto next = states;
            for (const auto &[key, prior] : states)
            {
                if (maxCoins != std::numeric_limits<std::size_t>::max() &&
                    key.second + take > maxCoins)
                    continue;
                ManagedBig previousSum(key.first), candidate;
                if (!bigint_add(&previousSum.number, &contribution.number, &candidate.number))
                    return 0;
                if (bigint_compare(&candidate.number, amount) > 0)
                    continue;
                next.try_emplace(Key{candidate.number.digits, key.second + take},
                                 std::make_shared<Node>(Node{prior, i, take}));
            }
            if (next.size() > 250000)
            {
                // Exhausting the state budget is inconclusive, not a proof
                // that the requested amount cannot be represented.
                std::cerr << "Busqueda exacta limitada a 250000 estados de inventario\n";
                return -1;
            }
            states.swap(next);
            bundle = bundle > remaining / 2 ? remaining : bundle * 2;
        }
    }
    bool found = false;
    Key best{"0", std::numeric_limits<std::size_t>::max()};
    Plan bestPlan;
    for (const auto &[key, plan] : states)
    {
        if (key.second < minCoins || key.second > maxCoins)
            continue;
        if (covered && key.first == "0")
            continue;
        ManagedBig candidate(key.first);
        if (!covered && bigint_compare(&candidate.number, amount) != 0)
            continue;
        if (!found)
        {
            found = true;
            best = key;
            bestPlan = plan;
            continue;
        }
        ManagedBig previousBest(best.first);
        int comparison = bigint_compare(&candidate.number, &previousBest.number);
        if (comparison > 0 || (comparison == 0 && key.second < best.second))
        {
            best = key;
            bestPlan = plan;
        }
    }
    if (!found)
        return 0;
    std::vector<std::size_t> counts(denomination->len, 0);
    for (auto plan = bestPlan; plan; plan = plan->prior)
        counts[plan->index] += plan->quantity;
    if (!set_result(counts, result))
        return 0;
    if (covered)
    {
        ManagedBig value(best.first);
        if (!bigint_set(covered, &value.number))
        {
            bigint_array_free(result);
            return 0;
        }
    }
    return 1;
}

// 1 = mathematically certified optimum, 0 = proven no solution in max range,
// -1 = unsupported graph (leave legacy large-number branch unchanged).
// For largest denomination A, every smaller denomination d incurs penalty A-d.
// Minimize A*coin_count - amount in each remainder class mod A. Fill the
// remaining sum with A-coins: a shortest path then proves global optimality.
int solve_large_residue(const BigInt *amount, const BigIntArray *denom, std::size_t min_coins,
                        std::size_t max_coins, BigIntArray *result)
{
    if (!amount || !denom || !denom->items || !denom->len || !result || min_coins != 0)
        return -1;
    constexpr std::size_t kResidueLimit = 50000;
    std::vector<std::size_t> values;
    std::size_t largest = 0, indexLargest = 0;
    for (std::size_t i = 0; i < denom->len; ++i)
    {
        std::size_t v = 0;
        if (!to_size(&denom->items[i], kResidueLimit, &v) || v == 0)
            return -1;
        values.push_back(v);
        if (v > largest)
        {
            largest = v;
            indexLargest = i;
        }
    }
    if (largest < 2)
        return -1;
    BigInt divisor{nullptr}, quotient{nullptr}, remainder{nullptr};
    if (!bigint_init(&divisor, std::to_string(largest).c_str()) ||
        !bigint_divmod(amount, &divisor, &quotient, &remainder))
    {
        bigint_free(&divisor);
        bigint_free(&quotient);
        bigint_free(&remainder);
        return -1;
    }
    std::size_t target = 0;
    bool ok = to_size(&remainder, largest - 1, &target);
    bigint_free(&quotient);
    bigint_free(&remainder);
    if (!ok)
    {
        bigint_free(&divisor);
        return -1;
    }
    constexpr std::uint64_t kNoPath = std::numeric_limits<std::uint64_t>::max();
    std::vector<std::uint64_t> penalty(largest, kNoPath), money(largest, kNoPath);
    std::vector<std::size_t> predecessor(largest, largest), chosen(largest, values.size());
    using Cost = std::tuple<std::uint64_t, std::uint64_t, std::size_t>;
    std::priority_queue<Cost, std::vector<Cost>, std::greater<Cost>> work;
    penalty[0] = money[0] = 0;
    work.emplace(0, 0, 0);
    while (!work.empty())
    {
        auto [cost, base, r] = work.top();
        work.pop();
        if (penalty[r] != cost || money[r] != base)
            continue;
        for (std::size_t i = 0; i < values.size(); ++i)
        {
            std::size_t d = values[i];
            if (d == largest)
                continue;
            std::size_t next = (r + d) % largest;
            auto newCost = cost + (largest - d), newBase = base + d;
            if (newCost > penalty[next] || (newCost == penalty[next] && newBase >= money[next]))
                continue;
            penalty[next] = newCost;
            money[next] = newBase;
            predecessor[next] = r;
            chosen[next] = i;
            work.emplace(newCost, newBase, next);
        }
    }
    if (penalty[target] == kNoPath)
    {
        bigint_free(&divisor);
        return -1;
    }
    BigInt baseAmount{nullptr}, extra{nullptr}, largePieces{nullptr}, unused{nullptr};
    bool ready = bigint_init(&baseAmount, std::to_string(money[target]).c_str()) &&
                 bigint_compare(amount, &baseAmount) >= 0 &&
                 bigint_subtract(amount, &baseAmount, &extra) &&
                 bigint_divmod(&extra, &divisor, &largePieces, &unused) && bigint_is_zero(&unused);
    bigint_free(&divisor);
    bigint_free(&baseAmount);
    bigint_free(&extra);
    bigint_free(&unused);
    if (!ready)
    {
        bigint_free(&largePieces);
        return -1;
    }
    std::vector<std::size_t> counts(values.size(), 0);
    std::size_t r = target;
    for (std::size_t steps = 0; r != 0 && steps < largest; ++steps)
    {
        if (chosen[r] >= values.size() || predecessor[r] >= largest)
        {
            bigint_free(&largePieces);
            return -1;
        }
        ++counts[chosen[r]];
        r = predecessor[r];
    }
    if (r != 0)
    {
        bigint_free(&largePieces);
        return -1;
    }
    std::size_t smallPieces = 0;
    for (auto count : counts)
        smallPieces += count;
    BigInt small{nullptr}, total{nullptr}, bound{nullptr};
    ready = bigint_init(&small, std::to_string(smallPieces).c_str()) &&
            bigint_add(&largePieces, &small, &total);
    if (ready && max_coins != std::numeric_limits<std::size_t>::max())
    {
        ready = bigint_init(&bound, std::to_string(max_coins).c_str());
        if (ready && bigint_compare(&total, &bound) > 0)
        {
            bigint_free(&small);
            bigint_free(&total);
            bigint_free(&bound);
            bigint_free(&largePieces);
            return 0; // The minimal possible number of coins exceeds max.
        }
    }
    bigint_free(&small);
    bigint_free(&total);
    bigint_free(&bound);
    if (!ready)
    {
        bigint_free(&largePieces);
        return -1;
    }
    counts[indexLargest] = 0; // Include largest as BigInt without truncation.
    if (!bigint_array_create(result, values.size()))
    {
        bigint_free(&largePieces);
        return -1;
    }
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        BigInt value{nullptr};
        bool assigned = (i == indexLargest)
                            ? bigint_array_set(result, i, &largePieces)
                            : bigint_init(&value, std::to_string(counts[i]).c_str()) &&
                                  bigint_array_set(result, i, &value);
        bigint_free(&value);
        if (!assigned)
        {
            bigint_array_free(result);
            bigint_free(&largePieces);
            return -1;
        }
    }
    bigint_free(&largePieces);
    return 1;
}

int solve_large(const BigInt *amount, const BigIntArray *denom, const BigIntArray *stock,
                std::size_t min_coins, std::size_t max_coins, BigIntArray *result)
{
    if (!amount || !denom || !denom->items || !result || (stock && stock->len != denom->len))
        return 0;
    BigInt remaining{nullptr}, count{nullptr};
    if (!bigint_set(&remaining, amount) || !bigint_init(&count, "0") ||
        !bigint_array_create(result, denom->len))
    {
        bigint_free(&remaining);
        bigint_free(&count);
        return 0;
    }
    // Preserve the result order but process greedy fallback from highest to
    // lowest denomination, regardless of the caller's array order.
    std::vector<std::size_t> descending(denom->len);
    std::iota(descending.begin(), descending.end(), std::size_t(0));
    std::stable_sort(descending.begin(), descending.end(), [&](std::size_t a, std::size_t b)
                     { return bigint_compare(&denom->items[a], &denom->items[b]) > 0; });
    bool ok = true;
    for (std::size_t i : descending)
    {
        if (!ok)
            break;
        BigInt q{nullptr}, r{nullptr}, product{nullptr}, next{nullptr}, sum{nullptr};
        ok = !bigint_is_zero(&denom->items[i]) &&
             bigint_divmod(&remaining, &denom->items[i], &q, &r);
        if (ok && stock && bigint_compare(&q, &stock->items[i]) > 0)
        {
            bigint_free(&q);
            q = {nullptr};
            ok = bigint_set(&q, &stock->items[i]);
        }
        if (ok)
            ok = bigint_multiply(&q, &denom->items[i], &product) &&
                 bigint_subtract(&remaining, &product, &next) && bigint_add(&count, &q, &sum) &&
                 bigint_array_set(result, i, &q);
        if (ok)
        {
            bigint_free(&remaining);
            remaining = next;
            next = {nullptr};
            bigint_free(&count);
            count = sum;
            sum = {nullptr};
        }
        bigint_free(&q);
        bigint_free(&r);
        bigint_free(&product);
        bigint_free(&next);
        bigint_free(&sum);
    }
    BigInt lower{nullptr}, upper{nullptr};
    std::string lo = std::to_string(min_coins), hi = std::to_string(max_coins);
    // SIZE_MAX signals NO upper constraint, not an upper limit at 2^64-1.
    // An arbitrary-precision amount can legitimately require more pieces
    // than size_t can represent.
    ok = ok && bigint_is_zero(&remaining) && bigint_init(&lower, lo.c_str()) &&
         bigint_compare(&count, &lower) >= 0;
    if (ok && max_coins != std::numeric_limits<std::size_t>::max())
        ok = bigint_init(&upper, hi.c_str()) && bigint_compare(&count, &upper) <= 0;
    bigint_free(&remaining);
    bigint_free(&count);
    bigint_free(&lower);
    bigint_free(&upper);
    if (!ok)
        bigint_array_free(result);
    return ok ? 1 : 0;
}

// Rango exacto de piezas con estados (importe, piezas) y trayectorias inmutables.
bool solve_constrained(std::size_t amount, const std::vector<std::size_t> &values,
                       const std::vector<std::size_t> *stock, std::size_t min_coins,
                       std::size_t max_coins, std::vector<std::size_t> *counts)
{
    max_coins = std::min(max_coins, amount);
    if (min_coins > max_coins || amount > 20000 || max_coins > 300)
        return false;
    struct Node
    {
        std::shared_ptr<const Node> previous;
        std::size_t coin, count;
    };
    using Plan = std::shared_ptr<const Node>;
    std::size_t radix = max_coins + 1;
    std::unordered_map<std::size_t, Plan> states{{0, nullptr}};
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        std::size_t value = values[i];
        if (!value || value > amount)
            continue;
        auto next = states;
        for (const auto &[key, path] : states)
        {
            std::size_t sum = key / radix, used = key % radix;
            std::size_t max = std::min(max_coins - used, (amount - sum) / value);
            if (stock)
                max = std::min(max, (*stock)[i]);
            for (std::size_t qty = 1; qty <= max; ++qty)
            {
                auto new_key = (sum + qty * value) * radix + used + qty;
                next.try_emplace(new_key, std::make_shared<Node>(Node{path, i, qty}));
            }
        }
        states.swap(next);
        if (states.size() > 1000000)
            return false;
    }
    for (std::size_t n = min_coins; n <= max_coins; ++n)
    {
        auto it = states.find(amount * radix + n);
        if (it == states.end())
            continue;
        counts->assign(values.size(), 0);
        for (auto path = it->second; path; path = path->previous)
            (*counts)[path->coin] += path->count;
        return true;
    }
    return false;
}

// Divide a monetary system by the GCD of its denominations when all values
// fit size_t. This is exact: counts and stock do not change, and for nearest
// change only multiples of this common unit can be represented.
struct ScaledChange
{
    BigInt factor{nullptr}, amount{nullptr}, remainder{nullptr};
    BigIntArray denominations{nullptr, 0};
    ScaledChange() = default;
    ScaledChange(const ScaledChange &) = delete;
    ScaledChange &operator=(const ScaledChange &) = delete;
    ~ScaledChange()
    {
        bigint_free(&factor);
        bigint_free(&amount);
        bigint_free(&remainder);
        bigint_array_free(&denominations);
    }
};

bool scale_common_unit(const BigInt *amount, const BigIntArray *denom, ScaledChange *out)
{
    if (!amount || !denom || !denom->items || !denom->len || !out)
        return false;
    std::vector<std::size_t> values;
    std::size_t divisor = 0;
    for (std::size_t i = 0; i < denom->len; ++i)
    {
        std::size_t value = 0;
        if (!to_size(&denom->items[i], std::numeric_limits<std::size_t>::max(), &value) || !value)
            return false;
        values.push_back(value);
        divisor = std::gcd(divisor, value);
    }
    if (divisor <= 1 || !bigint_init(&out->factor, std::to_string(divisor).c_str()) ||
        !bigint_divmod(amount, &out->factor, &out->amount, &out->remainder) ||
        !bigint_array_create(&out->denominations, denom->len))
        return false;
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        BigInt candidate{nullptr};
        bool ok = bigint_init(&candidate, std::to_string(values[i] / divisor).c_str()) &&
                  bigint_array_set(&out->denominations, i, &candidate);
        bigint_free(&candidate);
        if (!ok)
            return false;
    }
    return true;
}

int solve(const BigInt *amount, const BigIntArray *denom, const BigIntArray *stock,
          std::size_t min_coins, std::size_t max_coins, BigIntArray *result)
{
    std::size_t requested = 0;
    if (!amount || !denom || !result)
        return 0;
    // For two denominations, a positive lower coin bound may require a
    // mathematically valid but non-minimal solution. Ordinary O(amount) DP
    // stores only the global optimum, and the fallback state search rejects
    // amounts >20,000. Solve the exact Diophantine interval instead.
    if (denom->len == 2 && min_coins > 0)
    {
        int exact = solve_large_two(amount, denom, stock, min_coins, max_coins, result);
        if (exact >= 0)
            return exact;
    }
    if (!to_size(amount, kMaxAmount, &requested))
    {
        int shortWitness =
            solve_large_up_to_four(amount, denom, stock, min_coins, max_coins, result);
        if (shortWitness >= 0)
            return shortWitness;
        int longerWitness =
            solve_large_five_to_twenty(amount, denom, stock, min_coins, max_coins, result);
        if (longerWitness >= 0)
            return longerWitness;
        // Exact monetary-unit normalization can recover optimal
        // solutions beyond the four-coin witness budget.
        ScaledChange scaled;
        if (scale_common_unit(amount, denom, &scaled))
        {
            if (!bigint_is_zero(&scaled.remainder))
                return 0;
            return solve(&scaled.amount, &scaled.denominations, stock, min_coins, max_coins,
                         result);
        }
        if (stock)
        {
            int sparse = solve_large_sparse(amount, denom, stock, min_coins, max_coins, result);
            if (sparse >= 0)
                return sparse;
        }
        if (denom->len == 2)
        {
            int exact = solve_large_two(amount, denom, stock, min_coins, max_coins, result);
            if (exact >= 0)
                return exact;
        }
        if (!stock)
        {
            int exact = solve_large_residue(amount, denom, min_coins, max_coins, result);
            if (exact >= 0)
                return exact;
        }
        int greedy = solve_large(amount, denom, stock, min_coins, max_coins, result);
        if (greedy)
            return greedy;
        if (!stock && min_coins > 0 && max_coins == std::numeric_limits<std::size_t>::max() &&
            denom->len >= 3)
        {
            ManagedBig covered;
            int residue = ::solve_near_minimum_residue(amount, denom, min_coins, &covered.number,
                                                       result, false);
            if (residue >= 0)
                return residue;
        }
        return 0;
    }
    std::vector<std::size_t> values;
    if (!read_values(denom, requested, &values))
        return 0;
    std::vector<std::size_t> counts;
    bool ok = false;
    if (!stock)
    {
        ok = solve_unlimited(requested, values, min_coins, max_coins, &counts);
        if (!ok && min_coins)
            ok = solve_constrained(requested, values, nullptr, min_coins, max_coins, &counts);
    }
    else
    {
        if (!stock->items || stock->len != denom->len)
            return 0;
        std::vector<std::size_t> limits;
        if (!read_values(stock, requested, &limits))
            return 0;
        ok = solve_limited(requested, values, limits, min_coins, max_coins, &counts);
        if (!ok && min_coins)
            ok = solve_constrained(requested, values, &limits, min_coins, max_coins, &counts);
    }
    return ok && set_result(counts, result) ? 1 : 0;
}

// A single largest denomination proves that an amount in
// Starting with min_coins copies of the smallest denomination and then
// filling with the largest gives a guaranteed reachable amount less than
// one largest coin below the requested amount. Test at most largest/gcd
// descending candidates, even for arbitrarily large BigInt requests.
int solve_nearest_large_two_unlimited(const BigInt *amount, const BigIntArray *denom,
                                      std::size_t min_coins, BigInt *covered, BigIntArray *result)
{
    if (!amount || !amount->digits || !denom || !denom->items || denom->len != 2 || !covered ||
        !result)
        return -1;
    std::size_t a = 0, b = 0;
    if (!to_size(&denom->items[0], 50000, &a) || !to_size(&denom->items[1], 50000, &b) || a == 0 ||
        b == 0 || a == b)
        return -1;
    const std::size_t greatest = std::max(a, b), gcd = std::gcd(a, b);
    ManagedBig increment(std::to_string(gcd)), largest(std::to_string(greatest)),
        smallest(std::to_string(std::min(a, b))), required(std::to_string(min_coins));
    ManagedBig minCost, room, quotientG, remainderG, candidate;
    ManagedBig quotientL, remainderL, extra, minimum;
    if (!bigint_multiply(&smallest.number, &required.number, &minCost.number))
        return -1;
    if (bigint_compare(amount, &minCost.number) < 0)
        return 0;
    if (!bigint_subtract(amount, &minCost.number, &room.number) ||
        !bigint_divmod(amount, &increment.number, &quotientG.number, &remainderG.number) ||
        !bigint_multiply(&quotientG.number, &increment.number, &candidate.number) ||
        !bigint_divmod(&room.number, &largest.number, &quotientL.number, &remainderL.number) ||
        !bigint_multiply(&quotientL.number, &largest.number, &extra.number) ||
        !bigint_add(&minCost.number, &extra.number, &minimum.number))
        return -1;
    for (std::size_t attempts = 0;
         attempts <= greatest / gcd && !bigint_is_zero(&candidate.number) &&
         bigint_compare(&candidate.number, &minimum.number) >= 0;
         ++attempts)
    {
        int rc = solve_large_two(&candidate.number, denom, nullptr, min_coins,
                                 std::numeric_limits<std::size_t>::max(), result);
        if (rc == 1)
        {
            if (!bigint_set(covered, &candidate.number))
            {
                bigint_array_free(result);
                return -1;
            }
            return 1;
        }
        if (rc < 0)
            return -1;
        ManagedBig previous;
        if (!bigint_subtract(&candidate.number, &increment.number, &previous.number) ||
            !bigint_set(&candidate.number, &previous.number))
            return -1;
    }
    return 0;
}

// Exact nearest two-denomination change with arbitrary-size finite stocks.
// For each smaller-coin count residue modulo a/gcd(a,b), the covered value
// increases while the larger-coin stock is saturated; after the saturation
// boundary the covered amount is constant and the fewer coins are preferable.
// Hence only the two neighbors at that boundary can be optimal.
// This scans at most 2*a/gcd(a,b) candidates with no amount-sized DP.
int solve_nearest_large_two_stock(const BigInt *amount, const BigIntArray *denom,
                                  const BigIntArray *stock, BigInt *covered, BigIntArray *result)
{
    if (!amount || !amount->digits || !denom || !denom->items || denom->len != 2 || !stock ||
        !stock->items || stock->len != 2 || !covered || !result)
        return -1;
    std::size_t values[2] = {0, 0};
    if (!to_size(&denom->items[0], 50000, &values[0]) ||
        !to_size(&denom->items[1], 50000, &values[1]) || !values[0] || !values[1] ||
        values[0] == values[1])
        return -1;
    const std::size_t high = values[0] > values[1] ? 0 : 1, low = 1 - high;
    const std::size_t periodSize = values[high] / std::gcd(values[high], values[low]);
    ManagedBig highCoin(std::to_string(values[high])), lowCoin(std::to_string(values[low])),
        period(std::to_string(periodSize)), one("1");
    ManagedBig quotient, unused, maxY, maxHighValue, capDelta, saturated;
    if (!bigint_divmod(amount, &lowCoin.number, &quotient.number, &unused.number) ||
        !bigint_set(&maxY.number, bigint_compare(&quotient.number, &stock->items[low]) < 0
                                      ? &quotient.number
                                      : &stock->items[low]) ||
        !bigint_multiply(&highCoin.number, &stock->items[high], &maxHighValue.number))
        return -1;
    const bool hasSaturated = bigint_compare(amount, &maxHighValue.number) >= 0;
    if (hasSaturated &&
        (!bigint_subtract(amount, &maxHighValue.number, &capDelta.number) ||
         !bigint_divmod(&capDelta.number, &lowCoin.number, &saturated.number, &unused.number)))
        return -1;

    ManagedBig bestAmount, bestTotal, bestX, bestY;
    bool found = false;
    const auto consider = [&](const BigInt *y) -> bool
    {
        if (bigint_compare(y, &maxY.number) > 0)
            return true;
        ManagedBig smallMoney, remaining, q, r, x, bigMoney, candidate, total;
        if (!bigint_multiply(y, &lowCoin.number, &smallMoney.number) ||
            !bigint_subtract(amount, &smallMoney.number, &remaining.number) ||
            !bigint_divmod(&remaining.number, &highCoin.number, &q.number, &r.number) ||
            !bigint_set(&x.number, bigint_compare(&q.number, &stock->items[high]) < 0
                                       ? &q.number
                                       : &stock->items[high]) ||
            !bigint_multiply(&x.number, &highCoin.number, &bigMoney.number) ||
            !bigint_add(&bigMoney.number, &smallMoney.number, &candidate.number) ||
            !bigint_add(&x.number, y, &total.number))
            return false;
        if (bigint_is_zero(&candidate.number))
            return true;
        int cmp = found ? bigint_compare(&candidate.number, &bestAmount.number) : 1;
        if (cmp > 0 || (cmp == 0 && bigint_compare(&total.number, &bestTotal.number) < 0))
        {
            if (!bigint_set(&bestAmount.number, &candidate.number) ||
                !bigint_set(&bestTotal.number, &total.number) ||
                !bigint_set(&bestX.number, &x.number) || !bigint_set(&bestY.number, y))
                return false;
            found = true;
        }
        return true;
    };
    for (std::size_t residue = 0; residue < periodSize; ++residue)
    {
        ManagedBig y0(std::to_string(residue));
        if (bigint_compare(&y0.number, &maxY.number) > 0)
            break;
        if (hasSaturated && bigint_compare(&saturated.number, &y0.number) >= 0)
        {
            const BigInt *end = bigint_compare(&saturated.number, &maxY.number) < 0
                                    ? &saturated.number
                                    : &maxY.number;
            ManagedBig delta, steps, rem, shift, candidate;
            if (!bigint_subtract(end, &y0.number, &delta.number) ||
                !bigint_divmod(&delta.number, &period.number, &steps.number, &rem.number) ||
                !bigint_multiply(&steps.number, &period.number, &shift.number) ||
                !bigint_add(&y0.number, &shift.number, &candidate.number) ||
                !consider(&candidate.number))
                return -1;
        }
        if (!hasSaturated || bigint_compare(&saturated.number, &y0.number) < 0)
        {
            if (!consider(&y0.number))
                return -1;
        }
        else
        {
            ManagedBig delta, steps, rem, next, shift, candidate;
            if (!bigint_subtract(&saturated.number, &y0.number, &delta.number) ||
                !bigint_divmod(&delta.number, &period.number, &steps.number, &rem.number) ||
                !bigint_add(&steps.number, &one.number, &next.number) ||
                !bigint_multiply(&next.number, &period.number, &shift.number) ||
                !bigint_add(&y0.number, &shift.number, &candidate.number) ||
                !consider(&candidate.number))
                return -1;
        }
    }
    if (!found)
        return 0;
    if (!bigint_array_create(result, 2))
        return -1;
    if (!bigint_array_set(result, high, &bestX.number) ||
        !bigint_array_set(result, low, &bestY.number) || !bigint_set(covered, &bestAmount.number))
    {
        bigint_array_free(result);
        return -1;
    }
    return 1;
}

// Closest change without rebuilding the entire DP for every smaller amount.
// Used when the lower bound on the coin count is zero.
int solve_near_single_pass(const BigInt *amount, const BigIntArray *denom, const BigIntArray *stock,
                           std::size_t max_coins, BigInt *covered, BigIntArray *result)
{
    std::size_t requested = 0;
    if (!amount || !denom || !result || !covered || !to_size(amount, kMaxAmount, &requested) ||
        requested == 0)
        return 0;
    std::vector<std::size_t> values;
    if (!read_values(denom, requested, &values))
        return 0;
    if (stock && (stock->len != denom->len || !stock->items))
        return 0;
    std::vector<std::size_t> limits;
    if (stock && !read_values(stock, requested, &limits))
        return 0;
    std::vector<std::size_t> best(requested + 1, kInf);
    best[0] = 0;
    std::vector<std::size_t> previous(requested + 1, 0), index(requested + 1, values.size());
    struct Node
    {
        std::shared_ptr<const Node> prior;
        std::size_t index, count;
    };
    using Plan = std::shared_ptr<const Node>;
    std::vector<Plan> plans;
    if (!stock)
    {
        for (std::size_t sum = 1; sum <= requested; ++sum)
            for (std::size_t i = 0; i < values.size(); ++i)
            {
                auto value = values[i];
                if (value == 0 || value > sum || best[sum - value] == kInf)
                    continue;
                if (best[sum - value] + 1 < best[sum])
                {
                    best[sum] = best[sum - value] + 1;
                    previous[sum] = sum - value;
                    index[sum] = i;
                }
            }
    }
    else
    {
        plans.resize(requested + 1);
        for (std::size_t i = 0; i < values.size(); ++i)
        {
            std::size_t value = values[i];
            if (value == 0 || value > requested)
                continue;
            std::size_t copies = std::min(limits[i], requested / value);
            for (std::size_t chunk = 1; copies;)
            {
                std::size_t take = std::min(chunk, copies);
                copies -= take;
                std::size_t cost = take * value;
                for (std::size_t sum = requested; sum >= cost; --sum)
                {
                    if (best[sum - cost] != kInf && best[sum - cost] + take < best[sum])
                    {
                        best[sum] = best[sum - cost] + take;
                        plans[sum] = std::make_shared<Node>(Node{plans[sum - cost], i, take});
                    }
                    if (sum == cost)
                        break;
                }
                if (chunk > requested / 2)
                    chunk = requested;
                else
                    chunk *= 2;
            }
        }
    }
    for (std::size_t sum = requested; sum > 0; --sum)
    {
        if (best[sum] == kInf || best[sum] > max_coins)
            continue;
        std::vector<std::size_t> counts(values.size(), 0);
        if (stock)
        {
            for (auto path = plans[sum]; path; path = path->prior)
                counts[path->index] += path->count;
        }
        else
        {
            for (std::size_t s = sum; s > 0; s = previous[s])
            {
                if (index[s] >= values.size() || previous[s] >= s)
                    return 0;
                ++counts[index[s]];
            }
        }
        BigInt candidate{nullptr};
        std::string value = std::to_string(sum);
        if (!bigint_init(&candidate, value.c_str()))
            return 0;
        if (!set_result(counts, result))
        {
            bigint_free(&candidate);
            return 0;
        }
        bigint_free(covered);
        *covered = candidate;
        return 1;
    }
    return 0;
}

// Exact closest change for a single denomination, independently of amount
// size. Unlike the small-DP path, this does not need O(amount) allocations.
int solve_near_single_big(const BigInt *amount, const BigIntArray *denom, const BigIntArray *stock,
                          std::size_t min_coins, std::size_t max_coins, BigInt *covered,
                          BigIntArray *result)
{
    if (!amount || !denom || !denom->items || denom->len != 1 || !denom->items[0].digits ||
        bigint_is_zero(&denom->items[0]) || !covered || !result ||
        (stock && (!stock->items || stock->len != 1)))
        return 0;

    BigInt count{nullptr}, remainder{nullptr}, min_value{nullptr};
    BigInt upper{nullptr}, paid{nullptr};
    bool ok = bigint_divmod(amount, &denom->items[0], &count, &remainder);
    if (ok && stock && bigint_compare(&count, &stock->items[0]) > 0)
        ok = bigint_set(&count, &stock->items[0]);
    if (ok && max_coins != std::numeric_limits<std::size_t>::max())
    {
        ok = bigint_init(&upper, std::to_string(max_coins).c_str());
        if (ok && bigint_compare(&count, &upper) > 0)
            ok = bigint_set(&count, &upper);
    }
    if (ok)
        ok = bigint_init(&min_value, std::to_string(min_coins).c_str()) &&
             !bigint_is_zero(&count) && bigint_compare(&count, &min_value) >= 0 &&
             bigint_multiply(&count, &denom->items[0], &paid);
    if (ok)
    {
        ok = bigint_array_create(result, 1);
        if (ok)
        {
            ok = bigint_array_set(result, 0, &count) && bigint_set(covered, &paid);
            if (!ok)
                bigint_array_free(result);
        }
    }
    bigint_free(&count);
    bigint_free(&remainder);
    bigint_free(&min_value);
    bigint_free(&upper);
    bigint_free(&paid);
    return ok ? 1 : 0;
}

template <typename Solver>
int solve_near(const BigInt *amount, BigInt *covered, BigIntArray *result, Solver solver)
{
    std::size_t requested = 0;
    if (!amount || !covered || !to_size(amount, kMaxAmount, &requested))
        return 0;
    for (std::size_t value = requested; value > 0; --value)
    {
        BigInt candidate{nullptr};
        std::string text = std::to_string(value);
        if (!bigint_init(&candidate, text.c_str()))
            return 0;
        if (solver(&candidate, result))
        {
            bigint_free(covered);
            *covered = candidate;
            return 1;
        }
        bigint_free(&candidate);
    }
    return 0;
}
// A nearest result can be normalized even when the requested amount is not
// divisible by the common unit: integer division gives the largest possible
// scaled target, and the covered amount is multiplied back on success.
int solve_near_common_unit(const BigInt *amount, const BigIntArray *denom, const BigIntArray *stock,
                           std::size_t lo, std::size_t hi, BigInt *covered, BigIntArray *result)
{
    ScaledChange scaled;
    if (!scale_common_unit(amount, denom, &scaled))
        return -1;
    // The positive-minimum unlimited solver can now handle oversized
    // normalized amounts via the residue graph. Other routes still use DP.
    // For the new large route, invoke the certifier directly so unsupported
    // inputs remain distinguishable from a proven impossible request.
    std::size_t normalizedAmount = 0;
    if (!to_size(&scaled.amount, kMaxAmount, &normalizedAmount))
    {
        if (stock || !lo || hi != std::numeric_limits<std::size_t>::max())
            return -1;
        ManagedBig normalizedCovered;
        int rc = scaled.denominations.len == 2
                     ? solve_nearest_large_two_unlimited(&scaled.amount, &scaled.denominations, lo,
                                                         &normalizedCovered.number, result)
                     : ::solve_near_minimum_residue(&scaled.amount, &scaled.denominations, lo,
                                                    &normalizedCovered.number, result, true);
        if (rc == 1 && !bigint_multiply(&normalizedCovered.number, &scaled.factor, covered))
        {
            bigint_array_free(result);
            return -1;
        }
        return rc;
    }
    BigInt scaledCovered{nullptr};
    int ok =
        lo == 0 ? solve_near_single_pass(&scaled.amount, &scaled.denominations, stock, hi,
                                         &scaledCovered, result)
        : !stock
            ? calcular_cambio_cercano_con_rango(&scaled.amount, &scaled.denominations, lo, hi,
                                                &scaledCovered, result)
            : solve_near(&scaled.amount, &scaledCovered, result,
                         [&](const BigInt *candidate, BigIntArray *out)
                         { return solve(candidate, &scaled.denominations, stock, lo, hi, out); });
    if (ok && !bigint_multiply(&scaledCovered, &scaled.factor, covered))
    {
        bigint_array_free(result);
        ok = 0;
    }
    bigint_free(&scaledCovered);
    return ok;
}
} // namespace

int calcular_cambio_optimo(const BigInt *m, const BigIntArray *d, BigIntArray *s)
{
    return solve(m, d, nullptr, 0, std::numeric_limits<std::size_t>::max(), s);
}
int calcular_cambio_optimo_stock(const BigInt *m, const BigIntArray *d, const BigIntArray *st,
                                 BigIntArray *s)
{
    return solve(m, d, st, 0, std::numeric_limits<std::size_t>::max(), s);
}
int calcular_cambio_optimo_con_rango(const BigInt *m, const BigIntArray *d, std::size_t lo,
                                     std::size_t hi, BigIntArray *s)
{
    return solve(m, d, nullptr, lo, hi, s);
}
int calcular_cambio_optimo_con_limite(const BigInt *m, const BigIntArray *d, std::size_t hi,
                                      BigIntArray *s)
{
    return solve(m, d, nullptr, 0, hi, s);
}
int calcular_cambio_optimo_stock_con_rango(const BigInt *m, const BigIntArray *d,
                                           const BigIntArray *st, std::size_t lo, std::size_t hi,
                                           BigIntArray *s)
{
    return solve(m, d, st, lo, hi, s);
}
int calcular_cambio_optimo_stock_con_limite(const BigInt *m, const BigIntArray *d,
                                            const BigIntArray *st, std::size_t hi, BigIntArray *s)
{
    return solve(m, d, st, 0, hi, s);
}

// Exact O(n) closest-change solver for a maximum of ONE coin, even when
// the requested amount is an arbitrary-precision BigInt beyond the DP bound.
int solve_near_any_one_coin(const BigInt *amount, const BigIntArray *denom,
                            const BigIntArray *stock, BigInt *covered, BigIntArray *result)
{
    if (!amount || !amount->digits || !denom || !denom->items || !denom->len || !covered ||
        !result || (stock && (!stock->items || stock->len != denom->len)))
        return 0;
    std::size_t best = denom->len;
    for (std::size_t i = 0; i < denom->len; ++i)
    {
        if (!denom->items[i].digits || bigint_is_zero(&denom->items[i]) ||
            (stock && (!stock->items[i].digits || bigint_is_zero(&stock->items[i]))) ||
            bigint_compare(&denom->items[i], amount) > 0)
            continue;
        if (best == denom->len || bigint_compare(&denom->items[i], &denom->items[best]) > 0)
            best = i;
    }
    if (best == denom->len || !bigint_array_create(result, denom->len))
        return 0;
    BigInt zero{nullptr}, one{nullptr};
    bool ok = bigint_init(&zero, "0") && bigint_init(&one, "1");
    for (std::size_t i = 0; i < denom->len && ok; ++i)
        ok = bigint_array_set(result, i, i == best ? &one : &zero);
    if (ok)
        ok = bigint_set(covered, &denom->items[best]);
    bigint_free(&zero);
    bigint_free(&one);
    if (!ok)
        bigint_array_free(result);
    return ok ? 1 : 0;
}

// Exhaustive O(n^2) nearest-change solver with at most two pieces.
// Exact for arbitrary-size amounts, even with stock and a two-piece minimum.
// Equal covered amounts prefer a single piece over a pair.
int solve_near_any_two_coins(const BigInt *amount, const BigIntArray *denom,
                             const BigIntArray *stock, std::size_t minimum, BigInt *covered,
                             BigIntArray *result)
{
    if (!amount || !amount->digits || !denom || !denom->items || !denom->len || denom->len > 256 ||
        !covered || !result || minimum > 2 ||
        (stock && (!stock->items || stock->len != denom->len)))
        return 0;
    ManagedBig zero("0"), one("1"), two("2"), best("0");
    std::size_t first = denom->len, second = denom->len;

    const auto available = [&](std::size_t i, const BigInt *need) -> bool
    {
        return denom->items[i].digits && !bigint_is_zero(&denom->items[i]) &&
               (!stock || (stock->items[i].digits && bigint_compare(&stock->items[i], need) >= 0));
    };
    if (minimum <= 1)
        for (std::size_t i = 0; i < denom->len; ++i)
            if (available(i, &one.number) && bigint_compare(&denom->items[i], amount) <= 0 &&
                bigint_compare(&denom->items[i], &best.number) > 0)
            {
                if (!bigint_set(&best.number, &denom->items[i]))
                    return 0;
                first = i;
                second = denom->len;
            }

    for (std::size_t i = 0; i < denom->len; ++i)
    {
        if (!available(i, &one.number))
            continue;
        for (std::size_t j = i; j < denom->len; ++j)
        {
            if (!available(j, i == j ? &two.number : &one.number))
                continue;
            ManagedBig sum;
            if (!bigint_add(&denom->items[i], &denom->items[j], &sum.number))
                return 0;
            if (bigint_compare(&sum.number, amount) <= 0 &&
                bigint_compare(&sum.number, &best.number) > 0)
            {
                if (!bigint_set(&best.number, &sum.number))
                    return 0;
                first = i;
                second = j;
            }
        }
    }
    if (first == denom->len || !bigint_array_create(result, denom->len))
        return 0;
    bool ok = true;
    for (std::size_t i = 0; i < denom->len && ok; ++i)
    {
        const BigInt *quantity = first == i && second == i   ? &two.number
                                 : first == i || second == i ? &one.number
                                                             : &zero.number;
        ok = bigint_array_set(result, i, quantity);
    }
    if (ok)
        ok = bigint_set(covered, &best.number);
    if (!ok)
        bigint_array_free(result);
    return ok ? 1 : 0;
}

// Maximum-piece DP for nearest change with a positive lower bound and
// unlimited stock. Keeping only the maximum piece count per sum is exact:
// a sum satisfies the lower bound iff its maximum attainable count does.
// Maximum pieces establish feasibility; optimize the tie at the same sum.
// Keep the original feasible witness if the exact range exceeds our budget.
static void refine_nearest_minimum(std::size_t covered, const std::vector<std::size_t> &values,
                                   const std::vector<std::size_t> *stock, std::size_t minimum,
                                   std::vector<std::size_t> *counts)
{
    constexpr std::size_t budget = 1'000'000;
    const auto upper = std::accumulate(counts->begin(), counts->end(), std::size_t(0));
    if (upper <= minimum || (stock && values.size() > budget / (covered + 1)))
        return;
    std::vector<std::size_t> plan;
    bool ok = stock ? solve_limited(covered, values, *stock, 0, upper - 1, &plan)
                    : solve_unlimited(covered, values, 0, upper - 1, &plan);
    if (ok && std::accumulate(plan.begin(), plan.end(), std::size_t(0)) >= minimum)
    {
        counts->swap(plan);
        return;
    }
    if (upper <= 301 && covered <= 20000 && upper <= budget / (covered + 1) &&
        values.size() <= 32 && (!stock || upper * (covered + 1) <= budget / 8) &&
        solve_constrained(covered, values, stock, minimum, upper - 1, &plan))
        counts->swap(plan);
}

static int solve_near_minimum_small(const BigInt *amount, const BigIntArray *denom,
                                    std::size_t min_coins, BigInt *covered, BigIntArray *result)
{
    std::size_t requested = 0;
    if (!amount || !denom || !covered || !result || !to_size(amount, kMaxAmount, &requested))
        return -1;
    if (requested == 0)
        return 0;
    std::vector<std::size_t> values;
    if (!read_values(denom, requested, &values))
        return -1;
    std::vector<std::size_t> maximum(requested + 1, kInf), previous(requested + 1, 0),
        coin(requested + 1, values.size());
    maximum[0] = 0;
    for (std::size_t sum = 1; sum <= requested; ++sum)
    {
        for (std::size_t i = 0; i < values.size(); ++i)
        {
            const std::size_t value = values[i];
            if (!value || value > sum || maximum[sum - value] == kInf)
                continue;
            const std::size_t candidate = maximum[sum - value] + 1;
            if (maximum[sum] == kInf || candidate > maximum[sum])
            {
                maximum[sum] = candidate;
                previous[sum] = sum - value;
                coin[sum] = i;
            }
        }
    }
    std::size_t best = requested;
    while (best > 0 && (maximum[best] == kInf || maximum[best] < min_coins))
        --best;
    if (best == 0)
        return 0;
    std::vector<std::size_t> counts(values.size(), 0);
    for (std::size_t sum = best; sum > 0; sum = previous[sum])
    {
        if (coin[sum] >= values.size() || previous[sum] >= sum)
            return 0;
        ++counts[coin[sum]];
    }
    refine_nearest_minimum(best, values, nullptr, min_coins, &counts);
    if (!set_result(counts, result))
        return 0;
    BigInt bestBig{nullptr};
    const std::string bestText = std::to_string(best);
    if (!bigint_init(&bestBig, bestText.c_str()) || !bigint_set(covered, &bestBig))
    {
        bigint_free(&bestBig);
        bigint_array_free(result);
        return 0;
    }
    bigint_free(&bestBig);
    return 1;
}

// For smallest denomination m, S - m*pieces is the sum of d-m.
// Lexicographically shortest paths (penalty, representative sum) over
// residues mod m certify maximum pieces whenever the representative fits.
// A feasible multiple of m is within m-1 units; no amount-sized DP is used.
static int solve_near_minimum_residue(const BigInt *amount, const BigIntArray *denom,
                                      std::size_t minimum, BigInt *covered, BigIntArray *result,
                                      bool nearest)
{
    constexpr std::size_t modLimit = 1024, typeLimit = 256, valueLimit = 50000;
    constexpr std::size_t cap = modLimit * valueLimit + modLimit;
    if (!amount || !amount->digits || !denom || !denom->items || denom->len < 3 ||
        denom->len > typeLimit || !minimum || !covered || !result)
        return -1;
    std::vector<std::size_t> values(denom->len), counts(denom->len, 0);
    std::size_t m = valueLimit + 1, mi = 0;
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        if (!to_size(&denom->items[i], valueLimit, &values[i]) || !values[i])
            return -1;
        if (values[i] < m)
        {
            m = values[i];
            mi = i;
        }
    }
    if (m > modLimit)
        return -1;
    ManagedBig divisor(std::to_string(m)), bound(std::to_string(minimum));
    ManagedBig minCost, surplus, q, r;
    if (!bigint_multiply(&divisor.number, &bound.number, &minCost.number))
        return -1;
    if (bigint_compare(amount, &minCost.number) < 0)
        return 0;
    if (!bigint_subtract(amount, &minCost.number, &surplus.number) ||
        !bigint_divmod(amount, &divisor.number, &q.number, &r.number))
        return -1;
    std::size_t rem = 0, available = 0, room = 0;
    if (!to_size(&r.number, m - 1, &rem))
        return -1;
    if (!to_size(amount, cap, &available))
        available = cap;
    if (!to_size(&surplus.number, cap, &room))
        room = cap;
    std::vector<std::size_t> penalty(m, kInf), base(m, kInf), parent(m, kInf), coin(m, kInf);
    std::vector<unsigned char> done(m, 0);
    penalty[0] = base[0] = 0;
    for (std::size_t iteration = 0; iteration < m; ++iteration)
    {
        std::size_t u = kInf;
        for (std::size_t i = 0; i < m; ++i)
            if (!done[i] && penalty[i] != kInf &&
                (u == kInf || penalty[i] < penalty[u] ||
                 (penalty[i] == penalty[u] && base[i] < base[u])))
                u = i;
        if (u == kInf)
            break;
        done[u] = 1;
        for (std::size_t i = 0; i < values.size(); ++i)
        {
            const auto d = values[i], v = (u + d) % m;
            if (d == m || done[v])
                continue;
            const auto np = penalty[u] + d - m, nb = base[u] + d;
            if (np < penalty[v] || (np == penalty[v] && nb < base[v]))
            {
                penalty[v] = np;
                base[v] = nb;
                parent[v] = u;
                coin[v] = i;
            }
        }
    }
    for (std::size_t delta = 0; delta < (nearest ? m : 1); ++delta)
    {
        const auto target = (rem + m - delta) % m;
        if (penalty[target] == kInf || penalty[target] + delta > room)
            continue;
        // A non-fitting representative does not prove infeasibility.
        if (base[target] + delta > available)
            return -1;
        for (std::size_t v = target, steps = 0; v != 0; v = parent[v])
        {
            if (++steps >= m || coin[v] >= values.size() || parent[v] >= m)
                return -1;
            ++counts[coin[v]];
        }
        ManagedBig gap(std::to_string(delta)), rep(std::to_string(base[target]));
        ManagedBig candidate, extra, padding, rest;
        if (!bigint_subtract(amount, &gap.number, &candidate.number) ||
            !bigint_subtract(&candidate.number, &rep.number, &extra.number) ||
            !bigint_divmod(&extra.number, &divisor.number, &padding.number, &rest.number) ||
            !bigint_is_zero(&rest.number) || !set_result(counts, result))
            return -1;
        if (!bigint_array_set(result, mi, &padding.number) ||
            !bigint_set(covered, &candidate.number))
        {
            bigint_array_free(result);
            return -1;
        }
        return 1;
    }
    return nearest ? -1 : 0;
}

int calcular_cambio_cercano_con_rango(const BigInt *m, const BigIntArray *d, std::size_t lo,
                                      std::size_t hi, BigInt *covered, BigIntArray *s)
{
    if (lo <= 1 && hi == 1)
        return solve_near_any_one_coin(m, d, nullptr, covered, s);
    if (d && d->len == 1)
        return solve_near_single_big(m, d, nullptr, lo, hi, covered, s);
    if (hi == 2 && lo <= 2 && d && d->len <= 256)
        return solve_near_any_two_coins(m, d, nullptr, lo, covered, s);
    std::size_t shortAmount = 0;
    if (hi == std::numeric_limits<std::size_t>::max() && lo > 0 &&
        to_size(m, kMaxAmount, &shortAmount))
    {
        int small = solve_near_minimum_small(m, d, lo, covered, s);
        return small >= 0 ? small : 0;
    }
    if (hi == std::numeric_limits<std::size_t>::max() && !to_size(m, kMaxAmount, &shortAmount))
    {
        int exact = solve_nearest_large_two_unlimited(m, d, lo, covered, s);
        if (exact >= 0)
            return exact;
    }
    if (lo > 0 && hi == std::numeric_limits<std::size_t>::max() && d && d->len >= 3)
    {
        int residue = solve_near_minimum_residue(m, d, lo, covered, s, true);
        if (residue >= 0)
            return residue;
    }
    std::size_t smallAmount = 0;
    if (m && !to_size(m, kMaxAmount, &smallAmount))
    {
        int scaled = solve_near_common_unit(m, d, nullptr, lo, hi, covered, s);
        if (scaled >= 0)
            return scaled;
    }
    if (lo == 0)
        return solve_near_single_pass(m, d, nullptr, hi, covered, s);
    return solve_near(m, covered, s, [=](const BigInt *candidate, BigIntArray *out)
                      { return solve(candidate, d, nullptr, lo, hi, out); });
}
// Bounded-stock counterpart of solve_near_minimum_small. Binary-group each
// available denomination and keep immutable predecessor nodes so that the
// maximum piece count per sum can be reconstructed without an amount×count
// matrix. A hard node cap bounds worst-case memory use.
static int solve_near_minimum_small_stock(const BigInt *amount, const BigIntArray *denom,
                                          const BigIntArray *stock, std::size_t min_coins,
                                          BigInt *covered, BigIntArray *result)
{
    constexpr std::size_t maxNodes = 2'000'000;
    std::size_t requested = 0;
    if (!amount || !denom || !stock || !covered || !result ||
        !to_size(amount, kMaxAmount, &requested))
        return -1;
    if (requested == 0)
        return 0;
    if (!denom->len || !stock->items || stock->len != denom->len)
        return -1;
    std::vector<std::size_t> values, limits;
    if (!read_values(denom, requested, &values) || !read_values(stock, requested, &limits))
        return -1;
    struct Node
    {
        std::size_t previous, index, quantity;
    };
    std::vector<std::size_t> maximum(requested + 1, kInf), plan(requested + 1, kInf);
    std::vector<Node> nodes;
    maximum[0] = 0;
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        const std::size_t value = values[i];
        if (!value || value > requested)
            continue;
        std::size_t copies = std::min(limits[i], requested / value);
        std::size_t chunk = 1;
        while (copies > 0)
        {
            const std::size_t take = std::min(chunk, copies);
            copies -= take;
            const std::size_t cost = take * value;
            for (std::size_t sum = requested; sum >= cost; --sum)
            {
                const std::size_t previous = sum - cost;
                if (maximum[previous] != kInf)
                {
                    const std::size_t candidate = maximum[previous] + take;
                    if (maximum[sum] == kInf || candidate > maximum[sum])
                    {
                        if (nodes.size() >= maxNodes)
                            return 0;
                        nodes.push_back(Node{plan[previous], i, take});
                        plan[sum] = nodes.size() - 1;
                        maximum[sum] = candidate;
                    }
                }
                if (sum == cost)
                    break;
            }
            if (chunk > SIZE_MAX / 2)
                chunk = copies;
            else
                chunk *= 2;
        }
    }
    std::size_t best = requested;
    while (best > 0 && (maximum[best] == kInf || maximum[best] < min_coins))
        --best;
    if (best == 0)
        return 0;
    std::vector<std::size_t> counts(values.size(), 0);
    for (std::size_t node = plan[best]; node != kInf;)
    {
        if (node >= nodes.size() || nodes[node].index >= counts.size() ||
            counts[nodes[node].index] > SIZE_MAX - nodes[node].quantity)
            return 0;
        counts[nodes[node].index] += nodes[node].quantity;
        node = nodes[node].previous;
    }
    refine_nearest_minimum(best, values, &limits, min_coins, &counts);
    if (!set_result(counts, result))
        return 0;
    BigInt bestBig{nullptr};
    const std::string bestText = std::to_string(best);
    if (!bigint_init(&bestBig, bestText.c_str()) || !bigint_set(covered, &bestBig))
    {
        bigint_free(&bestBig);
        bigint_array_free(result);
        return 0;
    }
    bigint_free(&bestBig);
    return 1;
}

int calcular_cambio_cercano_stock_con_rango(const BigInt *m, const BigIntArray *d,
                                            const BigIntArray *st, std::size_t lo, std::size_t hi,
                                            BigInt *covered, BigIntArray *s)
{
    if (lo <= 1 && hi == 1)
        return solve_near_any_one_coin(m, d, st, covered, s);
    if (d && d->len == 1)
        return solve_near_single_big(m, d, st, lo, hi, covered, s);
    if (hi == 2 && lo <= 2 && d && d->len <= 256)
        return solve_near_any_two_coins(m, d, st, lo, covered, s);
    std::size_t smallStockAmount = 0;
    if (hi == std::numeric_limits<std::size_t>::max() && lo > 0 &&
        to_size(m, kMaxAmount, &smallStockAmount))
    {
        int bounded = solve_near_minimum_small_stock(m, d, st, lo, covered, s);
        return bounded >= 0 ? bounded : 0;
    }
    std::size_t small = 0;
    if (!to_size(m, kMaxAmount, &small))
    {
        int sparse = solve_large_sparse(m, d, st, lo, hi, s, covered);
        if (sparse >= 0)
            return sparse;
        if (lo == 0 && hi == std::numeric_limits<std::size_t>::max())
        {
            int exact = solve_nearest_large_two_stock(m, d, st, covered, s);
            if (exact >= 0)
                return exact;
        }
    }
    if (m && !to_size(m, kMaxAmount, &smallStockAmount))
    {
        int scaled = solve_near_common_unit(m, d, st, lo, hi, covered, s);
        if (scaled >= 0)
            return scaled;
    }
    if (lo == 0)
        return solve_near_single_pass(m, d, st, hi, covered, s);
    return solve_near(m, covered, s, [=](const BigInt *candidate, BigIntArray *out)
                      { return solve(candidate, d, st, lo, hi, out); });
}
