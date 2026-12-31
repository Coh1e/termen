#include "gui/link_mode.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static void feed(termole_vt *vt, const char *s) {
    for (; *s; ++s) CHECK(termole_vt_feed(vt, s, 1) == TERMOLE_CORE_OK);
}

static void boundary(const char *letters) {
    termole_alphabet a;
    CHECK(termole_parse_alphabet(letters, &a));
    unsigned b = a.count;
    unsigned counts[] = {0, 1, b, b+1, b*b-1, b*b, b*b+1, 129};
    for (unsigned t = 0; t < sizeof(counts)/sizeof(*counts); ++t) {
        termole_vt *vt = NULL;
        unsigned count = counts[t];
        CHECK(termole_vt_create(32, 130, &vt) == TERMOLE_CORE_OK);
        for (unsigned i = 0; i < count; ++i) {
            char line[64];
            snprintf(line, sizeof(line), "https://example.org/%u\r\n", i);
            feed(vt, line);
        }
        termole_links *l = termole_links_capture(vt, -1, &a, true);
        termole_vt_free(vt);
        CHECK(termole_links_count(l) == count);
        for (unsigned i = 0; i < count; ++i) {
            const uint16_t *label = termole_links_suffix(l, i);
            CHECK(label && label[0] && (count > b || !label[1]));
            for (unsigned j = 0; j < count; ++j) {
                if (i == j) continue;
                const uint16_t *other = termole_links_suffix(l, j);
                unsigned k = 0;
                while (label[k] && label[k] == other[k]) ++k;
                CHECK(label[k]);
            }
        }
        termole_links_free(l);
    }
}

static void plain_links(void) {
    termole_alphabet a;
    CHECK(termole_parse_alphabet("SA",&a));
    termole_vt *vt;
    CHECK(termole_vt_create(11,6,&vt)==TERMOLE_CORE_OK);
    const char *schemes[]={"https://","http://","www.","mailto:","ftp://","file:","ssh:","git://",
                           "tel:","magnet:","ipfs://","ipns://","gemini://","gopher://","news:"};
    for (size_t i=0;i<sizeof schemes/sizeof *schemes;++i) {
        char uri[64];
        snprintf(uri,sizeof uri,"%sexample.org/part",schemes[i]);
        feed(vt,"\033c");
        feed(vt,uri);
        for (int copy=0;copy<=1;++copy) {
            termole_links *l=termole_links_capture(vt,-1,&a,copy);
            CHECK(termole_links_count(l)==(copy || i<2));
            if (l) {
                size_t first,last;
                CHECK(!strcmp(termole_links_target(l,0,&first,&last),uri));
                CHECK(first==0 && last==strlen(uri)-1 && last>=11);
                termole_links_free(l);
            }
        }
    }
    const char *pairs[][2]={
        {"https://a[abc]d","https://a[abc]d"}, {"https://a[abc","https://a"},
        {"https://a()b","https://a"}, {"https://a{abc}","https://a"},
        {"https://a'bc","https://a'bc"}, {"https://a'bc'","https://a'bc'"},
        {"https://a\"bc\"","https://a\"bc\""}, {"https://a\"bc","https://a"},
        {"https://a''","https://a"}, {"'HTTPS://a(b[c])'!","HTTPS://a(b[c])"},
        {"https://example.org/?to=https://a","https://example.org/?to=https://a"},
        {"xhttps://a",NULL},{"https://a中",NULL},{"https://a\u0301",NULL},
        {"https://a\\b",NULL},{"http://",NULL},{"https:///path",NULL},
        {"https://a\r\nb","https://a"}
    };
    for (size_t i=0;i<sizeof pairs/sizeof *pairs;++i) {
        feed(vt,"\033c");
        feed(vt,pairs[i][0]);
        termole_links *l=termole_links_capture(vt,-1,&a,true);
        CHECK(termole_links_count(l)==(pairs[i][1]!=NULL));
        if (l) CHECK(!strcmp(termole_links_target(l,0,NULL,NULL),pairs[i][1]));
        termole_links_free(l);
    }
    termole_vt_free(vt);
    CHECK(termole_vt_create(16,4,&vt)==TERMOLE_CORE_OK);
    const char *invalid[]={"file:///C:/test","javascript:bad","http://","https:///path",
                           "https://a\\b","http://?a","https://a\"bc\"","https://a b"};
    for (size_t i=0;i<sizeof invalid/sizeof *invalid;++i) {
        feed(vt,"\033c\033]8;;");
        feed(vt,invalid[i]);
        feed(vt,"\aLink\033]8;;\a");
        CHECK(!termole_links_capture(vt,-1,&a,false));
    }
    const char *files[][2]={
        {"file:///tmp/a%20b","/tmp/a b"},
        {"file://user@localhost/%E4%B8%AD?x#part","/中"},
        {"file://localhost/tmp/%ag","/tmp/%ag"},
        {"file://other.invalid/a%20b",NULL},
        {"file:///tmp/%00tail",NULL},{"file:///tmp/%1B",NULL},
        {"file:///tmp/%0A",NULL},{"file:///tmp/%C2%85",NULL},
        {"file:///tmp/%FF",NULL},{"file:///tmp/%E4%B8",NULL},
        {"https://localhost/a%20b",NULL}
    };
    for (size_t i=0;i<sizeof files/sizeof *files;i++) {
        const char *uri=files[i][0],*expected=files[i][1]?files[i][1]:uri;
        feed(vt,"\033c\033]8;;");
        feed(vt,uri);
        feed(vt,"\aLink\033]8;;\a");
        link_mode mode={0};
        link_begin(&mode,termole_links_capture(vt,-1,&a,true),(link_request){.action=ACTION_URL_COPY});
        CHECK(link_press(&mode,NULL,'S',KM_SHIFT,'S',false,true)==LINK_INSERT);
        CHECK(!strcmp(mode.target,expected));
        CHECK(!strcmp(termole_links_target(mode.snapshot,0,NULL,NULL),uri));
        link_close(&mode);
        const char *picked=link_pick(&mode,termole_links_capture(vt,-1,&a,true),0,0,9,17,true);
        CHECK(picked && !strcmp(picked,expected));
        link_close(&mode);
    }
    feed(vt,"\033c中 (https://example.org/a(b)).\r\nnext");
    termole_links *l=termole_links_capture(vt,-1,&a,false);
    size_t first,last;
    CHECK(termole_links_count(l)==1);
    CHECK(!strcmp(termole_links_target(l,0,&first,&last),"https://example.org/a(b)"));
    CHECK(first==4 && last==27);
    CHECK(!termole_links_hit(l,3,0) && !termole_links_hit(l,12,1) && !termole_links_hit(l,0,2));
    CHECK(!termole_links_hit(l,-1,0) && !termole_links_hit(l,16,0) && !termole_links_hit(l,0,4));
    for (int i=4;i<=27;++i) CHECK(termole_links_hit(l,i%16,i/16));
    termole_links_free(l);
    feed(vt,"\033chttps://fake.\033]8;;https://real\aorg/path\033]8;;\a https://ok");
    l=termole_links_capture(vt,-1,&a,true);
    CHECK(termole_links_count(l)==2);
    CHECK(!strcmp(termole_links_target(l,0,&first,&last),"https://real") && first==13 && last==20);
    CHECK(!strcmp(termole_links_target(l,1,&first,&last),"https://ok") && first==22 && last==31);
    termole_links_free(l);
    link_mode picked={0};
    CHECK(!link_pick(&picked,termole_links_capture(vt,-1,&a,true),0,0,9,17,false));
    const char *hit=link_pick(&picked,termole_links_capture(vt,-1,&a,true),9+4,17+8,9,17,false);
    CHECK(hit && !strcmp(hit,"https://real"));
    link_close(&picked);
    hit=link_pick(&picked,termole_links_capture(vt,-1,&a,true),7*9+4,17+8,9,17,false);
    CHECK(hit && !strcmp(hit,"https://ok"));
    link_close(&picked);
    termole_vt_free(vt);
}

static void regex_links(void) {
    termole_alphabet a;
    CHECK(termole_parse_alphabet("AS",&a));
    termole_vt *vt;
    CHECK(termole_vt_create(10,6,&vt)==TERMOLE_CORE_OK);
    feed(vt,"😍id:中e\u0301XYZ\r\nid:abc\r\nxyz");
    termole_links *l=termole_links_match(vt,-1,&a,true,"id:(中e\u0301XYZ|abcxyz)",false);
    size_t first,last;
    CHECK(termole_links_count(l)==1);
    CHECK(!strcmp(termole_links_target(l,0,&first,&last),"中e\u0301XYZ"));
    CHECK(first==5 && last==10 && termole_links_hit(l,6,0) && termole_links_hit(l,0,1));
    feed(vt,"\033[2J\033[H\033]8;;https://original.test\aabc\033]8;;\a\r\nfile:x\r\nhttps://x");
    CHECK(!strcmp(termole_links_input(l,'a'),"中e\u0301XYZ"));
    termole_links_free(l);
    const char *pattern="(abc|file:x|https://x)";
    l=termole_links_match(vt,-1,&a,false,pattern,true);
    CHECK(termole_links_count(l)==2);
    CHECK(!strcmp(termole_links_hit(l,1,0),"https://original.test"));
    CHECK(!termole_links_hit(l,0,1) && !strcmp(termole_links_hit(l,1,2),"https://x"));
    termole_links_free(l);
    l=termole_links_match(vt,-1,&a,true,pattern,true);
    CHECK(termole_links_count(l)==3 && !strcmp(termole_links_hit(l,0,1),"file:x"));
    termole_links_free(l);
    l=termole_links_match(vt,-1,&a,true,"(abc)",false);
    CHECK(termole_links_count(l)==1 && !strcmp(termole_links_hit(l,0,0),"abc"));
    termole_links_free(l);
    CHECK(!termole_links_match(vt,-1,&a,true,"abc",false));
    termole_vt_free(vt);
}

static void toggle_detail(void)
{
    termole_alphabet a;
    termole_vt *vt;
    CHECK(termole_parse_alphabet("T1",&a));
    CHECK(termole_vt_create(40,4,&vt)==TERMOLE_CORE_OK);
    feed(vt,"\033]8;;https://a.org\aalias\033]8;;\a");
    link_mode m={.snapshot=termole_links_capture(vt,-1,&a,true),.action=ACTION_URL_COPY};
    termole_style style={0};
    termole_frame frame={.columns=40,.rows=4};
    CHECK(m.snapshot && termole_links_count(m.snapshot)==1);
    const uint16_t *label=termole_links_suffix(m.snapshot,0);
    CHECK(label && *label=='T' && !label[1]);
    CHECK(link_press(&m,NULL,'T',0,'t',false,true)==LINK_WAIT && m.detail);
    CHECK(link_draw(&m,&style,&frame));
    const char *detail="T https://a.org";
    for (size_t i=0;detail[i];i++) CHECK(frame.cells[i].codepoints[0]==(uint32_t)detail[i]);
    CHECK(link_press(&m,NULL,'T',0,'t',false,true)==LINK_WAIT && !m.detail);
    link_close(&m);
    termole_vt_free(vt);
}

/* Replay the historical widest-line fixture through the link prompt itself.
   The escaped target must fit in full before Enter can authorize opening. */
static void confirmation_width(void)
{
    termole_alphabet a;
    CHECK(termole_parse_alphabet("T1",&a));
    const char *target="short\n中文中文中文中文中文";
    const char *pair="\\xE4\\xB8\\xAD\\xE6\\x96\\x87";
    char expected[192]="Open? [Cancel] Open  Tab/Enter short\\x0A";
    for (int i=0;i<5;++i) strcat(expected,pair);
    const unsigned sizes[][2]={{120,30},{16,5},{120,30}};
    for (int i=0;i<3;++i) {
        termole_frame frame={.columns=sizes[i][0],.rows=sizes[i][1]};
        termole_style style={0};
        termole_vt *vt;
        CHECK(termole_vt_create(frame.columns,frame.rows,&vt)==TERMOLE_CORE_OK);
        feed(vt,"\033]8;;https://a.org\aalias\033]8;;\a");
        link_mode m={.snapshot=termole_links_capture(vt,-1,&a,true),
                     .action=ACTION_URL_LAUNCH,.target=target,.ready=true};
        CHECK(m.snapshot && link_draw(&m,&style,&frame));
        CHECK(m.ready==(i!=1));
        const char *shown=i==1 ? "URL too long. Esc" : expected;
        size_t start=(frame.columns*frame.rows-strlen(shown))/frame.columns*frame.columns;
        for (size_t j=0;shown[j];++j)
            CHECK(frame.cells[start+j].codepoints[0]==(unsigned char)shown[j]);
        CHECK(link_press(&m,NULL,13,0,0,false,true)==(i==1 ? LINK_WAIT : LINK_CANCEL));
        CHECK(link_press(&m,NULL,39,0,0,false,true)==LINK_WAIT && m.approve==(i!=1));
        CHECK(link_press(&m,NULL,37,0,0,false,true)==LINK_WAIT && !m.approve);
        CHECK(link_press(&m,NULL,9,0,0,false,true)==LINK_WAIT);
        CHECK(link_press(&m,NULL,13,0,0,false,true)==(i==1 ? LINK_WAIT : LINK_OPEN));
        link_close(&m);
        termole_vt_free(vt);
    }
}

int links_test(int argc,char **argv) {
    confirmation_width();
    toggle_detail();
    regex_links();
    plain_links();
    const char *letters[] = {"ZX", "ABC", "ASDFJKL", "09A", "äé!", "中Ä"};
    for (unsigned i = 0; i < sizeof(letters)/sizeof(*letters); ++i) boundary(letters[i]);
    termole_alphabet a;
    CHECK(termole_parse_alphabet("zX", &a));
    const char *bad[] = {"", "a", "aA", "22", "ab cd", "ä", "éé", "a😄", "a☀",
                         "x\u0301", "x\u200b", "x\u3000", "abcdefghijklmnopqrstuvwxyz0123456789!", "ab\xc2"};
    for (unsigned i = 0; i < sizeof(bad)/sizeof(*bad); ++i)
        CHECK(!termole_parse_alphabet(bad[i], &a));
    CHECK(a.count == 2 && a.letters[0] == 'Z');
    CHECK(termole_parse_alphabet("äéÄ!中文a", &a) && a.letters[6] == 'A');
    termole_vt *vt;
    CHECK(termole_vt_create(40, 20, &vt) == TERMOLE_CORE_OK);
    feed(vt, "https://prefix\033]8;;https://real\a中xy\033]8;;\asuffix");
    termole_links *l = termole_links_capture(vt, -1, &a, true);
    CHECK(termole_links_count(l) == 1);
    CHECK(!strcmp(termole_links_target(l, 0, NULL, NULL), "https://real"));
    termole_links_free(l);
    feed(vt, "\033c\033[1;38H\033]8;;https://real\aabcdefgh\r\nij\033]8;;\a");
    l = termole_links_capture(vt, -1, &a, true);
    size_t start, end;
    CHECK(termole_links_count(l) == 2);
    CHECK(termole_links_target(l, 1, &start, &end) && start == 80 && end == 81);
    CHECK(*termole_links_suffix(l, 0) == *termole_links_suffix(l, 1));
    termole_links_free(l);
    feed(vt,"\033c\033]8;id=a;https://one\aab\033]8;;\a gap\r\n"
            "\033]8;id=a;https://one\a中\033]8;id=b;https://one\acd"
            "\033]8;id=a;https://two\aef\033]8;;\a");
    l=termole_links_capture(vt,-1,&a,true);
    CHECK(termole_links_count(l)==3);
    CHECK(termole_links_target(l,0,&start,&end) && start==0 && end==1);
    CHECK(termole_links_target(l,1,&start,&end) && start==42 && end==43);
    CHECK(!termole_links_hit(l,2,0));
    for (int i=0;i<4;i++) {
        const char *hit=termole_links_hit(l,i,1);
        CHECK(hit && !strcmp(hit,"https://one"));
    }
    CHECK(!termole_links_hit(l,6,1));
    CHECK(*termole_links_suffix(l,0)==*termole_links_suffix(l,1));
    CHECK(!strcmp(termole_links_target(l,2,&start,&end),"https://two") && start==44 && end==45);
    termole_links_free(l);
    feed(vt, "\033cmailto:user@example.org www.example.org");
    CHECK(!termole_links_capture(vt, -1, &a, false));
    l = termole_links_capture(vt, -1, &a, true);
    CHECK(termole_links_count(l) == 2);
    termole_links_free(l);
    feed(vt, "\033chttps://a.org\r\nhttps://b.org\r\nhttps://c.org");
    CHECK(termole_parse_alphabet("äé", &a));
    l = termole_links_capture(vt, -1, &a, true);
    CHECK(termole_links_count(l) == 3);
    feed(vt, "\033cchanged");
    CHECK(termole_parse_alphabet("09", &a));
    CHECK(termole_links_cells(l)[0].codepoints[0] == 'h');
    CHECK(!termole_links_input(l, 0xe4) && !termole_links_suffix(l, 2));
    CHECK(!termole_links_input(l, 8) && termole_links_suffix(l, 2));
    CHECK(!termole_links_input(l, 0xe4) && !termole_links_input(l, 'x'));
    const char *chosen = termole_links_input(l, 0xe9);
    CHECK(chosen && !strcmp(chosen, "https://a.org"));
    termole_links_free(l);
    feed(vt,"\033chttps://a.org\r\nhttps://b.org\r\nhttps://c.org");
    termole_frame frame={.columns=40,.rows=20};
    termole_style style={0};
    for (int enabled=0;enabled<2;enabled++) for (int shift=0;shift<4;shift++) {
        link_mode mode={.snapshot=termole_links_capture(vt,-1,&a,true),.action=ACTION_URL_COPY};
        CHECK(mode.snapshot);
        CHECK(link_press(&mode,NULL,96,shift&1,0,false,enabled)==LINK_WAIT);
        CHECK(link_draw(&mode,&style,&frame) && frame.cells[0].codepoints[0]=='9');
        enum link_result action=link_press(&mode,NULL,105,shift>>1,0,false,enabled);
        CHECK(action==((enabled && (shift&2)) ? LINK_INSERT : LINK_COPY));
        CHECK(!strcmp(mode.target,"https://a.org"));
        link_finish(&mode,action);
        CHECK(!mode.snapshot);
    }
    for (int named=0;named<2;named++) {
        termole_links *targets=named?termole_links_match(vt,-1,&a,true,"(https://[abc][.]org)",false):
                                     termole_links_capture(vt,-1,&a,true);
        link_mode digits={.snapshot=targets,.action=ACTION_URL_COPY};
        CHECK(link_press(&digits,NULL,'0',KM_SHIFT,')',false,true)==LINK_WAIT && targets);
        CHECK(link_press(&digits,NULL,'9',0,'9',false,true)==LINK_COPY);
        CHECK(!strcmp(digits.target,"https://a.org"));
        link_close(&digits);
    }
    termole_alphabet punctuation;
    CHECK(termole_parse_alphabet(")0A",&punctuation));
    link_mode symbol={.snapshot=termole_links_capture(vt,-1,&punctuation,true),.action=ACTION_URL_COPY};
    CHECK(link_press(&symbol,NULL,'0',KM_SHIFT,')',false,true)==LINK_INSERT);
    CHECK(!strcmp(symbol.target,"https://c.org"));
    link_close(&symbol);
    link_mode mode={.snapshot=termole_links_capture(vt,-1,&a,false),.action=ACTION_URL_PERSISTENT};
    CHECK(mode.snapshot);
    termole_shortcuts custom={0};
    custom.modes.replaced=UINT64_C(1)<<MODE_URL_TOGGLE_URL_VISIBLE;
    custom.modes.bindings[0]=(termole_mode_binding){120,4,MODE_URL_TOGGLE_URL_VISIBLE};
    custom.modes.count=1;
    CHECK(link_press(&mode,&custom,120,4,0,false,true)==LINK_WAIT && mode.detail);
    CHECK(link_press(&mode,&custom,120,4,0,false,true)==LINK_WAIT && !mode.detail);
    CHECK(link_press(&mode,NULL,'T',0,'t',false,true)==LINK_WAIT && mode.detail);
    CHECK(link_press(&mode,NULL,'0',0,'0',false,true)==LINK_WAIT);
    CHECK(link_press(&mode,NULL,'9',0,'9',false,true)==LINK_WAIT && mode.target);
    CHECK(link_press(&mode,NULL,13,0,0,false,true)==LINK_WAIT);
    CHECK(link_draw(&mode,&style,&frame) && mode.ready);
    CHECK(link_press(&mode,NULL,39,0,0,false,true)==LINK_WAIT && mode.approve);
    CHECK(link_press(&mode,NULL,13,0,0,false,true)==LINK_OPEN);
    link_finish(&mode,LINK_OPEN);
    CHECK(!mode.target && !mode.approve && termole_links_suffix(mode.snapshot,2));
    CHECK(link_press(&mode,NULL,'0',0,'0',false,true)==LINK_WAIT);
    CHECK(link_press(&mode,NULL,'9',0,'9',false,true)==LINK_WAIT && mode.target);
    char pattern[]="viewer --open ${url}";
    CHECK(link_prepare(&mode,pattern)==mode.launcher.line && mode.launcher.line);
    pattern[0]='X';
    CHECK(!strcmp(mode.launcher.argv[0],"viewer") && mode.launcher.argv[2]==mode.target);
    CHECK(link_draw(&mode,&style,&frame) && mode.ready);
    start=((size_t)frame.columns*frame.rows-strlen("Run? [Cancel] Run  Tab/Enter ")-strlen(mode.launcher.line))/frame.columns*frame.columns;
    CHECK(frame.cells[start].codepoints[0]=='R');
    for (size_t i=0;mode.launcher.line[i];i++)
        CHECK(frame.cells[start+strlen("Run? [Cancel] Run  Tab/Enter ")+i].codepoints[0]==(unsigned char)mode.launcher.line[i]);
    CHECK(link_press(&mode,NULL,13,0,0,false,true)==LINK_CANCEL);
    CHECK(link_press(&mode,NULL,9,0,0,false,true)==LINK_WAIT && mode.approve);
    CHECK(link_press(&mode,NULL,13,0,0,false,true)==LINK_OPEN);
    link_finish(&mode,LINK_OPEN);
    CHECK(!mode.target && !mode.launcher.argv && !mode.launcher.line);
    CHECK(link_press(&mode,NULL,'G',KM_CTRL,0,false,true)==LINK_CANCEL);
    link_close(&mode);
    termole_vt_free(vt);
    return 0;
}
