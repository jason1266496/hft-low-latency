#include <liburing.h>
#include <iostream>
#include <vector>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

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

bool parse_record(const char*& s, double& price, double& qty, long long& timestamp) {
    char* end = nullptr;

    while (*s == '\n' || *s == '\r') s++;
    if (*s == '\0') return false;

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

    while (*end != '\n' && *end != '\0') end++;
    if (*end == '\n') end++;

    s = end;
    return true;
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        cerr << "Usage: ./io_uring_binance data/real_trades.csv\n";
        return 1;
    }

    const char* path = argv[1];

    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        cerr << "cannot open file\n";
        return 1;
    }

    struct stat st;
    if (fstat(fd, &st) < 0) {
        cerr << "cannot stat file\n";
        close(fd);
        return 1;
    }

    size_t file_size = st.st_size;
    char* buffer = new char[file_size + 1];
    memset(buffer, 0, file_size + 1);

    io_uring ring;
    if (io_uring_queue_init(8, &ring, 0) < 0) {
        cerr << "io_uring init failed\n";
        delete[] buffer;
        close(fd);
        return 1;
    }

    vector<long long> latency;
    latency.reserve(200000);

    long long count = 0;
    double total_value = 0.0;
    long long last_timestamp = 0;

    auto total_start = Clock::now();

    io_uring_sqe* sqe = io_uring_get_sqe(&ring);
    io_uring_prep_read(sqe, fd, buffer, file_size, 0);

    int submit_ret = io_uring_submit(&ring);
    if (submit_ret < 0) {
        cerr << "io_uring submit failed\n";
        io_uring_queue_exit(&ring);
        delete[] buffer;
        close(fd);
        return 1;
    }

    io_uring_cqe* cqe;
    int wait_ret = io_uring_wait_cqe(&ring, &cqe);
    if (wait_ret < 0 || cqe->res < 0) {
        cerr << "io_uring read failed\n";
        io_uring_queue_exit(&ring);
        delete[] buffer;
        close(fd);
        return 1;
    }

    buffer[file_size] = '\0';
    io_uring_cqe_seen(&ring, cqe);

    const char* p = buffer;

    while (*p != '\0') {
        double price = 0.0;
        double qty = 0.0;
        long long timestamp = 0;

        auto start = Clock::now();

        bool ok = parse_record(p, price, qty, timestamp);
        if (!ok) break;

        total_value += price * qty;
        last_timestamp = timestamp;
        count++;

        auto end = Clock::now();
        latency.push_back(diff_ns(start, end));
    }

    auto total_end = Clock::now();

    double total_ms = chrono::duration_cast<chrono::microseconds>(total_end - total_start).count() / 1000.0;
    double throughput = count / (total_ms / 1000.0);

    cout << "Binance aggTrades io_uring result\n";
    cout << "records: " << count << "\n";
    cout << "file size bytes: " << file_size << "\n";
    cout << "total time ms: " << total_ms << "\n";
    cout << "throughput records/sec: " << throughput << "\n";
    cout << "p50 latency ns: " << percentile(latency, 50) << "\n";
    cout << "p95 latency ns: " << percentile(latency, 95) << "\n";
    cout << "p99 latency ns: " << percentile(latency, 99) << "\n";
    cout << "total value: " << total_value << "\n";
    cout << "last timestamp: " << last_timestamp << "\n";

    io_uring_queue_exit(&ring);
    delete[] buffer;
    close(fd);

    return 0;
}
