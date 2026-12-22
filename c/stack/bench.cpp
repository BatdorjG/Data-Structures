// C++20. Place alongside stack.hpp.
// g++ -std=c++20 -O3 -march=native -DNDEBUG bench.cpp -o bench
// ./bench [N] [rounds] [all|int|short|long] [all|bulk|steady|boundary|burst]
#include <stdexcept>
#include <type_traits>
#include "stack.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <random>
#include <stack>
#include <string>
#include <string_view>
#include <vector>

using namespace std;
using Clock = chrono::steady_clock;
constexpr array names{"std/deque", "mine", "std/vector", "mine-reserved", "vector-reserved"};
using Samples = array<vector<double>, names.size()>;
struct Batch { size_t push, pop; };
struct Plan {
    string_view mode;
    size_t n, depth, peak;
    vector<Batch> batches;
};

Plan plan_for(string_view mode, size_t n) {
    Plan p{mode, n, 0, n, {}};
    if (mode == "steady" || mode == "boundary")
        p.depth = p.peak = min<size_t>(mode == "steady" ? 4095 : 4096, n);
    if (mode == "burst") {
        mt19937 rng(123);
        size_t live = 0;
        p.peak = 0;
        for (size_t left = n; left;) {
            size_t add = min<size_t>(left, 1 + rng() % 2048);
            left -= add;
            live += add;
            p.peak = max(p.peak, live);
            size_t keep = left ? rng() % (min<size_t>(live, 4096) + 1) : 0;
            p.batches.push_back({add, live - keep});
            live = keep;
        }
    }
    return p;
}

uint64_t token(int x) { return static_cast<uint32_t>(x); }
uint64_t token(const string& x) {
    return (x.size() << 16) + (unsigned(x.front()) << 8) + unsigned(x.back());
}

// Keep the repeated write to the same top slot observable in steady mode.
// GCC/Clang memory operand, no CPU fence. Other compilers get a fallback.
template<class T> inline void observe(const T& x) {
#if defined(__GNUC__) || defined(__clang__)
    asm volatile("" : : "m"(x) : "memory");
#else
    (void)x;
    atomic_signal_fence(memory_order_seq_cst);
#endif
}

struct Result { double first, second; uint64_t sum; };

// Checked warm-up maintains a separate LIFO model of input indices.
// Timed trials compile out the model and consume a checksum instead.
template<bool Check, class S, class T>
Result measure(S& s, const vector<T>& input, const Plan& p) {
    vector<size_t> model;
    if constexpr (Check) model.reserve(p.peak);
    size_t pos = 0;
    uint64_t sum = 0;
    auto push = [&] {
        s.push(input[pos]);
        if constexpr (Check) {
            model.push_back(pos);
            if (s.size() != model.size() || s.empty() || s.top() != input[pos])
                throw runtime_error("push failed at input " + to_string(pos));
        }
        ++pos;
    };
    auto pop = [&] {
        if constexpr (Check) {
            if (model.empty() || s.empty() || s.size() != model.size() ||
                s.top() != input[model.back()])
                throw runtime_error("LIFO mismatch after " + to_string(pos) + " pushes");
            model.pop_back();
        }
        sum += token(s.top());
        s.pop();
    };

    for (size_t i = 0; i < p.depth; ++i) push();
    const bool bulk = p.mode == "bulk", steady = p.depth != 0;
    auto start = Clock::now(), split = start;
    if (bulk) {
        for (size_t i = 0; i < p.n; ++i) push();
        observe(s.top());
        split = Clock::now();
        for (size_t i = 0; i < p.n; ++i) pop();
    } else if (steady) {
        for (size_t i = 0; i < p.n; ++i) {
            pop();
            push();
            observe(s.top());
        }
    } else {
        for (auto [add, remove] : p.batches) {
            for (size_t i = 0; i < add; ++i) push();
            observe(s.top());
            for (size_t i = 0; i < remove; ++i) pop();
        }
    }
    auto end = Clock::now();
    for (size_t i = 0; i < p.depth; ++i) pop();
    if (!s.empty() || s.size() || pos != p.n + p.depth || !model.empty())
        throw runtime_error("Wrong final state");
    auto ns = [](auto dt) { return chrono::duration<double, nano>(dt).count(); };
    if (bulk) return {ns(split-start)/p.n, ns(end-split)/p.n, sum};
    return {ns(end-start)/(2.0*p.n), 0, sum};
}

// Construction and explicit reservation happen before the timer starts.
// Growth during pushes and string copies from const lvalues are timed.
template<bool Check, class T>
Result trial(size_t id, const vector<T>& input, const Plan& p) {
    if (id == 0) {
        stack<T> s;
        return measure<Check>(s, input, p);
    }
    if (id == 1 || id == 3) {
        Stack<T> s(id == 3 ? p.peak : 0);
        return measure<Check>(s, input, p);
    }
    vector<T> v;
    if (id == 4) v.reserve(p.peak);
    stack<T, vector<T>> s(std::move(v));
    return measure<Check>(s, input, p);
}

void report(string_view op, Samples& samples) {
    double base = 0;
    for (size_t id = 0; id < names.size(); ++id) {
        auto& x = samples[id];
        sort(x.begin(), x.end());
        double med = (x[(x.size()-1)/2] + x[x.size()/2]) / 2;
        if (id == 0) base = med;
        cout << left << setw(11) << op << setw(17) << names[id] << right
             << setw(11) << med << setw(11) << x.front() << setw(11) << x.back();
        if (med) cout << setw(10) << base/med << "x";
        cout << '\n';
    }
}

template<class T>
void run(const vector<T>& input, size_t n, size_t rounds, string_view type, string_view mode) {
    for (auto name : {"bulk", "steady", "boundary", "burst"}) {
        if (mode != "all" && mode != name) continue;
        auto p = plan_for(name, n);
        cout << "\n" << type << " / " << name << "   peak depth=" << p.peak << endl;
        uint64_t expected = 0;
        for (size_t i = 0; i < n+p.depth; ++i) expected += token(input[i]);
        Samples first, second;
        for (size_t id = 0; id < names.size(); ++id) {
            if (trial<true>(id, input, p).sum != expected)
                throw runtime_error(string(names[id]) + " warm-up failed");
        }
        for (size_t r = 0; r < rounds; ++r) {
            for (size_t j = 0; j < names.size(); ++j) {
                size_t id = (r+j) % names.size();
                auto result = trial<false>(id, input, p);
                if (result.sum != expected)
                    throw runtime_error(string(names[id]) + " checksum failed");
                first[id].push_back(result.first);
                second[id].push_back(result.second);
            }
        }
        cout << "operation  stack                 median        min        max   speedup\n";
        report(p.mode == "bulk" ? "push" : name, first);
        if (p.mode == "bulk") report("top+pop", second);
    }
}

size_t number(string_view text, size_t limit) {
    size_t x{};
    auto [end, ec] = from_chars(text.data(), text.data()+text.size(), x);
    if (ec != errc{} || end != text.data()+text.size() || !x || x > limit)
        throw invalid_argument("Invalid N or rounds");
    return x;
}

int main(int argc, char** argv) try {
    size_t n = argc > 1 ? number(argv[1], 1000000000) : 250000;
    size_t rounds = argc > 2 ? number(argv[2], 10000) : 10;
    string_view type = argc > 3 ? argv[3] : "all";
    string_view mode = argc > 4 ? argv[4] : "all";
    if (argc > 5 || (type!="all" && type!="int" && type!="short" && type!="long")
        || (mode!="all" && mode!="bulk" && mode!="steady" && mode!="boundary" && mode!="burst"))
        throw invalid_argument("Unknown argument");
    cout << fixed << setprecision(3) << "N=" << n << " rounds=" << rounds
         << "   ns/op (lower wins)   speedup = std/deque median / row median\n";
    size_t len = n + ((mode=="all" || mode=="steady" || mode=="boundary") ? min<size_t>(4096,n) : 0);
    if (type=="all" || type=="int") {
        mt19937 rng(42);
        vector<int> a(len);
        for (int& x : a) x = static_cast<int>(rng());
        run(a,n,rounds,"int",mode);
    }
    for (string_view kind : {"short","long"}) {
        if (type!="all" && type!=kind) continue;
        mt19937 rng(42);
        vector<string> a(len);
        for (auto& s : a) {
            s.resize(kind=="short" ? 12 : 64 + rng()%193);
            for (char& c : s) c = char('a' + rng()%26);
        }
        run(a,n,rounds,kind,mode);
    }
} catch (const exception& e) {
    cerr << e.what() << "\nUsage: ./bench [N] [rounds] [all|int|short|long] "
            "[all|bulk|steady|boundary|burst]\n";
    return 1;
}

