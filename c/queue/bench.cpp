// g++ -std=c++20 -O3 -march=native -DNDEBUG bench.cpp -o bench
// ./bench [N] [rounds] [all|int|short|long] [all|bulk|steady|burst] [all|std|grow|reserved]
#include "queue.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <queue>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace std;
using Timer = chrono::steady_clock;
using Samples = array<vector<double>, 3>;
constexpr array names{"std", "grow", "reserved"};
struct Batch { size_t add, remove; };
struct Plan {
    string_view name;
    size_t depth, peak;
    vector<Batch> batches;
};

Plan make_plan(string_view name, size_t n) {
    if (name == "bulk") return {name, 0, n, {}};
    if (name == "steady") {
        size_t d = min<size_t>(4096, n);
        return {name, d, d, {}};
    }
    Plan p{name, 0, 8, {{8, 5}}}; // force growth with a nonzero head
    mt19937 rng(42);
    size_t live = 3;
    for (size_t left = n - 8; left;) {
        size_t add = min<size_t>(left, 16 + rng() % 4081);
        left -= add;
        live += add;
        p.peak = max(p.peak, live);
        size_t keep = left ? min<size_t>(live, rng() % 1025) : 0;
        p.batches.push_back({add, live - keep});
        live = keep;
    }
    return p;
}

uint64_t token(int x) { return static_cast<uint32_t>(x); }
uint64_t token(const string& s) {
    return (s.size() << 16) + (unsigned(s.front()) << 8) + unsigned(s.back());
}

struct Result { double first, second; uint64_t sum; };

// The untimed warm-up checks every value. Measured runs use the same trace
// with a lightweight checksum. Both paths consume front() before pop().
template<bool Check, class Q, class T>
Result measure(Q& q, const vector<T>& a, size_t n, const Plan& p) {
    size_t in = 0, out = 0;
    uint64_t sum = 0;
    auto push = [&] { q.push(a[in++]); };
    auto pop = [&] {
        if constexpr (Check) {
            if (q.empty() || q.front() != a[out])
                throw runtime_error("FIFO mismatch at " + to_string(out));
        }
        sum += token(q.front());
        q.pop();
        ++out;
    };
    for (size_t i = 0; i < p.depth; ++i) push();
    auto begin = Timer::now(), split = begin;
    if (p.name == "bulk") {
        for (size_t i = 0; i < n; ++i) push();
        split = Timer::now();
        for (size_t i = 0; i < n; ++i) pop();
    } else if (p.name == "steady") {
        for (size_t i = 0; i < n; ++i) { pop(); push(); }
    } else {
        for (auto [add, remove] : p.batches) {
            for (size_t i = 0; i < add; ++i) push();
            for (size_t i = 0; i < remove; ++i) pop();
        }
    }
    auto end = Timer::now();
    for (size_t i = 0; i < p.depth; ++i) pop();
    if (!q.empty() || out != n + p.depth || in != out)
        throw runtime_error("Incorrect final state");
    auto ns = [](auto d) { return chrono::duration<double, nano>(d).count(); };
    if (p.name == "bulk") return {ns(split-begin)/n, ns(end-split)/n, sum};
    return {ns(end-begin)/(2.0*n), 0, sum};
}

template<bool Check, class T>
Result trial(int id, const vector<T>& a, size_t n, const Plan& p) {
    if (id == 0) {
        queue<T> q;
        return measure<Check>(q, a, n, p);
    }
    Queue<T> q(id == 2 ? p.peak : 0);
    return measure<Check>(q, a, n, p);
}

void report(string_view label, Samples& samples) {
    double baseline = 0;
    for (int id = 0; id < 3; ++id) {
        auto& s = samples[id];
        if (s.empty()) continue;
        sort(s.begin(), s.end());
        double med = (s[(s.size()-1)/2] + s[s.size()/2]) / 2;
        if (!id) baseline = med;
        cout << left << setw(12) << label << setw(11) << names[id] << right
             << setw(11) << med << setw(11) << s.front() << setw(11) << s.back();
        if (baseline && med) cout << setw(10) << baseline/med << "x";
        cout << '\n';
    }
}

template<class T>
void run(const vector<T>& a, size_t n, size_t rounds, string_view type,
         string_view workload, string_view impl) {
    vector<int> ids;
    for (int i = 0; i < 3; ++i)
        if (impl == "all" || impl == names[i]) ids.push_back(i);
    for (auto mode : {"bulk", "steady", "burst"}) {
        if (workload != "all" && workload != mode) continue;
        auto p = make_plan(mode, n);
        cout << "\n" << type << " / " << mode << "  peak items=" << p.peak << endl;
        uint64_t expected = 0;
        for (size_t i = 0; i < n+p.depth; ++i) expected += token(a[i]);
        for (int id : ids)
            if (trial<true>(id,a,n,p).sum != expected) throw runtime_error("Warm-up failed");
        Samples first, second;
        for (size_t r = 0; r < rounds; ++r) {
            for (int id : ids) {
                auto result = trial<false>(id,a,n,p);
                if (result.sum != expected) throw runtime_error("Checksum mismatch");
                first[id].push_back(result.first);
                second[id].push_back(result.second);
            }
            rotate(ids.begin(), ids.begin()+1, ids.end());
        }
        cout << "operation   queue           median        min        max   std/time\n";
        report(p.name == "bulk" ? "push" : mode, first);
        if (p.name == "bulk") report("front+pop", second);
        cout << flush;
    }
}

size_t number(string_view s, size_t low, size_t high) {
    size_t x{};
    auto [end, ec] = from_chars(s.data(), s.data()+s.size(), x);
    if (ec != errc{} || end != s.data()+s.size() || x < low || x > high)
        throw invalid_argument("Invalid number");
    return x;
}
int main(int argc, char** argv) try {
    size_t n = argc > 1 ? number(argv[1], 16, 1000000000) : 250000;
    size_t rounds = argc > 2 ? number(argv[2], 1, 10000) : 9;
    string_view type = argc > 3 ? argv[3] : "all";
    string_view mode = argc > 4 ? argv[4] : "all";
    string_view impl = argc > 5 ? argv[5] : "all";
    if (argc > 6 || (type!="all" && type!="int" && type!="short" && type!="long")
        || (mode!="all" && mode!="bulk" && mode!="steady" && mode!="burst")
        || (impl!="all" && impl!="std" && impl!="grow" && impl!="reserved"))
        throw invalid_argument("Unknown option");
    cout << fixed << setprecision(3) << "N=" << n << " rounds=" << rounds
         << "  ns/op (lower is faster), std/time > 1 favors custom\n";
    size_t len = n + ((mode=="all" || mode=="steady") ? min<size_t>(4096,n) : 0);
    if (type=="all" || type=="int") {
        mt19937 rng(42);
        vector<int> a(len);
        for (int& x : a) x = static_cast<int>(rng());
        run(a,n,rounds,"int",mode,impl);
    }
    for (string_view kind : {"short","long"}) {
        if (type!="all" && type!=kind) continue;
        mt19937 rng(42);
        vector<string> a(len);
        for (auto& s : a) {
            s.resize(kind=="short" ? 12 : 64 + rng()%193);
            for (char& c : s) c = char('a' + rng()%26);
        }
        run(a,n,rounds,kind,mode,impl);
    }
} catch (const exception& e) {
    cerr << e.what() << "\nUsage: ./bench [N>=16] [rounds] [all|int|short|long] "
            "[all|bulk|steady|burst] [all|std|grow|reserved]\n";
    return 1;
}

