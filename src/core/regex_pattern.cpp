#include "core/regex_pattern.hpp"
#include "core/unicode.h"
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <vector>

namespace termole::regex {
namespace {
using View=std::string_view;
bool digit(char c) { return c>='0' && c<='9'; }
bool contains(View list,char c) { return list.find(c)!=View::npos; }
bool continuation(char c) { return (c&0xc0)==0x80; }

View named_class(View name)
{
    static constexpr struct { View name,items; } table[]={
        {"alnum",R"(\p{Alphabetic}\p{Nd})"},{"alpha",R"(\p{Alphabetic})"},
        {"blank",R"(\t\p{Zs})"},{"cntrl",R"(\p{Cc})"},{"digit","0-9"},
        {"graph",R"(\p{L}\p{M}\p{N}\p{P}\p{S})"},{"lower",R"(\p{Lowercase})"},
        {"print",R"(\p{L}\p{M}\p{N}\p{P}\p{S}\p{Zs})"},{"punct",R"(\p{P}\p{S})"},
        {"space",R"(\p{White_Space})"},{"upper",R"(\p{Uppercase})"},{"xdigit","0-9a-fA-F"}
    };
    for (auto item:table) if (item.name==name) return item.items;
    throw REGEX_UNKNOWN_CLASS;
}

size_t bracket_item(View raw,size_t i,bool after_dash,std::string &out)
{
    char kind=raw[i+1];
    const char closing[]={kind,']'};
    size_t end=raw.find(View(closing,2),i+2);
    if (end==View::npos) throw REGEX_INVALID;
    if (kind!='.' && (after_dash || (end+3<raw.size() && raw[end+2]=='-' && raw[end+3]!=']')))
        throw REGEX_INVALID;
    auto value=raw.substr(i+2,end-i-2);
    if (kind==':') out+=named_class(value);
    else {
        const char *bytes=value.data();
        size_t left=value.size();
        termole_utf8_decoder decoder{};
        uint32_t cp;
        if (!termole_utf8_next(&decoder,&bytes,&left,&cp) || decoder.malformed || left)
            throw REGEX_INVALID;
        char escape[16];
        std::snprintf(escape,sizeof escape,"\\u{%x}",unsigned(cp));
        out+=escape;
    }
    return end+1;
}

size_t brace_end(View text,size_t start)
{
    size_t pos=text.find('}',start);
    if (pos==View::npos) throw REGEX_INVALID;
    return pos+1;
}

// Empty iterations of a nullable group affect which capture survives a tie.
std::string nullable_interval(View interval)
{
    auto comma=interval.find(',');
    auto number=[](View s) {
        unsigned n;
        auto end=s.data()+s.size();
        auto result=std::from_chars(s.data(),end,n);
        if (result.ec!=std::errc() || result.ptr!=end || n>32767) throw REGEX_INVALID;
        return n;
    };
    if (comma!=View::npos) {
        auto min=number(interval.substr(1,comma-1));
        auto upper=interval.substr(comma+1,interval.size()-comma-2);
        if (upper.empty()) {
            if (min>1) return "+";
        } else {
            auto max=number(upper);
            if (max>min+1) return "{"+std::to_string(max)+"}";
            if (max==min+1 && min>1) return "{1,"+std::to_string(max)+"}";
        }
    }
    return std::string(interval);
}

struct Group {
    size_t start,number;
    unsigned outer;
    size_t leading_run=View::npos;
    bool first=true,anchored=false,nullable=true,empty_branch=false;
};

void escape_atom(View text,size_t &i,unsigned available,std::string &out)
{
    char esc=text[i++];
    if (digit(esc)) {
        if (esc=='0') out+="\\x30";
        else {
            if (!(available&(1u<<(esc-'0')))) throw REGEX_INVALID;
            bool separate=i<text.size() && digit(text[i]);
            if (separate) out+="(?:";
            out+='\\';
            out+=esc;
            if (separate) out+=')';
        }
        return;
    }
    size_t begin=i-2;
    if (i<text.size() && text[i]=='{' && contains("upP",esc)) i=brace_end(text,i);
    else if (contains("xuc",esc)) i=std::min(text.size(),i+(esc=='u'?4:esc=='x'?2:1));
    out+=text.substr(begin,i-begin);
}

std::string resolve_ties(View text,bool references)
{
    std::string out;
    std::vector<Group> groups;
    unsigned available=0;
    size_t captures=0;
    for (size_t i=0;i<text.size();) {
        char ch=text[i++];
        if (ch=='$' || text.substr(i-1,4)=="(?!)") {
            if (!groups.empty()) {
                groups.back().anchored=true;
                groups.back().nullable=false;
            }
            if (ch=='$') out+=ch;
            else { out+="(?!)"; i+=3; }
            continue;
        }
        if (ch=='(') {
            groups.push_back({out.size(),++captures,available});
            out+=ch;
            continue;
        }
        if ((ch==')' || ch=='|') && !groups.empty()) {
            auto &g=groups.back();
            size_t first=g.start+1;
            if (g.first && !g.anchored && out.size()>first+1 && out[first]=='|')
                std::rotate(out.begin()+first,out.begin()+first+1,out.end());
            if (first<out.size()) g.first=false;
            if (ch=='|') {
                g.empty_branch|=g.nullable;
                g.nullable=true;
            }
        }
        if (ch=='|') {
            available=groups.empty()?0:groups.back().outer;
            out+=ch;
            continue;
        }
        size_t atom=out.size();
        bool nullable=false;
        if (ch==')') {
            if (groups.empty()) throw REGEX_INVALID;
            auto g=groups.back();
            groups.pop_back();
            // Collapse a nested repeated character run only when no reference
            // can observe how it was partitioned and it is not capture one.
            if (g.leading_run!=View::npos && i<text.size() && text[i]=='+' && !references && g.number!=1)
                out.erase(g.leading_run,1);
            atom=g.start;
            nullable=g.nullable || g.empty_branch;
            available=g.outer;
            for (size_t n=g.number;n<=captures && n<=9;n++) available|=1u<<n;
            out+=ch;
        } else if (ch=='[') {
            out+=ch;
            while (i<text.size()) {
                char c=text[i++];
                out+=c;
                if (c==']') break;
                if (c=='\\' && i<text.size()) {
                    if (digit(text[i])) out+='\\';
                    out+=text[i++];
                }
            }
        } else if (ch=='\\' && i<text.size()) escape_atom(text,i,available,out);
        else {
            out+=ch;
            while (i<text.size() && continuation(text[i])) out+=text[i++];
        }
        if (i==text.size()) break;
        size_t start=i;
        if (contains("*+?",text[i])) ++i;
        else if (text[i]=='{') i=brace_end(text,i);
        auto quant=text.substr(start,i-start);
        bool stacked=!quant.empty() && i<text.size() && text[i]=='?';
        if (!groups.empty()) {
            auto &g=groups.back();
            if (ch=='[' && atom==g.start+1 && text.substr(start,2)=="+|") g.leading_run=out.size();
            bool zero=quant=="*" || quant=="?";
            if (quant.starts_with('{')) {
                auto lower=quant.substr(1,quant.find_first_of(",}")-1);
                zero=!lower.empty() && lower.find_first_not_of('0')==View::npos;
            }
            if (!nullable && !stacked && !zero) g.nullable=false;
        }
        if (nullable && quant.starts_with('{')) out+=nullable_interval(quant);
        else out+=quant;
        if (stacked) {
            out.insert(atom,"(?:");
            out+=")?";
            ++i;
        }
    }
    return out;
}
} // namespace

Pattern prepare(std::string_view raw,bool prefix)
{
    Pattern p;
    auto &out=p.bytes;
    bool inside=false,dash=false,range=false,chained=false,brace=false;
    bool numeric=false,alternate=false,stacked=false,repeated_group=false;
    size_t set_start=0,repeats=0;
    for (size_t i=0;i<raw.size();++i) {
        char ch=raw[i],next=i+1<raw.size()?raw[i+1]:0;
        bool after_dash=dash;
        if (inside && range && ch=='-' && next && next!=']') chained=true;
        if (!continuation(ch)) range=after_dash;
        dash=inside && !after_dash && ch=='-' && i>set_start;
        if (ch=='\\' && next) {
            if (digit(next)) {
                numeric=true;
                if (!inside && next!='0') p.references=true;
            }
            if (next>32 && next<127 && !digit(next) && !(next>='a' && next<='z') &&
                !(next>='A' && next<='Z') && !contains("^$\\.*+?()[]{}|/",next)) {
                char escape[5];
                std::snprintf(escape,sizeof escape,"\\x%02x",unsigned(next));
                out+=escape;
            } else out+=raw.substr(i,2);
            if (!inside && (next=='b' || next=='B')) p.extended=true;
            ++i;
            continue;
        }
        if (inside) {
            if (ch=='[' && contains(":.=",next)) i=bracket_item(raw,i,after_dash,out);
            else {
                if (ch==']') inside=false;
                out+=ch;
            }
            continue;
        }
        if (ch=='[') {
            inside=true;
            out+=ch;
            if (next=='^') { out+='^'; ++i; }
            set_start=i+1;
            if (set_start<raw.size() && raw[set_start]==']' && raw.find(']',set_start+1)!=View::npos) {
                out+="\\]";
                ++i;
            }
            continue;
        }
        if (ch=='|') alternate=true;
        if (ch=='(' && next=='?') p.extended=true;
        bool interval=ch=='{' && (digit(next) || next==',');
        if (interval || contains("*+?",ch)) {
            ++repeats;
            if (i && raw[i-1]==')') repeated_group=true;
            if (i && ch=='?' && contains("*+?}",raw[i-1])) stacked=true;
        }
        if (ch=='$') {
            p.end_anchor=true;
            if (prefix) { out+="(?!)"; continue; }
        }
        if (ch==']' || (ch=='}' && !brace)) out+='\\';
        if (ch=='{' || ch=='}') brace=ch=='{';
        out+=ch;
        if (interval && next==',') out+='0';
    }
    if (p.extended) {
        p.references=false;
        return p;
    }
    if (chained) throw REGEX_INVALID;
    if (numeric || stacked || raw.find("(|")!=View::npos ||
        (repeated_group && (raw.find("){")!=View::npos || raw.find("]+|")!=View::npos)))
        out=resolve_ties(out,p.references);
    p.longest=alternate || stacked || (repeated_group && repeats>1);
    return p;
}
} // namespace termole::regex
