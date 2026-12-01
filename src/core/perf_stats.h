// NARZA Visual Engine - frame-time statistics (portable)
#pragma once
#include <algorithm>
#include <cstddef>
#include <vector>

namespace narza {

struct FrameSnapshot {
    double avgMs = 0, maxMs = 0, avgFps = 0, onePercentLowFps = 0;
    size_t samples = 0;
};

class FrameStats {
public:
    explicit FrameStats(size_t capacity = 1200) : buf_(capacity, 0.0) {}
    void Push(double ms) {
        if (!(ms > 0.0) || ms > 5000.0) return;  // ignore stalls > 5 s (loading / alt-tab)
        buf_[head_] = ms;
        head_ = (head_ + 1) % buf_.size();
        if (count_ < buf_.size()) ++count_;
    }
    size_t Count() const { return count_; }
    // Last up-to-`maxN` samples in chronological order (for plotting).
    std::vector<float> Recent(size_t maxN) const {
        size_t n = (std::min)(maxN, count_);
        std::vector<float> out(n);
        for (size_t i = 0; i < n; ++i) out[i] = static_cast<float>(buf_[(head_ + buf_.size() - n + i) % buf_.size()]);
        return out;
    }
    FrameSnapshot Snapshot() const {
        FrameSnapshot s;
        if (count_ == 0) return s;
        std::vector<double> v;
        v.reserve(count_);
        double sum = 0;
        for (size_t i = 0; i < count_; ++i) {
            double x = buf_[(head_ + buf_.size() - count_ + i) % buf_.size()];
            v.push_back(x);
            sum += x;
            s.maxMs = (std::max)(s.maxMs, x);
        }
        s.samples = count_;
        s.avgMs = sum / count_;
        s.avgFps = 1000.0 / s.avgMs;
        // 1% low = average fps of the slowest 1% of frames (at least 1 frame)
        size_t k = std::max<size_t>(1, count_ / 100);
        std::nth_element(v.begin(), v.begin() + (v.size() - k), v.end());
        double worst = 0;
        for (size_t i = v.size() - k; i < v.size(); ++i) worst += v[i];
        s.onePercentLowFps = 1000.0 / (worst / k);
        return s;
    }

private:
    std::vector<double> buf_;
    size_t head_ = 0, count_ = 0;
};

}  // namespace narza
