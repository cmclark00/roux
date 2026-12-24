#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <string>
#include <unistd.h>

// Optional per-session timing of completed SDL submissions. The hot path
// touches neither the filesystem nor the clock when no report is requested.
class FrameReport {
    using Clock=std::chrono::steady_clock;
    const char* path=std::getenv("DIJON_FRAME_REPORT");
    std::array<unsigned,1001> bins{};
    Clock::time_point last{};
    unsigned frames=0, intervals=0;
    double totalMs=0, worstMs=0;

    unsigned percentile(unsigned percent) const {
        const auto rank=(static_cast<unsigned long long>(intervals)*percent+99)/100;
        unsigned long long count=0;
        for (unsigned i=0;i<bins.size();++i) {
            count+=bins[i];
            if (count>=rank) return i;
        }
        return bins.size()-1;
    }
public:
    void pause() { last={}; }
    void presented() {
        if (!path || !*path) return;
        const auto now=Clock::now();
        ++frames;
        if (last!=Clock::time_point{}) {
            const double ms=std::chrono::duration<double,std::milli>(now-last).count();
            const auto bucket=static_cast<unsigned>(std::min(1000.0,std::ceil(ms)));
            ++bins[bucket]; ++intervals; totalMs+=ms; worstMs=std::max(worstMs,ms);
        }
        last=now;
    }
    ~FrameReport() {
        if (!path || !*path || !intervals || totalMs<=0) return;
        std::string tmp=std::string(path)+".XXXXXX";
        const int fd=mkstemp(tmp.data());
        if (fd<0) { std::perror("dijon: frame report"); return; }
        FILE* out=fdopen(fd,"w");
        if (!out) { close(fd); unlink(tmp.c_str()); return; }
        int written=std::fprintf(out,
            "{\"frames\":%u,\"intervals\":%u,\"active_seconds\":%.6f,"
            "\"submissions_per_second\":%.3f,\"p95_ms\":%u,\"p99_ms\":%u,\"max_ms\":%.3f}\n",
            frames,intervals,totalMs/1000,1000*intervals/totalMs,percentile(95),percentile(99),worstMs);
        const int status=std::fclose(out);
        if (written<0 || status || std::rename(tmp.c_str(),path)) {
            std::perror("dijon: write frame report");
            unlink(tmp.c_str());
        }
    }
};
