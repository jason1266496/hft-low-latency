#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>
#include <chrono>
#include <cctype>

using namespace std;
using Clock = chrono::high_resolution_clock;

long long diff_ns(Clock::time_point start, Clock::time_point end) {
    return chrono::duration_cast<chrono::nanoseconds>(end - start).count();
}

double percentile(vector<long long>& v, double p) {
    if (v.empty()) return 0;
    sort(v.begin(), v.end());
    size_t index = static_cast<size_t>((p / 100.0) * (v.size() - 1));
    return v[index];
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        cerr << "Usage: ./baseline_binance data/real_trades.csv\n";
        return 1;
    }

    ifstream file(argv[1]);
    if (!file.is_open()) {
        cerr << "cannot open file\n";
        return 1;
    }

    string line;
    vector<long long> latency;
    latency.reserve(200000);

    long long count = 0;
    double total_value = 0.0;
    long long last_timestamp = 0;

    auto total_start = Clock::now();

    while (getline(file, line)) {
        if (line.empty()) continue;
        if (!isdigit(line[0])) continue;

        auto start = Clock::now();

        size_t p1 = line.find(',');
        size_t p2 = line.find(',', p1 + 1);
        size_t p3 = line.find(',', p2 + 1);
        size_t p4 = line.find(',', p3 + 1);
        size_t p5 = line.find(',', p4 + 1);
        size_t p6 = line.find(',', p5 + 1);

        double price = stod(line.substr(p1 + 1, p2 - p1 - 1));
        double qty = stod(line.substr(p2 + 1, p3 - p2 - 1));
        long long timestamp = stoll(line.substr(p5 + 1, p6 - p5 - 1));

        total_value += price * qty;
        last_timestamp = timestamp;
        count++;

        auto end = Clock::now();
        latency.push_back(diff_ns(start, end));
    }

    auto total_end = Clock::now();

    double total_ms = chrono::duration_cast<chrono::microseconds>(total_end - total_start).count() / 1000.0;
    double throughput = count / (total_ms / 1000.0);

    cout << "Binance aggTrades baseline result\n";
    cout << "records: " << count << "\n";
    cout << "total time ms: " << total_ms << "\n";
    cout << "throughput records/sec: " << throughput << "\n";
    cout << "p50 latency ns: " << percentile(latency, 50) << "\n";
    cout << "p95 latency ns: " << percentile(latency, 95) << "\n";
    cout << "p99 latency ns: " << percentile(latency, 99) << "\n";
    cout << "total value: " << total_value << "\n";
    cout << "last timestamp: " << last_timestamp << "\n";

    return 0;
}
