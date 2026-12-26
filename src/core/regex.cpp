#include "core/regex_pattern.hpp"
#include <algorithm>
#include <chrono>
#include <climits>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#endif
extern "C" {
#include <libregexp.h>
}

using Clock=std::chrono::steady_clock;
namespace {
constexpr size_t heap_limit=16*1024*1024;
struct alignas(std::max_align_t) Allocation { size_t bytes; };

uintptr_t stack_floor()
{
#ifdef _WIN32
    ULONG_PTR low,high;
    GetCurrentThreadStackLimits(&low,&high);
    return low;
#elif defined(__APPLE__)
    auto thread=pthread_self();
    return reinterpret_cast<uintptr_t>(pthread_get_stackaddr_np(thread))-pthread_get_stacksize_np(thread);
#else
    pthread_attr_t attr;
    void *base=nullptr;
    size_t size;
    if (pthread_getattr_np(pthread_self(),&attr)) return UINTPTR_MAX;
    int rc=pthread_attr_getstack(&attr,&base,&size);
    pthread_attr_destroy(&attr);
    return rc ? UINTPTR_MAX : reinterpret_cast<uintptr_t>(base);
#endif
}
}

struct termole_regex {
    Clock::time_point deadline=Clock::now()+std::chrono::milliseconds(250);
    size_t used=0;
    uintptr_t low=stack_floor();
    bool references=false, restart=false, exhausted=false;
    uint8_t *code=nullptr,*anchored=nullptr,*prefix=nullptr;
    std::vector<uint8_t *> slots;

    ~termole_regex() {
        for (auto p:{code,anchored,prefix}) lre_realloc(this,p,0);
    }

    void compile(uint8_t *&dest,const std::string &source,int flags) {
        int length;
        char message[256];
        dest=lre_compile(&length,message,sizeof message,source.c_str(),source.size(),flags,this);
        if (Clock::now()>=deadline) throw REGEX_TIMEOUT;
        if (!dest) throw exhausted ? REGEX_LIMIT : REGEX_INVALID;
        size_t count=lre_get_alloc_count(dest);
        if (count>slots.size()) slots.resize(count);
    }
};

extern "C" void *lre_realloc(void *opaque,void *ptr,size_t size)
{
    auto &re=*static_cast<termole_regex *>(opaque);
    auto old=ptr ? static_cast<Allocation *>(ptr)-1 : nullptr;
    size_t kept=re.used-(old ? old->bytes : 0);
    if (!size) {
        std::free(old);
        re.used=kept;
        return nullptr;
    }
    if (size>heap_limit-sizeof(Allocation) || kept>heap_limit-sizeof(Allocation)-size) {
        re.exhausted=true;
        return nullptr;
    }
    auto block=static_cast<Allocation *>(std::realloc(old,sizeof(Allocation)+size));
    if (!block) {
        re.exhausted=true;
        return nullptr;
    }
    block->bytes=sizeof(Allocation)+size;
    re.used=kept+block->bytes;
    return block+1;
}
extern "C" int termole_re_ere_refs(void *opaque)
{
    return static_cast<termole_regex *>(opaque)->references;
}
extern "C" int lre_check_timeout(void *opaque)
{
    return Clock::now()>=static_cast<termole_regex *>(opaque)->deadline;
}
extern "C" int lre_check_stack_overflow(void *opaque,size_t size)
{
    auto &re=*static_cast<termole_regex *>(opaque);
    // Instrumented locals can live on ASan's fake stack.
#if defined(__GNUC__) || defined(__clang__)
    auto here=reinterpret_cast<uintptr_t>(__builtin_frame_address(0));
#else
    auto here=reinterpret_cast<uintptr_t>(&size);
#endif
    if (here<=re.low || size>=here-re.low || here-re.low-size<65536) re.exhausted=true;
    return re.exhausted;
}

regex_status regex_open(const char *pattern,termole_regex **result)
{
    if (!result) return REGEX_INVALID;
    *result=nullptr;
    if (!pattern) return REGEX_INVALID;
    if (std::strlen(pattern)>8192) return REGEX_LIMIT;
    try {
        auto re=std::make_unique<termole_regex>();
        auto p=termole::regex::prepare(pattern);
        re->references=p.references;
        re->restart=!p.extended;
        int flags=LRE_FLAG_UNICODE|(p.extended ? 0 : LRE_FLAG_DOTALL);
        re->compile(re->code,p.bytes,flags);
        if (lre_get_capture_count(re->code)<2) return REGEX_MISSING_CAPTURE;
        if (p.longest) {
            flags|=LRE_FLAG_STICKY;
            re->compile(re->anchored,"(?:"+p.bytes+")$",flags);
            if (p.end_anchor)
                re->compile(re->prefix,"(?:"+termole::regex::prepare(pattern,true).bytes+")$",flags);
        }
        *result=re.release();
        return REGEX_OK;
    } catch (regex_status status) { return status; }
      catch (...) { return REGEX_LIMIT; }
}

void regex_close(termole_regex *re) { delete re; }

regex_status regex_next(termole_regex *re,const uint16_t *line,size_t length,size_t *cursor,regex_capture *match)
{
    if (!re || !cursor || !match || (!line && length)) return REGEX_INVALID;
    if (length>INT_MAX/2) return REGEX_LIMIT;
    const auto base=reinterpret_cast<const uint8_t *>(line);
    auto offset=[base](const uint8_t *p) { return size_t(p-base)/2; };
    while (*cursor<length) {
        size_t origin=re->restart ? *cursor : 0;
        auto run=[&](const uint8_t *code,size_t start,size_t limit) {
            if (lre_check_timeout(re)) return REGEX_TIMEOUT;
            int rc=lre_exec(re->slots.data(),code,base+2*origin,int(start-origin),int(limit-origin),1,re);
            if (rc==LRE_RET_TIMEOUT || lre_check_timeout(re)) return REGEX_TIMEOUT;
            if (rc<0) return re->exhausted ? REGEX_LIMIT : REGEX_ERROR;
            return rc ? REGEX_OK : REGEX_END;
        };
        auto status=run(re->code,*cursor,length);
        if (status!=REGEX_OK) return status;
        uint8_t *best[4];
        std::copy_n(re->slots.data(),4,best);
        size_t start=offset(best[0]),end=offset(best[1]);
        // Probe longer matches at the same start. An artificial boundary must
        // never satisfy a real end anchor or split a UTF-16 surrogate pair.
        if (re->anchored) {
            for (size_t limit=length;limit>end;--limit) {
                if (limit<length && (line[limit]&0xfc00)==0xdc00) continue;
                auto code=limit<length && re->prefix ? re->prefix : re->anchored;
                status=run(code,start,limit);
                if (status==REGEX_END) continue;
                if (status!=REGEX_OK) return status;
                std::copy_n(re->slots.data(),4,best);
                end=limit;
                break;
            }
        }
        *cursor=end;
        if (start==end) {
            if (end==length) return REGEX_END;
            ++*cursor;
            if (*cursor<length && (line[*cursor]&0xfc00)==0xdc00) ++*cursor;
        }
        if (!best[2] || !best[3]) continue;
        size_t left=offset(best[2]),right=offset(best[3]);
        if (left>=start && left<right && right<=end) {
            *match={left,right};
            return REGEX_OK;
        }
    }
    return REGEX_END;
}
