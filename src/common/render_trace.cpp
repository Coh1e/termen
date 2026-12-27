#include "common/render_trace.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cinttypes>
#ifndef _WIN32
#include <unistd.h>
#endif

namespace {
// Reserve once per span. Write only at normal exit, outside timed frames.
constexpr unsigned capacity = 131072;
struct Record {
    const void *session;
    const char *stage;
    uint64_t revision, start, end, amount;
    std::atomic<bool> ready;
};
Record records[capacity]{};
std::atomic<uint64_t> count{};
thread_local const void *current;
thread_local uint64_t serial;

void flush()
{
    const char *prefix = std::getenv("TERMOLE_RENDER_TRACE_PREFIX");
    if (!prefix || !*prefix) return;
#ifdef _WIN32
    auto pid = GetCurrentProcessId();
#else
    auto pid = getpid();
#endif
    char path[4096];
    int length = std::snprintf(path,sizeof path,"%s-%lu.csv",prefix,(unsigned long)pid);
    if (length<0 || (size_t)length>=sizeof path) return;
    auto *file = std::fopen(path,"wx");
    if (!file) return;
    const auto total = count.load();
    std::fputs("session,revision,stage,start_100ns,end_100ns,amount\n",file);
    const void *sessions[256]{};
    uint64_t written=0;
    for (unsigned i=0;i<capacity && i<total;++i) {
        auto& r=records[i];
        if (!r.ready.load(std::memory_order_acquire)) continue;
        unsigned id=0;
        if (r.session) {
            while (id<256 && sessions[id] && sessions[id]!=r.session) ++id;
            if (id==256) continue;
            sessions[id++]=r.session;
        }
        std::fprintf(file,"%u,%" PRIu64 ",%s,%" PRIu64 ",%" PRIu64 ",%" PRIu64 "\n",
                     id,r.revision,r.stage,r.start,r.end,r.amount);
        ++written;
    }
    std::fprintf(file,"0,0,dropped,0,0,%" PRIu64 "\n",total-written);
    std::fclose(file);
}
}

void render_trace_bind(const void *session,uint64_t revision)
{
    current=session;
    serial=revision;
}

void render_trace_span(const char *stage,uint64_t start,uint64_t end,uint64_t amount)
{
    static const int registered=std::atexit(flush);
    if (registered) return;
    const auto index=count.fetch_add(1,std::memory_order_relaxed);
    if (index>=capacity) return;
    auto& r=records[index];
    r.session=current;
    r.revision=serial;
    r.stage=stage;
    r.start=start;
    r.end=end;
    r.amount=amount;
    r.ready.store(true,std::memory_order_release);
}
