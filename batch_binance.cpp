#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>
#include <chrono>
#include <cstdlib>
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

bool parse_line_fast(const string& line, double& price, double& qty, long long& timestamp) {
    if (line.empty() || !isdigit(line[0])) return false;

    const char* s = line.c_str();
    char* end = nullptr;

    strtoull(s, &end, 10);
    if (*end != ',') return false;
    s = end + 1;

    price = strtod(s, &end);
    if (*end != ',') return false;
    s = end + 1;

    qty = strtod(s, &end);
    if (*end != ',') return false;
    s = end + 1;

    strtoull(s, &end, 10);
    if (*end != ',') return false;
    s = end + 1;

    strtoull(s, &end, 10);
    if (*end != ',') return false;
    s = end + 1;

    timestamp = strtoll(s, &end, 10);

    return true;
}

void process_batch(
    vector<string>& batch,
    long long& count,
    double& total_value,
    long long& last_timestamp,
    vector<long long>& latency
) {
    auto start = Clock::now();

    long long local_count = 0;

    for (const auto& line : batch) {
        double price = 0.0;
        double qty = 0.0;
        long long timestamp = 0;

        if (!parse_line_fast(line, price, qty, timestamp)) continue;

        total_value += price * qty;
        last_timestamp = timestamp;
        count++;
        local_count++;
    }

    auto end = Clock::now();

    if (local_count > 0) {
        long long batch_ns = diff_ns(start, end);
        long long avg_record_ns = batch_ns / local_count;

        for (long long i = 0; i < local_count; i++) {
            latency.push_back(avg_record_ns);
        }
    }
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        cerr << "Usage: ./batch_binance data/real_trades.csv [batch_size]\n";
        return 1;
    }

    int batch_size = 1024;
    if (argc >= 3) {
        batch_size = atoi(argv[2]);
        if (batch_size <= 0) batch_size = 1024;
    }

    ifstream file(argv[1]);
    if (!file.is_open()) {
        cerr << "cannot open file\n";
        return 1;
    }

    vector<string> batch;
    batch.reserve(batch_size);

    vector<long long> latency;
    latency.reserve(200000);

    string line;
    long long count = 0;
    double total_value = 0.0;
    long long last_timestamp = 0;

    auto total_start = Clock::now();

    while (getline(file, line)) {
        batch.push_back(line);

        if ((int)batch.size() >= batch_size) {
            process_batch(batch, count, total_value, last_timestamp, latency);
            batch.clear();
        }
    }

    if (!batch.empty()) {
        process_batch(batch, count, total_value, last_timestamp, latency);
    }

    auto total_end = Clock::now();

    double total_ms = chrono::duration_cast<chrono::microseconds>(total_end - total_start).count() / 1000.0;
    double throughput = count / (total_ms / 1000.0);

    cout << "Binance aggTrades batch result\n";
    cout << "batch size: " << batch_size << "\n";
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
