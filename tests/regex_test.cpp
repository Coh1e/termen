#include "core/regex_pattern.hpp"
#include <cstdio>
#include <memory>
#include <vector>
#include <thread>
#include <chrono>

namespace {
using Text=std::u16string_view;
using Engine=std::unique_ptr<termole_regex,decltype(&regex_close)>;
int failures;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); ++failures; } } while (0)

// Source line, expression, subject, first capture and whole-match cursor.
// The vectors are from Termole v0.2.9 src/regex.zig, with UTF-16 offsets.
struct Case { int line; const char *pattern; Text subject; int start,end,cursor; };
constexpr Case cases[]={
    {479,"(a|abc$)",u"abc",0,3,-1},
    {480,"(a|abc$)",u"abcd",0,1,-1},
    {481,"(a|abc$|ab)",u"abcd",0,2,-1},
    {482,"(a|a😀$|a😀b)",u"Xa😀b!",1,5,-1},
    {483,"(a|a[$]b|abc$)",u"a$b!",0,3,-1},
    {484,"(a|a\\$b|abc$)",u"a$b!",0,3,-1},
    {485,"(a|ab\\b|abc$)",u"abc",0,1,-1},
    {486,"(a|abc$)(?=.)",u"abcd",0,1,-1},
    {518,"((a)|b)\\2",u"b",-1,-1,-1},
    {519,"((a)|b)\\2",u"baa",1,2,3},
    {520,"((a)?b\\2|bb)",u"bb",0,2,2},
    {521,"((a)|b)*\\2",u"aba",1,2,3},
    {522,"(a)\\10",u"aa0",0,1,3},
    {523,"(a)\\0",u"a0",0,1,2},
    {524,"(a)\\12",u"aa2",0,1,3},
    {525,"(a)\\10+",u"aa00",0,1,4},
    {526,"(a)(b)(c)(d)(e)(f)(g)(h)(i)\\9",u"abcdefghii",0,1,10},
    {527,"(a)(b)(c)(d)(e)(f)(g)(h)(i)(j)\\10",u"abcdefghija0",0,1,12},
    {528,"([\\1]+)",u"\\11",0,3,3},
    {529,"([\\0]+)",u"00\\",0,3,3},
    {530,"((a*)\\2)",u"aaaa",0,4,4},
    {531,"((a)?b\\2|c)",u"bc",1,2,2},
    {532,"(a*)\\1a*",u"aaaaa",0,2,5},
    {533,"(a)(b)\\2\\1",u"abba",0,1,4},
    {534,"(a)\\\\1",u"a\\1",0,1,3},
    {535,"(a|ab)\\1",u"abab",0,2,4},
    {536,"(a)(b|\\1)",u"aa",0,1,2},
    {537,"((a*)b\\2)",u"b",0,1,1},
    {538,"(😀)\\1",u"😀😀",0,2,4},
    {539,"((a)|b)\\2(?=$)",u"b",0,1,1},
    {540,"(a)(b)(c)(d)(e)(f)(g)(h)(i)(j)\\10(?:)",u"abcdefghijj",0,1,11},
    {557,"([[.a.]-[.c.]]+)",u"abca",0,4,4},
    {558,"([一-龥]+)",u"汉字",0,2,2},
    {559,"([[=é=]]+)",u"é",0,1,1},
    {560,"([a-b-]+)",u"a-b",0,3,3},
    {561,"([--0]+)",u"-./0",0,4,4},
    {562,"([a-bc-d]+)",u"abcd",0,4,4},
    {563,"([[=a=]-]+)",u"-a",0,2,2},
    {564,"([a-b-c]+)(?:)",u"a-c",0,3,3},
    {565,"([[=a=][:digit:]]+)",u"a1a",0,3,3},
    {566,"([[.].][.-.][.^.][.[.]]+)",u"]-^[",0,4,4},
    {567,"([[.😀.][=中=]]+)",u"😀中",0,3,3},
    {568,"([^ [.x.]]+)",u"abc",0,3,3},
    {569,"([-[:digit:]]+)",u"-1",0,2,2},
    {616,"(id\\:[[:digit:]]{2}])",u"id:42]",0,6,6},
    {617,"(x]y})",u"x]y}",0,4,4},
    {618,"(\\p{L}{1,3}})",u"中文}",0,3,3},
    {619,"(\\u{1F600}])",u"😀]",0,3,3},
    {620,"(a\\-b\\#c\\@d\\=e\\,f)",u"a-b#c@d=e,f",0,11,11},
    {621,"([\\!\\#\\:]+)",u"!#:",0,3,3},
    {622,"(x|x]y$|x])",u"x]y",0,3,3},
    {639,"(a|aa)(a?)",u"aa",0,1,2},
    {640,"(aa|a)(a?)",u"aa",0,2,2},
    {641,"(a|aa){1,2}",u"aaa",1,3,3},
    {642,"((a?)*){0,2}",u"a",-1,-1,1},
    {643,"((a?)*){1,2}",u"a",0,1,1},
    {644,"((a?)*){1,3}",u"aa",-1,-1,2},
    {645,"((a?)?){0,2}",u"a",-1,-1,1},
    {646,"((a?)?){0,2}",u"aa",1,2,2},
    {647,"((a?)?){2,3}",u"a",0,1,1},
    {648,"((a?)?){2,}",u"a",0,1,1},
    {649,"((a?)?){2}",u"a",-1,-1,1},
    {650,"((a*)+){0,2}",u"a",-1,-1,1},
    {651,"((a?)(a?)){0,2}",u"aa",-1,-1,2},
    {652,"((a?)b?){0,2}",u"ab",-1,-1,2},
    {653,"((a?|b)){0,2}",u"a",-1,-1,1},
    {654,"((a|)){0,2}",u"a",-1,-1,1},
    {655,"((a|b)?){0,2}",u"a",-1,-1,1},
    {656,"((a?){1,2}){0,2}",u"a",-1,-1,1},
    {657,"((a?){1,2}){2,3}",u"a",0,1,1},
    {658,"((a?)*)*",u"aa",0,2,2},
    {659,"((aa|a)*){0,2}",u"aaa",-1,-1,3},
    {660,"((a)?b){0,2}",u"ab",0,2,2},
    {661,"((a?)+){2,3}",u"a",0,1,1},
    {662,"((a?)*){2,}",u"a",0,1,1},
    {663,"((a?)*){2}",u"a",-1,-1,1},
    {664,"((a{0,1})){0,2}",u"a",-1,-1,1},
    {665,"((a{00,1})){0,2}",u"a",-1,-1,1},
    {666,"((a{0}b?)a?){0,2}",u"a",-1,-1,1},
    {667,"((a|b)?c){0,2}a",u"a",-1,-1,1},
    {668,"((a?)(b?)){0,2}",u"ab",-1,-1,2},
    {669,"((a?)(b?)){0,2}c",u"abc",-1,-1,3},
    {670,"((a?)(b?)){0,2}",u"aba",2,3,3},
    {671,"((a?|b)c?){0,2}",u"a",-1,-1,1},
    {672,"((a|b?)c?){0,2}",u"a",-1,-1,1},
    {673,"((a|b?)c){0,2}a",u"a",-1,-1,1},
    {674,"((a?|b)c){0,2}a",u"a",-1,-1,1},
    {675,"((a?|b)c?){2,}",u"a",0,1,1},
    {676,"((a?)*){0,2}a",u"a",-1,-1,1},
    {677,"((a?|b)){0,2}",u"aa",1,2,2},
    {678,"((a|b)?){0,2}",u"ab",1,2,2},
    {679,"((a?){0,2}){0,2}",u"aaa",2,3,3},
    {680,"((a?){0,2}){0,2}",u"aa",-1,-1,2},
    {681,"((a*)*){0,2}",u"a",-1,-1,1},
    {682,"((a?)*){2,4}",u"a",-1,-1,1},
    {683,"((a?)*){2,2}",u"a",-1,-1,1},
    {684,"(a?){0,2}",u"a",-1,-1,1},
    {685,"(a?){1,2}",u"a",0,1,1},
    {686,"(a?){1,3}",u"aa",-1,-1,2},
    {687,"(a?){2,3}",u"a",0,1,1},
    {688,"(a?){2,}",u"a",0,1,1},
    {689,"(a?){2}",u"a",-1,-1,1},
    {690,"(a*){0,2}",u"aa",-1,-1,2},
    {691,"(a?){0,3}",u"aaa",2,3,3},
    {692,"(ab?){0,2}",u"ab",0,2,2},
    {693,"(a?){0,2}(?:b?)",u"a",0,1,1},
    {694,"(a+?)(a*)",u"aa",0,2,2},
    {695,"(a*?)(a*)",u"aa",0,2,2},
    {696,"(a?""?)(a*)",u"aa",0,1,2},
    {697,"(a{2,3}?)(a*)",u"aaa",0,3,3},
    {698,"(a{2}?)(a*)",u"a",-1,-1,1},
    {699,"(|a|aa)a*",u"aa",0,1,2},
    {700,"(|b|a)a*",u"a",-1,-1,1},
    {701,"(b*|a)a?",u"a",-1,-1,1},
    {702,"(|a$)a?",u"a",-1,-1,1},
    {703,"(|a)a",u"a",-1,-1,1},
    {704,"(|a){2}",u"aa",1,2,2},
    {705,"((|a)b?)b?",u"ab",0,2,2},
    {706,"([[:alpha:]]+?)(a*)",u"aa",0,2,2},
    {707,"((ab)+?)(ab)*",u"abab",0,4,4},
    {708,"(😀+?)(😀*)",u"😀😀",0,4,4},
    {709,"(a+?)(?:a*)",u"aa",0,1,2},
    {710,"(|a)(?:a*)",u"a",-1,-1,1},
    {726,"(a*(ab)?)",u"aaab!",0,4,4},
    {727,"(a*)(ab)?",u"aaab!",0,2,4},
    {728,"(a?(ab)?)",u"ab!",0,2,2},
    {729,"(a{1,3}(ab){0,1})",u"aaab!",0,4,4},
    {730,"(a*(ab)?$|a+)",u"aaab!",0,3,3},
    {731,"(a*(ab$)?)",u"aaab!",0,3,3},
    {732,"(a*(ab$)?)",u"aaab",0,4,4},
    {733,"(a*(ab)*)",u"aaabab!",0,6,6},
    {734,"(a*(ab)+)",u"aaabab!",0,6,6},
    {735,"(ab{,})",u"abbb",0,4,4},
    {736,"(a*(ab)?)(x)?",u"aaabx!",0,4,5},
    {737,"(a+?)",u"aaab",0,3,3},
    {738,"(😀*)(😀b)?",u"😀😀b!",0,2,5},
    {739,"(a*(ab)?)(?=.)",u"aaab!",0,3,3},
    {788,"([[:alnum:]_-]+)",u"中文_id-23",0,8,8},
    {789,"([[:blank:][:cntrl:]]+)",u" \t\r",0,3,3},
    {790,"([[:graph:][:space:]]+)",u"a !",0,3,3},
    {791,"([[:lower:][:upper:][:punct:]]+)",u"Ab!",0,3,3},
    {792,"([[:print:]]+)",u"字 2",0,3,3},
    {793,"([[:xdigit:]]+)",u"f01D",0,4,4},
    {794,"([^[:digit:]]+)",u"hello",0,5,5},
    {795,"([]a]+)",u"a]",0,2,2},
    {796,"(\\[\\[:digit:\\]\\])",u"[[:digit:]]",0,11,11},
};

void scan(int line,const char *pattern,Text text,std::initializer_list<regex_capture> expected,
          int cursor=-1,bool check_end=true)
{
    termole_regex *re=nullptr;
    auto status=regex_open(pattern,&re);
    Engine owner(re,regex_close);
    if (status!=REGEX_OK) {
        std::fprintf(stderr,"source %d: %s compile status %d\n",line,pattern,status);
        ++failures;
        return;
    }
    std::vector<uint16_t> data(text.begin(),text.end());
    size_t pos=0;
    regex_capture hit{};
    for (auto want:expected) {
        status=regex_next(re,data.data(),data.size(),&pos,&hit);
        if (status!=REGEX_OK || hit.start!=want.start || hit.end!=want.end) {
            std::fprintf(stderr,"source %d: %s status %d got %zu..%zu expected %zu..%zu\n",
                         line,pattern,status,hit.start,hit.end,want.start,want.end);
            ++failures;
            return;
        }
    }
    if (check_end && regex_next(re,data.data(),data.size(),&pos,&hit)!=REGEX_END) {
        std::fprintf(stderr,"source %d: %s unexpected match or error\n",line,pattern);
        ++failures;
    }
    if (cursor>=0 && size_t(cursor)!=pos) {
        std::fprintf(stderr,"source %d: %s cursor %zu expected %d\n",line,pattern,pos,cursor);
        ++failures;
    }
}

void reject(const char *pattern,regex_status expected=REGEX_INVALID)
{
    termole_regex *re=nullptr;
    auto rc=regex_open(pattern,&re);
    if (rc!=expected || re) {
        std::fprintf(stderr,"invalid %s status %d expected %d\n",pattern,rc,expected);
        ++failures;
    }
    regex_close(re);
}
}

int main()
{
    for (auto &c:cases) {
        if (c.start<0) scan(c.line,c.pattern,c.subject,{},c.cursor);
        else scan(c.line,c.pattern,c.subject,{{size_t(c.start),size_t(c.end)}},c.cursor,false);
    }
    constexpr Text nested=u"id:aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaz\"";
    scan(497,"(id:([a-z]+|[0-9])+[a-z])",nested,{{0,nested.size()-1}},int(nested.size()-1),false);
    for (auto p:{"([a-z]+|[0-9])+","(([a-z]+|[0-9])+)\\2","((?:[a-z]+|[0-9])+)"})
        CHECK(termole::regex::prepare(p).bytes==p);
    for (auto p:{"(a\\1)","(\\2)(a)","(a)|(b)\\1","((a)|\\2)","(a)\\9",
                 "([a-b-c])","([[.a.]-[.b.]-c])","([[.ab.]])","([[=ab=]])","([[..]])",
                 "([[.a]])","([[=a=]-z])","([a-[:digit:]])","([[:digit:]-z])",
                 "(a{3,2})","([abc)","(\\p{NoSuchProperty})","(a{,x})","("}) reject(p);
    reject("([[:bad:]])",REGEX_UNKNOWN_CLASS);
    reject("abc",REGEX_MISSING_CAPTURE);
    reject(std::string(8193,'a').c_str(),REGEX_LIMIT);
    scan(582,"^:(a|a😀|a😀b$)",u":a😀:a😀b",{{1,4},{5,9}});
    scan(582,"^(a)(?=a)",u"aaa",{{0,1}});
    constexpr Text separators=u"a\u2028b!a\nb\u2029";
    scan(598,"(a|a.b|a.b.$)",separators,{{0,3},{4,8}});
    scan(598,"(a.b)(?=!)",separators,{});
    scan(750,"(a{,2}b)",u"aaabb",{{1,4},{4,5}});
    scan(750,"(\\{,2\\})",u"{,2}",{{0,4}});
    auto runs="([[:alpha:]]+[[:digit:]]{1,3})";
    CHECK(!termole::regex::prepare(runs).longest);
    scan(765,runs,u"a1b23c456",{{0,2},{2,5},{5,9}});
    scan(774,"([[:alpha:]]|[[:alpha:]]+[[:digit:]]+)",u"中a123😍Z",{{0,5},{7,8}});
    scan(807,"id:([0-9a-f]{3})|()",u"😍id:abc id:456",{{5,8},{12,15}});
    termole_regex *limited=nullptr;
    CHECK(regex_open("(a)",&limited)==REGEX_OK);
    std::this_thread::sleep_for(std::chrono::milliseconds(260));
    uint16_t subject[]={'a'};
    size_t pos=0;
    regex_capture hit{};
    CHECK(regex_next(limited,subject,1,&pos,&hit)==REGEX_TIMEOUT && pos==0);
    regex_close(limited);
    return failures!=0;
}
