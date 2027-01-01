#include "gui/software.h"
#include "gui/paste.h"
#include "gui/box.h"
#include "common/diagnostic.h"
#include "config.h"
#include "core/links.h"
#include "gui/unicode_input.h"
#include "gui/find.h"
#include "gui/cursor.h"
#include <stdio.h>
#include <string.h>

#include "check.h"

static const uint32_t *mask(void *ctx, const termole_cell *cell)
{
    (void)ctx;
    (void)cell;
    /* Glyph callbacks supply two cell widths for every scanline. */
    static const uint32_t dots[2*8*12] = {255, 128, 0, 255};
    return dots;
}

static const uint32_t *lcd_mask(void *ctx,const termole_cell *cell)
{
    (void)ctx;
    (void)cell;
    static const uint32_t dots[16]={0xff8000,0x0080ff,0xff0000,0x0000ff};
    return dots;
}

static const uint32_t *edge_color(void *ctx,const termole_cell *cell)
{
    (void)ctx;
    (void)cell;
    static const uint32_t ink[16]={0x80804000,0xff010203,0x00010000};
    return ink;
}

static const uint32_t *color(void *ctx, const termole_cell *cell)
{
    (void)ctx;
    (void)cell;
    static const uint32_t pixels[16] = {0x80800000, 0xff112233};
    return pixels;
}

static uint32_t glyphs[32];
static int glyph_count;
static const uint32_t *record(void *ctx, const termole_cell *cell)
{
    (void)ctx;
    if (glyph_count < 32) glyphs[glyph_count++] = cell->codepoints[0];
    return NULL;
}

static termole_cell clusters[16];
static const uint32_t *query_glyph(void *ctx,const termole_cell *cell)
{
    (void)ctx;
    if (glyph_count<16) clusters[glyph_count++]=*cell;
    return NULL;
}

static const uint32_t *query_extended(void *ctx,const termole_cell *cell,
                                      const uint32_t *points,size_t count,bool *colored)
{
    static const uint32_t scratch[16]={255};
    if (cell->width!=1 || count!=2048 || points[0]!='e' || points[count-1]!=0x20dd) return NULL;
    for (size_t i=1;i<count-1;i++) if (points[i]!=0x301) return NULL;
    ++*(int *)ctx;
    *colored=false;
    return scratch;
}

static int query_box_test(void)
{
    termole_find find={.active=true,.query="e\u0301👩🏽‍💻🇨🇳❤️"};
    find.cursor=find.length=strlen(find.query);
    termole_cell cells[48]={0};
    termole_frame frame={.columns=24,.rows=2,.cells=cells,.find=&find};
    termole_font font={2,4,0xffffff,0,NULL,query_glyph};
    font.style.has_search_colors[1]=1;
    font.style.search_fg[1]=0x102030;
    font.style.search_bg[1]=0x405060;
    uint32_t pixels[48*8];
    glyph_count=0;
    CHECK(termole_render(pixels,48,8,&font,&frame,true));
    CHECK(glyph_count==8 && clusters[0].codepoints[0]=='0');
    CHECK(clusters[4].width==1 && clusters[4].codepoint_count==2 && clusters[4].codepoints[1]==0x301);
    CHECK(clusters[5].width==2 && clusters[5].codepoint_count==4 &&
          clusters[5].codepoints[1]==0x1f3fd && clusters[5].codepoints[2]==0x200d &&
          clusters[5].codepoints[3]==0x1f4bb);
    CHECK(clusters[6].width==2 && clusters[6].codepoint_count==2 && clusters[6].codepoints[1]==0x1f1f3);
    CHECK(clusters[7].width==2 && clusters[7].codepoint_count==2 && clusters[7].codepoints[1]==0xfe0f);
    CHECK(pixels[3*48+23]==0x102030 && pixels[3*48+22]==0x405060);
    find.cursor=3;
    CHECK(termole_render(pixels,48,8,&font,&frame,true));
    CHECK(pixels[3*48+11]==0x102030 && pixels[3*48+23]==0x405060);
    font.color_glyph=color;
    CHECK(termole_render(pixels,48,8,&font,&frame,true));
    CHECK(pixels[3*48+12]==0x112233);
    int calls=0;
    font.context=&calls;
    font.cluster=query_extended;
    find.query[0]='e';
    for (int i=0;i<2046;i++) memcpy(find.query+1+2*i,"\u0301",2);
    memcpy(find.query+4093,"\u20dd",3);
    find.cursor=find.length=sizeof find.query;
    CHECK(termole_render(pixels,48,8,&font,&frame,true));
    CHECK(calls==1 && pixels[3*48+9]==0x102030 && pixels[3*48+11]==0x102030);
    find.cursor=0;
    CHECK(termole_render(pixels,48,8,&font,&frame,true));
    CHECK(calls==2 && pixels[3*48+11]==0x405060);
    return 0;
}

static int unicode_input_test(void)
{
    const char *keys[]={"01F60D0","4E0F\b8","D800","110000","","0000","10FFFF"};
    const char *expected[]={"😍","丈","","","","\0","\xf4\x8f\xbf\xbf"};
    size_t lengths[]={4,3,0,0,0,1,4};
    char bytes[4];
    for (size_t i=0;i<sizeof keys/sizeof *keys;++i) {
        termole_unicode_input entry={.active=1};
        for (const char *p=keys[i];*p;++p)
            CHECK(!unicode_press(&entry,*p,false,bytes) && entry.active);
        CHECK(unicode_press(&entry,13,false,bytes)==lengths[i] && !entry.active);
        CHECK(!memcmp(bytes,expected[i],lengths[i]));
    }
    for (const char *key="CDGQ\033";*key;++key) {
        termole_unicode_input entry={.active=1,.value=65,.digits=2};
        CHECK(!unicode_press(&entry,*key,true,bytes) && !entry.active);
    }
    termole_unicode_input entry={.active=1};
    CHECK(!unicode_press(&entry,102,false,bytes) && !unicode_press(&entry,'1',false,bytes));
    CHECK(unicode_press(&entry,32,false,bytes)==1 && bytes[0]=='a');
    termole_cell cells[48]={0};
    termole_frame frame={.columns=24,.rows=2,.cells=cells,.unicode_input={.active=1,.digits=4,.value=0x41}};
    termole_font font={2,4,0xffffff,0,NULL,record};
    font.style.has_search_colors[0]=font.style.has_search_colors[1]=1;
    font.style.search_fg[0]=0x102030;
    font.style.search_bg[0]=0x405060;
    font.style.search_bg[1]=0xab2345;
    uint32_t pixels[48*8];
    glyph_count=0;
    CHECK(termole_render(pixels,48,8,&font,&frame,true));
    CHECK(pixels[383]==0x405060 && pixels[3*48+13]==0x102030);
    CHECK(glyph_count==6);
    for (int i=0;i<6;i++) CHECK(glyphs[i]==(uint32_t)"U+0041"[i]);
    glyph_count=0;
    frame.unicode_input.value=0xd800;
    CHECK(termole_render(pixels,48,8,&font,&frame,true) && pixels[383]==0xab2345);
    CHECK(glyph_count==6);
    for (int i=0;i<6;i++) CHECK(glyphs[i]==(uint32_t)"U+D800"[i]);
    cells[47].selected=1;
    CHECK(termole_render(pixels,48,8,&font,&frame,true) && pixels[0]==0xab2345 && pixels[383]!=0xab2345);
    uint32_t tiny[3]={123,0,456};
    CHECK(termole_render(tiny+1,1,1,&font,&frame,true) && tiny[0]==123 && tiny[2]==456);
    return 0;
}

static int overlay_palette(void)
{
    termole_vt *vt;
    CHECK(termole_vt_create(20,5,&vt)==TERMOLE_CORE_OK);
    termole_font font={8,12,0xffffff,0,NULL,record};
    termole_style *s=&font.style;
    s->palette_mask[0]=0xffff;
    s->palette[3]=0x00ff00;
    strcpy(s->indicator_format,"line");
    CHECK(termole_parse_alphabet("AS",&s->url_letters));
    termole_vt_set_colors(vt,(termole_color_defaults){s,0xffffff,0});
    const char input[]="https://a.org\033]4;0;#ffffff;1;#0000ff;3;#ff0000;12;#123456\a";
    CHECK(termole_vt_feed(vt,input,sizeof input-1)==TERMOLE_CORE_OK);
    termole_links *links=termole_links_capture(vt,-1,&s->url_letters,true);
    CHECK(termole_links_count(links)==1);
    termole_find find={.active=true,.query="Find",.cursor=4,.length=4};
    uint32_t pixels[160*60];
    for (int step=0;step<3;++step) {
        if (step==2) {
            const char reset[]="\033]104;3\a";
            CHECK(termole_vt_feed(vt,reset,sizeof reset-1)==TERMOLE_CORE_OK);
        }
        s->has_indicator_colors=s->has_jump_colors=step==1;
        s->has_search_colors[0]=s->has_search_colors[1]=step==1;
        s->indicator_bg=s->search_bg[1]=0xff0000;
        s->jump_bg=s->search_bg[0]=0x0000ff;
        s->jump_fg=0xffffff;
        const termole_frame *live;
        CHECK(termole_vt_frame(vt,&live)==TERMOLE_CORE_OK);
        uint32_t expected=step==0 ? 0xff0000 : step==1 ? 0x0000ff : 0x00ff00;
        for (int matched=0;matched<=1;++matched) {
            termole_frame frame=*live;
            frame.history_rows=frame.scroll_offset=4;
            find.hit.total=matched;
            frame.find=&find;
            CHECK(termole_links_frame(links,s,&frame,false));
            CHECK(frame.cells[0].foreground==0xffffff);
            CHECK(termole_render(pixels,160,60,&font,&frame,false));
            CHECK(pixels[0]==expected);
            CHECK(pixels[12*160+155]==(step==1 ? 0xff0000 : 0x123456));
            CHECK(pixels[160*60-1]==(matched ? expected : step==1 ? 0xff0000 : 0x0000ff));
        }
    }
    termole_links_free(links);
    termole_vt_free(vt);
    return 0;
}

static int wide_label_suffix(void)
{
    termole_vt *vt;
    CHECK(termole_vt_create(16,3,&vt)==TERMOLE_CORE_OK);
    const char input[]="https://a.org\r\nhttps://b.org\r\nhttps://c.org";
    CHECK(termole_vt_feed(vt,input,sizeof input-1)==TERMOLE_CORE_OK);
    termole_style s={.has_jump_colors=1,.jump_fg=0xff0000,.jump_bg=0xff};
    CHECK(termole_parse_alphabet("中文",&s.url_letters));
    termole_links *links=termole_links_capture(vt,-1,&s.url_letters,true);
    CHECK(termole_links_count(links)==3);
    termole_frame f={.columns=16,.rows=3};
    CHECK(!termole_links_input(links,0x4e2d));
    CHECK(termole_links_frame(links,&s,&f,false));
    CHECK(f.cells[0].codepoints[0]==0x6587 && f.cells[0].width==2 && f.cells[1].continuation);
    CHECK(f.cells[2].codepoints[0]=='t' && !f.cells[2].continuation);
    CHECK(f.cells[32].codepoints[0]=='h' && !(f.cells[32].attributes&TERMOLE_CELL_URL_HINT));
    const char *uri=termole_links_input(links,0x6587);
    CHECK(uri && !strcmp(uri,"https://a.org"));
    termole_links_free(links);
    termole_vt_free(vt);
    return 0;
}

static int url_styles(void)
{
    termole_vt *vt;
    CHECK(termole_vt_create(16,2,&vt)==TERMOLE_CORE_OK);
    const char input[]="\033]8;;https://a.org\alinked text\033]8;;\a\r\nhttps://b.org";
    CHECK(termole_vt_feed(vt,input,sizeof input-1)==TERMOLE_CORE_OK);
    const termole_frame *live;
    CHECK(termole_vt_frame(vt,&live)==TERMOLE_CORE_OK);
    termole_font font={8,12,0xffffff,0,NULL,record};
    termole_style *s=&font.style;
    s->has_jump_colors=s->has_url_color=1;
    s->jump_fg=0x282c34;
    s->jump_bg=0xf6c982;
    s->url_color=0xff00ff;
    CHECK(termole_parse_alphabet("中Ä",&s->url_letters));
    termole_links *links=termole_links_capture(vt,-1,&s->url_letters,true);
    CHECK(termole_links_count(links)==2);
    uint32_t pixels[128*24];
    for (unsigned kind=0;kind<6;++kind) for (int always=0;always<2;++always)
        for (int step=1;step<=2;++step) for (int pass=0;pass<3;++pass) {
            font.placement.underline=12-3*step;
            font.placement.underline_height=step;
            bool mode=pass==1;
            s->url_style=kind;
            s->osc8_always=always;
            termole_frame frame=*live;
            if (mode) {
                CHECK(termole_links_frame(links,s,&frame,false));
                CHECK(frame.cells[16].codepoints[0]==0x4e2d && frame.cells[17].continuation &&
                      frame.cells[0].codepoints[0]==0xc4 && frame.cells[0].foreground==0x282c34);
            }
            CHECK(termole_render(pixels,128,24,&font,&frame,false));
            if (mode) CHECK(pixels[0]==0xf6c982 && pixels[128*12+15]==0xf6c982);
            for (int row=0;row<2;++row) {
                unsigned count=0;
                for (int y=0;y<12;++y) for (int x=24;x<32;++x)
                    count+=pixels[(row*12+y)*128+x]==0xff00ff;
                const unsigned expected[][6]={{0,8,16,8,4,6},{0,16,32,16,8,16}};
                bool visible=mode || (!row && always);
                CHECK(count==(visible ? expected[step-1][kind] : 0));
                /* Sample beyond the two-column label, at a full pattern boundary. */
                static const unsigned pattern[][3]={
                    {0,0,0},{63,0,0},{63,0,63},{6,9,48},{21,0,0},{15,0,0}
                };
                for (int dy=0;dy<3*step;++dy) {
                    int y=row*12+12-3*step+dy;
                    for (int dx=0;dx<6*step;++dx) {
                        bool ink=visible && (pattern[kind][dy/step] & (1u<<(dx/step)));
                        CHECK((pixels[y*128+24+dx]==0xff00ff)==ink);
                    }
                }
            }
        }
    termole_frame frame=*live;
    CHECK(termole_links_frame(links,s,&frame,true) && frame.cells[2].codepoints[0]=='h');
    CHECK(live->cells[0].codepoints[0]=='l');
    termole_links_free(links);
    termole_vt_free(vt);
    glyph_count=0;
    return 0;
}

static int decorations(void)
{
    termole_cell c={.width=1,.foreground=0xabcdef,.underline_red=17,.underline_green=34,.underline_blue=51};
    termole_font font={8,12,0xffffff,0,NULL,mask};
    termole_frame f={.columns=1,.rows=1,.cells=&c};
    uint32_t pixels[96];
    const unsigned expected[]={8,16,8,3,5};
    for (unsigned kind=0;kind<5;++kind) {
        c.attributes=TERMOLE_CELL_UNDERLINE | TERMOLE_CELL_OVERLINE | TERMOLE_CELL_UNDERLINE_RGB | (kind<<9);
        CHECK(termole_render(pixels,8,12,&font,&f,false));
        unsigned count=0;
        for (int i=0;i<96;++i) count+=pixels[i]==0x112233;
        CHECK(count==expected[kind] && pixels[0]==0xabcdef && pixels[7]==0xabcdef);
        if (kind==1) CHECK(pixels[8*8]==0x112233 && pixels[10*8]==0x112233);
        if (kind==2) CHECK(pixels[9*8+4]==0x112233 && pixels[11*8+1]==0x112233);
        c.attributes|=TERMOLE_CELL_INVISIBLE;
        CHECK(termole_render(pixels,8,12,&font,&f,false));
        for (int i=0;i<96;++i) CHECK(!pixels[i]);
    }
    c.attributes=TERMOLE_CELL_UNDERLINE | TERMOLE_CELL_UNDERLINE_INDEX;
    c.underline_red=255;
    CHECK(termole_render(pixels,8,12,&font,&f,false) && pixels[80]==0xeeeeee);
    font.style.palette_mask[7]=1u<<31;
    font.style.palette[255]=0xabcdef;
    CHECK(termole_render(pixels,8,12,&font,&f,false) && pixels[80]==0xabcdef);
    return 0;
}

static int scroll_indicator(void)
{
    static uint32_t image[480*240];
    static termole_cell blank[40*10];
    termole_font font = {12,24,0xffffff,0,NULL,record};
    font.style.has_indicator_colors = 1;
    font.style.indicator_bg = 0xff00ff;
    font.style.indicator_fg = 0xffffff;
    termole_frame frame = {.columns=40,.rows=10,.cells=blank};
    const struct {
        unsigned history,offset,position;
        const char *format;
        uint32_t label[4];
        int y;
    } cases[] = {
        {0,0,0,"percentage",{0},-1},
        {81,41,0,"percentage",{'4','9','%'},21+40*168/81},
        {81,41,1,"line",{'4','1'},21},
        {81,41,2,"line",{0},-1},
        {81,0,0,"percentage",{0},-1},
        {10,10,0,"percentage",{'0','%'},21},
        {10,5,0,"percentage",{'5','0','%'},105},
        {10,5,1,"line",{'6'},21},
        {10,5,1,"历史",{0x5386,0x53f2},21},
        {10,5,2,"历史",{0},-1},
        {10,0,0,"percentage",{0},-1}
    };
    for (size_t i=0;i<sizeof cases/sizeof *cases;++i) {
        frame.history_rows=cases[i].history;
        frame.scroll_offset=cases[i].offset;
        font.style.indicator_position=cases[i].position;
        strcpy(font.style.indicator_format,cases[i].format);
        glyph_count=0;
        memset(glyphs,0,sizeof glyphs);
        CHECK(termole_render(image,480,240,&font,&frame,false));
        CHECK(!memcmp(glyphs,cases[i].label,sizeof cases[i].label));
        int first=-1;
        for (int y=0;y<240 && first<0;++y)
            for (int x=360;x<480;++x)
                if (image[y*480+x]==0xff00ff) {first=y;break;}
        CHECK(first==cases[i].y);
    }
    return 0;
}

static const uint32_t *solid_block(void *ctx, const termole_cell *cell)
{
    (void)ctx;
    static const uint32_t coverage[8]={255,255,0,0,255,255,0,0};
    return cell->codepoints[0]==0x2588 ? coverage : NULL;
}

static int boxes(void)
{
    CHECK(box_stroke(12,16,96,0.04f)==1 && box_stroke(12,16,192,0.04f)==2);
    CHECK(box_stroke(10,16,192,100)==3 && box_stroke(1,2,96,0)==1);
    startup_config cfg;
    CHECK(config_lua_text("return { main = { box_drawings_uses_font_glyphs = true }, tweak = { box_drawing_base_thickness = 0.08, box_drawing_solid_shades = false } }",&cfg));
    CHECK(cfg.face_sizes.box_font && cfg.face_sizes.box_pattern &&
          cfg.face_sizes.box_factor_set && cfg.face_sizes.box_factor==0.08f);
    CHECK(!config_lua_text("return { tweak = { box_drawing_base_thickness = -1 } }",&cfg));
    CHECK(!config_lua_text("return { tweak = { box_drawing_base_thickness = 0/0 } }",&cfg));
    CHECK(!config_lua_text("return { main = { box_drawings_uses_font_glyphs = 1 } }",&cfg));
    CHECK(!config_lua_text("return { tweak = { box_drawing_solid_shades = 1 } }",&cfg));
    CHECK(!config_lua_text("return { tweak = { font_monospace_warn = 1 } }",&cfg));
    CHECK(config_lua_text("return {  }",&cfg) && !cfg.face_sizes.suppress_width_warning);
    termole_font font={.width=9,.height=15,.glyph=record,.foreground=0xffffff};
    termole_cell cells[4]={0};
    termole_frame frame={.columns=4,.rows=1,.cells=cells};
    uint32_t pixels[36*15];
    for (int i=0;i<4;++i)
        cells[i]=(termole_cell){.foreground_is_default=1,.width=1,.codepoint_count=1,
                               .codepoints={i<2 ? 0x2550 : i==2 ? 0x258c : 0x2590}};
    CHECK(font_measure(&cfg.face_sizes,(termole_zoom){0},96,12,&font.width,&font.height,11,2,1,&font.placement));
    glyph_count=0;
    CHECK(termole_render(pixels,36,15,&font,&frame,false) && !glyph_count);
    for (int y=0;y<15;++y) for (int x=0;x<36;++x) {
        bool on=x<18 ? y==6 || y==8 : x<23 || x>=32;
        CHECK(pixels[y*36+x]==(on ? 0xffffff : 0));
    }
    for (int i=0;i<4;++i) cells[i].codepoints[0]=0x2590+i;
    CHECK(termole_render(pixels,36,15,&font,&frame,false));
    CHECK(pixels[9]==0x404040 && pixels[18]==0x808080 && pixels[27]==0xbfbfbf);
    font.placement.box_pattern=true;
    CHECK(termole_render(pixels,36,15,&font,&frame,false));
    for (int i=1;i<4;++i) {
        int n=0;
        for (int y=0;y<8;++y) for (int x=0;x<8;++x) n+=pixels[y*36+i*9+x]==0xffffff;
        CHECK(n==i*16);
    }
    font.placement.box_font=true;
    CHECK(termole_render(pixels,36,15,&font,&frame,false) && glyph_count==4);
    for (unsigned cp=0x2500;cp<=0x1fb9b;++cp) {
        if (!box_supported(cp)) continue;
        int ink=0;
        for (int y=0;y<24;++y) for (int x=0;x<16;++x)
            ink+=box_coverage(cp,x,y,16,24,2,true)!=0;
        CHECK((ink==0)==(cp==0x2800));
    }
    return 0;
}

static void collect_time(void *context,const char *line,size_t bytes)
{
    int *count=context;
    double us;
    int end=0;
    if (sscanf(line,"termen: frame rendered in %lf us\n%n",&us,&end)==1 &&
        us>=0 && end==(int)bytes) ++*count;
}

static int frame_timer(void)
{
    startup_config cfg;
    CHECK(config_lua_text("return {  }",&cfg) && !cfg.face_sizes.render_timer &&
          !cfg.face_sizes.damage_whole_window);
    CHECK(!config_lua_text("return { tweak = { render_timer = 'stdout' } }",&cfg));
    CHECK(!config_lua_text("return { tweak = { render_timer = true } }",&cfg));
    CHECK(!config_lua_text("return { tweak = { damage_whole_window = 1 } }",&cfg));
    termole_cell cells[40]={0};
    termole_frame frame={.cells=cells,.columns=20,.rows=2};
    uint32_t pixels[80*8];
    render_cache cache={0};
    const char *modes[]={"none","osd","log","both","none"};
    for (int i=0;i<5;++i) {
        char text[96];
        snprintf(text,sizeof text,"return { tweak = { render_timer = '%s' } }",modes[i]);
        CHECK(config_lua_text(text,&cfg) && cfg.face_sizes.render_timer==(unsigned)(i%4));
        termole_font font={.width=4,.height=4,.glyph=record};
        CHECK(font_measure(&cfg.face_sizes,(termole_zoom){0},96,12,&font.width,&font.height,3,1,1,&font.placement));
        int count=0;
        glyph_count=0;
        app_log_route(collect_time,&count);
        bool ok=render_cached(&cache,pixels,80,8,&font,&frame,true);
        app_log_route(NULL,NULL);
        CHECK(ok && count==!!(i&2));
        CHECK(pixels[80+78]==((i&1) ? 0x141414 : 0));
        CHECK((glyph_count>0)==!!(i&1));
        if (i==4) {
            CHECK(render_cached(&cache,pixels,80,8,&font,&frame,true) && !cache.bottom);
            CHECK(config_lua_text("return { tweak = { damage_whole_window = true } }",&cfg));
            CHECK(font_measure(&cfg.face_sizes,(termole_zoom){0},96,12,&font.width,&font.height,3,1,1,&font.placement));
            CHECK(render_cached(&cache,pixels,80,8,&font,&frame,true) && cache.bottom==8 && !cache.cells);
        }
    }
    render_cache_reset(&cache);
    return 0;
}

static int short_rows(void)
{
    uint32_t pixels[48*40],reference[48*40];
    for (int h=1;h<=3;++h) for (int code=4;code<=8;code+=4) {
        render_cache cache={0};
        termole_font font={.width=10,.height=32,.glyph=record,.foreground=0xffffff,
            .style={.pad_x=4,.pad_y=8,.url_style=1,.has_cursor=1,.cursor_color=0xffffff}};
        termole_face_sizes sizes={0};
        sizes.layout.line_height=(termole_length){.set=true,.pixels=true,.size=h};
        CHECK(font_measure(&sizes,(termole_zoom){0},96,32,&font.width,&font.height,24,3,2,&font.placement));
        termole_cell cells[20]={0};
        termole_frame frame={.cells=cells,.columns=4,.rows=5,.cursor_code=code,.cursor_column=3,.cursor_row=2};
        int top=8+h*2;
        for (int pass=0;pass<3;++pass) {
            frame.cursor_visible=pass!=1;
            for (int col=0;col<3;++col) {
                unsigned attrs=col==2 ? TERMOLE_CELL_URL_HINT : TERMOLE_CELL_UNDERLINE|((col+1)<<9);
                cells[8+col]=(termole_cell){.foreground=0xffffff,.width=1,.attributes=pass==1 ? 0 : attrs};
            }
            CHECK(render_cached(&cache,pixels,48,40,&font,&frame,true));
            if (pass) CHECK(cache.top==top && cache.bottom==top+h);
            if (!pass) {
                CHECK(termole_render(reference,48,40,&font,&frame,true));
                CHECK(!memcmp(pixels,reference,sizeof pixels));
            } else if (pass==2) CHECK(!memcmp(pixels,reference,sizeof pixels));
            unsigned marked=0;
            for (int y=0;y<40;++y) for (int x=0;x<48;++x) if (pixels[y*48+x]) {
                CHECK(x>=4 && x<44 && y>=top && y<top+h);
                marked|=1u<<((x-4)/10);
            }
            CHECK(marked==(pass==1 ? 0 : 15));
            if (code==8 && h==3) CHECK(!pixels[(top+1)*48+39]);
        }
        CHECK(render_cached(&cache,pixels,48,40,&font,&frame,true) && !cache.bottom);
        frame.cursor_row=4;
        CHECK(render_cached(&cache,pixels,48,40,&font,&frame,true));
        CHECK(cache.top==top && cache.bottom==top+3*h);
        CHECK(termole_render(reference,48,40,&font,&frame,true));
        CHECK(!memcmp(pixels,reference,sizeof pixels));
        font.background=0x123456;
        CHECK(render_cached(&cache,pixels,48,40,&font,&frame,true) && cache.bottom==40);
        CHECK(pixels[0]==font.background);
        render_cache_reset(&cache);
    }
    return 0;
}

static int geometry(void)
{
    startup_config cfg;
    CHECK(config_lua_text("return { main = { pad = '1x2x3x4 center-when-fullscreen', line_height = 18, letter_spacing = '-2px', horizontal_letter_offset = -1.5, vertical_letter_offset = '3px', underline_offset = -2, underline_thickness = '2px', strikeout_thickness = 1.5 } }",&cfg));
    CHECK(cfg.layout.left==1 && cfg.layout.top==2 && cfg.layout.right==3 && cfg.layout.bottom==4 &&
          cfg.layout.align==GRID_FULLSCREEN);
    termole_font_layout *layout=&cfg.face_sizes.layout;
    CHECK(font_physical(layout->line_height,144)==36 && font_physical(layout->spacing,144)==-2);
    CHECK(font_physical(layout->x,144)==-3 && font_physical(layout->y,144)==3);
    CHECK(font_physical(layout->underline_offset,144)==-4 && font_physical(layout->underline,144)==2 &&
          font_physical(layout->strike,144)==3);
    const char *bad[]={"line_height=0","line_height='-1px'","underline_thickness=0",
        "underline_thickness='-1px'","strikeout_thickness=0","strikeout_thickness='-1px'",
        "letter_spacing='NaNpx'","letter_spacing='infpx'","letter_spacing='4pt'","letter_spacing='32768px'"};
    for (size_t i=0;i<sizeof bad/sizeof *bad;++i) {
        char text[128];
        snprintf(text,sizeof text,"return {main={%s}}",bad[i]);
        CHECK(!config_lua_text(text,&cfg));
        CHECK(font_physical(layout->spacing,144)==-2);
    }
    CHECK(config_lua_text("return { main = { line_height = '32px', letter_spacing = '3px', horizontal_letter_offset = -1.5, vertical_letter_offset = '3px', underline_offset = 1.5, underline_thickness = '2px', strikeout_thickness = '3px' } }",&cfg));
    int w=11,h=24;
    glyph_placement p;
    CHECK(font_measure(&cfg.face_sizes,(termole_zoom){0},96,20,&w,&h,18,2,1,&p));
    CHECK(w==14 && h==32 && p.dx==-2 && p.dy==3 && p.underline==p.baseline+2 &&
          p.underline_height==2 && p.strike_height==3);
    termole_font font={.width=w,.height=h,.foreground=0xffffff,.glyph=record,.placement=p};
    termole_cell cells[4]={{.foreground_is_default=1,.attributes=TERMOLE_CELL_UNDERLINE|TERMOLE_CELL_STRIKETHROUGH}};
    termole_frame frame={.columns=2,.rows=2,.cells=cells};
    uint32_t pixels[28*64];
    CHECK(termole_render(pixels,28,64,&font,&frame,false));
    for (int y=0;y<64;++y) for (int x=0;x<28;++x) {
        bool ink=x<14 && ((y>=p.underline && y<p.underline+2) || (y>=p.strike && y<p.strike+3));
        CHECK(pixels[y*28+x]==(ink ? 0xffffff : 0));
    }
    termole_zoom zoom={.factor=1.5};
    CHECK(font_measure(&cfg.face_sizes,zoom,144,45,&w,&h,20,2,1,&p));
    CHECK(h==48 && p.dx==-3 && p.dy==3);
    layout->spacing.size=-200;
    layout->underline_offset.size=400;
    CHECK(font_measure(&cfg.face_sizes,zoom,144,45,&w,&h,20,2,1,&p) && w==1 && p.underline==46);
    layout->line_height.size=32767;
    CHECK(!font_measure(&cfg.face_sizes,zoom,144,45,&w,&h,20,2,1,&p));
    CHECK(config_lua_text("return { main = { line_height = '40px', underline_offset = '1px', underline_thickness = '6px' } }",&cfg));
    int cw=10,ch=20;
    CHECK(font_measure(&cfg.face_sizes,(termole_zoom){0},96,16,&cw,&ch,14,3,2,&font.placement));
    CHECK(font.placement.underline_height==6 && font.placement.baseline==24);
    font.width=cw;
    font.height=ch;
    cells[0].attributes=0;
    frame.cursor_visible=true;
    frame.columns=frame.rows=1;
    const int thickness[]={0,3,20,3};
    for (int i=0;i<4;++i) {
        frame.cursor_code=i==3 ? 6 : 4;
        font.style.beam=3;
        font.style.underline_thickness=(float)thickness[i];
        CHECK(termole_render(pixels,cw,ch,&font,&frame,true));
        int size=i ? thickness[i] : 2;
        int start=i==2 ? 20 : 25+size;
        for (int y=0;y<ch;++y) for (int x=0;x<cw;++x) {
            bool ink=i==3 ? x<3 : y>=start && y<start+size;
            CHECK(pixels[y*cw+x]==(ink ? 0xffffff : 0));
        }
    }
    return 0;
}

static int live_intensity(void)
{
    static const char colors[]="\033]4;1;rgb:64/28/14;9;rgb:f0/3c/1e\a";
    static const char data[]="\033[2;31mA\033[91mB\033[38;2;100;40;20mC\033[38;2;80;120;160mD"
        "\033[22;1;31mE\033[38;2;80;120;160mF\033[22mG\033[7;2;41mH";
    static const uint32_t expected[]={0x2a1e0b,0x642814,0x2a1e0b,0x283c50,
                                      0xf03c1e,0x5078a0,0x5078a0,0x2a1e0b};
    termole_vt *vt=NULL;
    CHECK(termole_vt_create(40,3,&vt)==TERMOLE_CORE_OK);
    CHECK(termole_vt_feed(vt,data,sizeof data-1)==TERMOLE_CORE_OK);
    startup_config cfg;
    CHECK(config_lua_text("return { main = { bold_text_in_bright = 'palette-based' }, colors = { regular1 = '642814', bright1 = 'f03c1e', dim1 = '2a1e0b' }, tweak = { dim_amount = 2 } }",&cfg));
    termole_font font={2,2,0xffffff,0,NULL,mask};
    const termole_frame *frame;
    uint32_t pixels[80*6];
    for (int pass=0;pass<3;++pass) {
        if (pass==1) {
            cfg.style.palette[1]=0x010203;
            cfg.style.palette[9]=0x040506;
            for (size_t i=0;i<sizeof colors-1;++i)
                CHECK(termole_vt_feed(vt,colors+i,1)==TERMOLE_CORE_OK);
        }
        if (pass==2) {
            const char reset[]="\033]104\a";
            CHECK(termole_vt_feed(vt,reset,sizeof reset-1)==TERMOLE_CORE_OK);
        }
        CHECK(termole_vt_frame(vt,&frame)==TERMOLE_CORE_OK);
        font.style=cfg.style;
        CHECK(termole_render(pixels,80,6,&font,frame,false));
        if (pass==2) {
            CHECK(pixels[2]==0x010203 && pixels[4]==0x32140a && pixels[8]==0x040506);
            break;
        }
        for (unsigned i=0;i<8;++i) {
            if (pixels[2*i]!=expected[i])
                fprintf(stderr,"intensity pass %d cell %u: %06x expected %06x\n",pass,i,pixels[2*i],expected[i]);
            CHECK(pixels[2*i]==expected[i]);
        }
        CHECK((frame->cells[5].attributes&TERMOLE_CELL_BOLD) && !(frame->cells[6].attributes&TERMOLE_CELL_BOLD));
        font.style.dim_mask=0;
        font.style.dim_white=1;
        font.style.bold_bright=1;
        font.style.bold_amount=2;
        CHECK(termole_render(pixels,80,6,&font,frame,false));
        CHECK(pixels[6]==0xa7bbcf && pixels[10]==pixels[6] && pixels[12]==0x5078a0);
    }
    termole_vt_free(vt);
    return 0;
}

static int grid_splits(void)
{
    const char input[]="\033[38:5:123m\033[48:2::18:52:86mA\033[38:2::18:52:86m\033[48:5:123mB";
    const termole_frame *frame;
    termole_vt *vt=NULL;
    for (size_t i=0;i<sizeof input;++i) {
        CHECK(termole_vt_create(12,2,&vt)==TERMOLE_CORE_OK);
        CHECK(termole_vt_feed(vt,input,i)==TERMOLE_CORE_OK);
        CHECK(termole_vt_feed(vt,input+i,sizeof input-1-i)==TERMOLE_CORE_OK);
        CHECK(termole_vt_frame(vt,&frame)==TERMOLE_CORE_OK);
        CHECK(frame->cells[0].foreground==0x87ffff && frame->cells[0].background==0x123456);
        CHECK(frame->cells[1].foreground==0x123456 && frame->cells[1].background==0x87ffff);
        termole_vt_free(vt);
    }
    CHECK(termole_vt_create(12,2,&vt)==TERMOLE_CORE_OK);
    const char stream[]="old\r\033[K\033[31m终端\033[0m";
    for (size_t i=0;i<sizeof stream-1;++i) CHECK(termole_vt_feed(vt,stream+i,1)==TERMOLE_CORE_OK);
    char text[64];
    CHECK(termole_vt_text(vt,text,sizeof text,NULL)==TERMOLE_CORE_OK && !strcmp(text,"终端"));
    CHECK(termole_vt_frame(vt,&frame)==TERMOLE_CORE_OK && frame->cursor_column==4 && !frame->cursor_row);
    CHECK(termole_vt_feed(vt,"\033[?25l",6)==TERMOLE_CORE_OK);
    CHECK(termole_vt_frame(vt,&frame)==TERMOLE_CORE_OK && !frame->cursor_visible);
    termole_vt_free(vt);
    return 0;
}

static int recolor_blocks(void)
{
    const char input[]="\033[?25l\033[31m█\033[1m█\033[38;2;16;32;48m█\033[38;2;1;3;5m█";
    const char settings[]=
        "return { colors_dark = { regular1 = '102030', bright1 = '506070' }, colors_light = { regular1 = '204060', bright1 = '80a0c0' }, key_bindings = { color_theme_switch_dark = 'F6', color_theme_switch_light = 'F7', color_theme_toggle = 'F8' } }";
    const uint32_t expected[][4]={
        {0x102030,0x102030,0x102030,0x010305},
        {0x204060,0x80a0c0,0x102030,0x010305},
        {0x102030,0x506070,0x506070,0x010305},
        {0x102030,0x878f97,0x878f97,0x808182}
    };
    const int steps[]={0,1,2,2,1,1,2,1,2,3};
    const int keys[]={117,117,118,118,119,119,117};
    termole_vt *vt;
    CHECK(termole_vt_create(8,2,&vt)==TERMOLE_CORE_OK);
    CHECK(termole_vt_feed(vt,input,sizeof input-1)==TERMOLE_CORE_OK);
    const termole_frame *frame;
    CHECK(termole_vt_frame(vt,&frame)==TERMOLE_CORE_OK);
    startup_config cfg={0};
    termole_font font={2,2,0xffffff,0,NULL,solid_block};
    uint32_t pixels[16*4];
    char source[512];
    for (int i=0;i<10;++i) {
        if (i==0 || i==1 || i==9) {
            const char *main=i==0 ? "return { main = { initial_color_theme = 'dark' } }" :
                i==1 ? "return { main = { initial_color_theme = 'light', bold_text_in_bright = 'palette-based' } }" :
                "return { main = { initial_color_theme = 'dark', bold_text_in_bright = true }, tweak = { bold_text_in_bright_amount = 2 } }";
            snprintf(source,sizeof source,"%.*s, %s",(int)strlen(main)-1,main,settings+9);
            CHECK(config_lua_text(source,&cfg));
        } else CHECK(config_theme_action(&cfg,termole_shortcut(&cfg.shortcuts,keys[i-2],0)));
        font.style=cfg.style;
        CHECK(termole_render(pixels,16,4,&font,frame,false));
        for (int x=0;x<4;++x) {
            uint32_t actual=pixels[16+2*x+1],want=expected[steps[i]][x];
            if (actual!=want) fprintf(stderr,"theme step %d block %d: %06x expected %06x\n",i,x,actual,want);
            CHECK(actual==want);
        }
    }
    termole_vt_free(vt);
    return 0;
}

static int reverse_and_cursor(void)
{
    termole_vt *vt;
    CHECK(termole_vt_create(8,2,&vt)==TERMOLE_CORE_OK);
    termole_font font={12,24,0xff0000,0x0000ff,NULL,record};
    termole_vt_set_colors(vt,(termole_color_defaults){NULL,font.foreground,font.background});
    const termole_frame *frame;
    uint32_t pixels[96*48];
    const char start[]="\033[?25l\033[48;2;0;255;0m \033[0m";
    CHECK(termole_vt_feed(vt,start,sizeof start-1)==TERMOLE_CORE_OK);
    for (int split=0;split<2;++split) for (int i=0;i<3;++i) {
        const char *seq=i==1 ? "\033[?5h" : "\033[?5l";
        for (size_t j=0;j<5;j+=split ? 1 : 5)
            CHECK(termole_vt_feed(vt,seq+j,split ? 1 : 5)==TERMOLE_CORE_OK);
        CHECK(termole_vt_frame(vt,&frame)==TERMOLE_CORE_OK);
        CHECK(termole_render(pixels,96,48,&font,frame,true));
        CHECK(pixels[6]==0x00ff00 && pixels[42]==(i==1 ? 0xff0000 : 0x0000ff));
    }
    const char osc[]="\033[?5h\033]10;#123456\a";
    CHECK(termole_vt_feed(vt,osc,sizeof osc-1)==TERMOLE_CORE_OK);
    CHECK(termole_vt_frame(vt,&frame)==TERMOLE_CORE_OK);
    CHECK(termole_render(pixels,96,48,&font,frame,true) && pixels[42]==0x123456);
    CHECK(termole_vt_feed(vt,"\033c",2)==TERMOLE_CORE_OK);
    termole_vt_set_cursor_default(vt,8);
    font.style.has_cursor=1;
    font.style.cursor_color=0xff0000;
    font.style.beam=1;
    font.style.underline_thickness=2;
    const char *seq[]={"\033[1 q","\033[6 q","\033[4 q","\033c\033[2 q","\033[2 q"};
    const int code[]={7,6,4,8,2};
    for (int i=0;i<5;++i) {
        if (i==4) termole_vt_set_cursor_default(vt,2);
        CHECK(termole_vt_feed(vt,seq[i],strlen(seq[i]))==TERMOLE_CORE_OK);
        CHECK(termole_vt_frame(vt,&frame)==TERMOLE_CORE_OK && frame->cursor_code==code[i]);
        CHECK(termole_render(pixels,96,48,&font,frame,true));
        CHECK((pixels[12*96+6]==0xff0000)==(code[i]==2));
        CHECK((pixels[12*96]==0xff0000)==(code[i]!=4));
        CHECK((pixels[23*96+6]==0xff0000)==(code[i]!=6));
    }
    termole_vt_free(vt);
    return 0;
}

static int theme_defaults(void)
{
    termole_vt *vt;
    CHECK(termole_vt_create(10,2,&vt)==TERMOLE_CORE_OK);
    const char input[]="A\033[48;2;22;66;88mB\033[K\033[?25l";
    CHECK(termole_vt_feed(vt,input,sizeof input-1)==TERMOLE_CORE_OK);
    const termole_frame *frame;
    CHECK(termole_vt_frame(vt,&frame)==TERMOLE_CORE_OK);
    CHECK(frame->cells[0].background_is_default);
    for (int i=1;i<10;i++) {
        CHECK(!frame->cells[i].background_is_default);
        CHECK(frame->cells[i].background==0x164258);
    }
    termole_font base={4,4,0xabcdef,0x164258,NULL,mask}, changed=base;
    uint32_t original[40*8], pixels[40*8];
    CHECK(termole_render(original,40,8,&base,frame,false));
    CHECK(original[0]==base.foreground && original[2]==base.background);
    changed.foreground=0;
    changed.background=0xffffff;
    CHECK(termole_render(pixels,40,8,&changed,frame,false));
    CHECK(pixels[0]==0 && pixels[2]==0xffffff && pixels[4]==0);
    for (int i=1;i<10;i++) CHECK(pixels[i*4+2]==base.background);
    CHECK(termole_render(pixels,40,8,&base,frame,false));
    CHECK(!memcmp(pixels,original,sizeof pixels));
    termole_vt_free(vt);
    return 0;
}

static const uint32_t *overhang_mask(void *context,const termole_cell *cell)
{
    (void)context;
    static const uint32_t left[]={0,0,255,255},right[]={0,255,0,0};
    return cell->codepoints[0]=='L' ? left : right;
}

static int overhang(void)
{
    termole_cell cells[3]={
        {.width=1,.foreground=0xff0000,.codepoints={'L'},.codepoint_count=1},
        {.width=1,.foreground=0x00ff00,.codepoints={'R'},.codepoint_count=1},
        {.width=1}
    };
    termole_frame frame={.columns=3,.rows=1,.cells=cells,.cursor_column=1};
    termole_font font={.width=2,.height=1,.glyph=overhang_mask};
    uint32_t p[6];
    CHECK(termole_render(p,6,1,&font,&frame,false));
    CHECK(p[2]==0xff0000 && p[3]==0x00ff00 && !p[4] && !p[5]);
    cells[1].codepoint_count=0;
    cells[1].selected=1;
    CHECK(termole_render(p,6,1,&font,&frame,false) && p[2]==0x265b98 && p[3]==0x265b98);
    cells[1].selected=0;
    cells[1].background=0x115599;
    CHECK(termole_render(p,6,1,&font,&frame,false) && p[2]==0x115599 && p[3]==0x115599);
    cells[1].background=0;
    frame.cursor_visible=1;
    frame.cursor_code=2;
    CHECK(termole_render(p,6,1,&font,&frame,true) && p[2]==0x00ff00 && p[3]==0x00ff00);
    frame.cursor_visible=0;
    font.placement.clip_glyphs=true;
    CHECK(termole_render(p,6,1,&font,&frame,true) && !p[2] && !p[3]);
    font.placement.clip_glyphs=false;
    p[3]=0x123456;
    CHECK(termole_render(p,3,1,&font,&frame,true) && p[2]==0xff0000 && p[3]==0x123456);
    return 0;
}

static int opacity(void)
{
    termole_cell cells[4]={0};
    for (int i=0;i<4;i++) {
        cells[i].width=1;
        cells[i].background_is_default=i==0 || i==3;
        cells[i].background=i==2 ? 0xff0000 : 0x204060;
        cells[i].foreground_is_default=1;
    }
    cells[3].codepoint_count=1;
    cells[3].codepoints[0]='X';
    termole_frame frame={.columns=4,.rows=1,.cells=cells};
    termole_font font={2,4,0xffffff,0x204060,NULL,mask};
    background_effect acrylic={.alpha=0.5f,.specified=true,.blur=true};
    CHECK(background_blur(acrylic,NULL,true) && !background_blur(acrylic,NULL,false));
    acrylic.specified=false;
    CHECK(!background_blur(acrylic,NULL,true));
    acrylic.specified=true;
    acrylic.blur=false;
    CHECK(!background_blur(acrylic,NULL,true));
    font.argb=true;
    font.effect=(background_effect){.specified=true,.alpha=0.5f};
    font.style.pad_x=1;
    uint32_t p[40];
    render_cache cache={0};
    CHECK(render_cached(&cache,p,10,4,&font,&frame,true));
    CHECK(p[0]==0x80102030 && p[1]==p[0] && p[3]==0xff204060 && p[5]==0xffff0000);
    CHECK(p[7]==0xffffffff && p[8]==0xc0889098);
    font.effect.mode=ALPHA_MATCHING;
    CHECK(render_cached(&cache,p,10,4,&font,&frame,true));
    CHECK(p[3]==p[0] && p[5]==0xffff0000);
    font.effect.mode=ALPHA_ALL;
    CHECK(render_cached(&cache,p,10,4,&font,&frame,true));
    CHECK(p[5]==0x80800000);
    cells[2].attributes=TERMOLE_CELL_INVERSE;
    CHECK(render_cached(&cache,p,10,4,&font,&frame,true));
    CHECK(p[5]==0xffffffff);
    cells[2].foreground_is_default=0;
    cells[2].foreground=font.background;
    font.effect.mode=ALPHA_MATCHING;
    CHECK(render_cached(&cache,p,10,4,&font,&frame,true));
    CHECK(p[5]==0xff204060);
    cells[2].attributes=0;
    cells[2].foreground_is_default=1;
    font.effect.mode=ALPHA_ALL;
    frame.colors.has_alpha=1;
    frame.colors.background_alpha=0;
    CHECK(render_cached(&cache,p,10,4,&font,&frame,true));
    CHECK(!p[0] && !p[5] && p[7]==0xffffffff && p[8]==0x80808080);
    cells[1].selected=1;
    frame.cursor_visible=1;
    font.style.cursor_shape=3;
    CHECK(render_cached(&cache,p,10,4,&font,&frame,true));
    CHECK(p[1]==0xffffffff && p[3]==0xff265b98);
    render_cache_reset(&cache);
    return 0;
}

static int caption_search(void)
{
    // A 144 DPI window with a 20 DIP caption and 2 DIP frame.
    enum { width=180, height=84, start=33 };
    uint32_t image[height*width];
    for (int i=0;i<height*width;i++) image[i]=0x2a0000;
    termole_find find={.active=true,.query="Find ",.length=5,.cursor=5};
    find.hit.total=1;
    termole_cell cells[2]={0};
    termole_frame frame={.cells=cells,.columns=1,.rows=2,.find=&find};
    search_caret anchor={0};
    termole_font font={.width=8,.height=16,.glyph=record,.foreground=0xffffff,
        .style={.pad_x=11,.pad_y=8,.has_search_colors={1},.search_bg={0x00ff00}},
        .border={.width=3,.color=0xff112233,.open_top=true},.search_anchor=&anchor};
    uint32_t *canvas=image+start*width;
    cells[1].selected=1;
    CHECK(termole_render(canvas,width,height-start,&font,&frame,true));
    CHECK(anchor.visible && anchor.y==4 && anchor.x==3+4+9*8);
    CHECK(image[start*width+175]==0x00ff00 && image[(start-1)*width+175]==0x2a0000);
    CHECK(image[start*width+177]==0x112233);
    cells[1].selected=0;
    CHECK(termole_render(canvas,width,height-start,&font,&frame,true));
    CHECK(anchor.visible && anchor.y==28 && image[80*width+175]==0x00ff00);
    CHECK(image[81*width+175]==0x112233 && image[start*width+175]==0);
    CHECK(termole_render(canvas,width,36-start,&font,&frame,true));
    CHECK(!anchor.visible && canvas[175]==0x112233);
    font.border.open_top=false;
    cells[1].selected=1;
    CHECK(termole_render(canvas,width,height-start,&font,&frame,true));
    CHECK(anchor.visible && anchor.y==7 && canvas[175]==0x112233 && canvas[3*width+175]==0x00ff00);
    CHECK(termole_render(canvas,6,height-start,&font,&frame,true) && !anchor.visible);
    find.length=find.cursor=0;
    for (int i=0;i<40;i++) {
        memcpy(find.query+find.length,"中文🦀",10);
        find.length+=10;
    }
    find.cursor=find.length;
    memcpy(find.query+find.length,"tail",4);
    find.length+=4;
    cells[1].selected=0;
    CHECK(termole_render(canvas,width,height-start,&font,&frame,true));
    CHECK(anchor.visible && anchor.x>=3 && anchor.x<width-3 && anchor.y>3);
    CHECK(canvas[anchor.y*width+anchor.x]==0);
    frame.find=NULL;
    CHECK(termole_render(canvas,width,height-start,&font,&frame,true) && !anchor.visible);
    return 0;
}

static int client_border(void)
{
    startup_config cfg;
    CHECK(config_lua_text("return { csd = { border_width = 2, border_color = 'ff0000', hide_when_maximized = true }, main = { pad = '2x4' } }",&cfg));
    grid_layout p;
    CHECK(grid_scale(cfg.layout,144,&p) && p.border.width==3);
    termole_font font={.width=2,.height=4,.glyph=mask};
    termole_cell cells[3]={0};
    termole_frame frame={.columns=1,.rows=3,.cells=cells};
    uint32_t pixels[96*72];
    render_cache cache={0};
    for (int mode=0;mode<4;mode++) {
        int b=mode==1 || mode==2 ? 0 : 3;
        grid_align(p,&font.style,96,72,2,4,mode==1,mode==2);
        font.border=grid_active(p,mode==1,mode==2).border;
        CHECK(font.style.pad_x==3+b && font.style.pad_y==6+b);
        CHECK(render_cached(&cache,pixels,96,72,&font,&frame,false));
        cells[1].foreground^=1;
        CHECK(render_cached(&cache,pixels,96,72,&font,&frame,false));
        CHECK(cache.bottom-cache.top==4);
        for (int y=0;y<72;y++) for (int x=0;x<96;x++) {
            bool edge=x<b || x+b>=96 || y<b || y+b>=72;
            CHECK((pixels[y*96+x]&0xffffffu)==(edge ? 0xff0000u : 0));
        }
    }
    render_cache_reset(&cache);
    CHECK(config_lua_text("return { csd = { preferred = 'none', border_width = 32767 } }",&cfg));
    CHECK(grid_scale(cfg.layout,144,&p) && !p.border.width);
    CHECK(config_lua_text("return { main = { pad = '0x0' }, csd = { preferred = 'client', border_width = 32767 } }",&cfg));
    CHECK(!grid_scale(cfg.layout,144,&p));
    CHECK(!config_lua_text("return { csd = { border_width = 1.5 } }",&cfg));
    CHECK(!config_lua_text("return { csd = { border_width = -1 } }",&cfg));
    CHECK(!config_lua_text("return { csd = { border_width = 32768 } }",&cfg));
    CHECK(!config_lua_text("return { csd = { border_width = '1' } }",&cfg));
    return 0;
}

static int prompt_pixels(void)
{
    termole_vt *vt;
    CHECK(termole_vt_create_with_history(56,12,100,&vt)==TERMOLE_CORE_OK);
    const char input[]="history\r\nfirst\r\nsecond\r\nthird\r\nfourth\r\nfifth\r\nsixth\r\nseventh\r\neighth\r\nninth\r\ntenth\r\nlast\r\n";
    CHECK(termole_vt_feed(vt,input,sizeof input-1)==TERMOLE_CORE_OK);
    char before[256],after[256];
    size_t n,m;
    CHECK(termole_vt_history_text(vt,before,sizeof before,&n)==TERMOLE_CORE_OK && n>=7);
    termole_font font={2,4,0xffffff,0,NULL,mask};
    termole_style *s=&font.style;
    s->has_indicator_colors=s->has_search_colors[0]=1;
    s->indicator_fg=s->search_fg[0]=0xffffff;
    s->indicator_bg=0x0a821e;
    s->search_bg[0]=0xdc1428;
    uint32_t pixels[112*48];
    termole_cell cells[56*12];
    for (int preview=0;preview<2;preview++) {
        const termole_frame *live;
        CHECK(termole_vt_frame(vt,&live)==TERMOLE_CORE_OK);
        termole_frame frame=*live;
        memcpy(cells,live->cells,sizeof cells);
        frame.cells=cells;
        char *msg=preview ? "first line\nsecond line" : "Send clipboard text to the running program?";
        paste_prompt p={.text=msg,.size=strlen(msg),.osc52_target=preview ? 0 : 'c'};
        paste_draw(&p,&frame,s);
        CHECK(p.width==(preview ? 21 : 56) && p.row==(preview ? 8 : 11));
        CHECK(termole_render(pixels,112,48,&font,&frame,false));
        int top=preview ? 8 : 44,left=(56-p.width)/2*2;
        CHECK(pixels[top*112+left]==s->indicator_bg);
        CHECK(pixels[(p.row*4+3)*112+p.left*2]==s->search_bg[0]);
        if (preview) {
            for (int y=top;y<top+32;y++) {
                CHECK(pixels[y*112+left]==s->indicator_bg);
                CHECK(pixels[y*112+left+2*p.width-1]==s->indicator_bg);
            }
        }
        int ink=0;
        for (int x=left+2;x<left+20;x++)
            ink+=pixels[(top+4*preview)*112+x]==s->indicator_fg;
        CHECK(ink>0);
        p.accept=true;
        paste_draw(&p,&frame,s);
        CHECK(termole_render(pixels,112,48,&font,&frame,false));
        CHECK(pixels[(p.row*4+3)*112+(p.left+p.button+1)*2]==s->search_bg[0]);
    }
    CHECK(termole_vt_history_text(vt,after,sizeof after,&m)==TERMOLE_CORE_OK &&
          n==m && !memcmp(before,after,n));
    termole_vt_free(vt);
    return 0;
}

static int repeated_rows(void)
{
    enum { columns=5, rows=6, width=23, height=34 };
    uint32_t actual[width*height],reference[width*height];
    termole_cell cells[rows*columns]={0};
    termole_font font={.width=4,.height=5,.glyph=mask,.foreground=0xffffff,
        .style={.pad_x=2,.pad_y=2,.has_cursor=1,.cursor_color=0xabcdef}};
    termole_frame frame={.cells=cells,.columns=columns,.rows=rows,.cursor_column=1};
    for (int i=0;i<columns*rows;i++)
        cells[i]=(termole_cell){.width=1,.foreground=0xffffff,.background=0x304050,
            .codepoints={'A'+i%columns},.codepoint_count=1,.attributes=TERMOLE_CELL_UNDERLINE};
    font.glyph=record;
    glyph_count=0;
    CHECK(termole_render(actual,width,height,&font,&frame,true));
    CHECK(glyph_count==columns);
    font.glyph=mask;
    font.border.width=1;
    font.border.color=0x112233;
    for (int cursor=-1;cursor<rows;cursor++) for (int crop=0;crop<5;crop++) {
        frame.cursor_visible=cursor>=0;
        frame.cursor_row=cursor<0 ? 0 : cursor;
        cells[3*columns+2].selected=crop%2;
        CHECK(termole_render(actual,width,height-crop,&font,&frame,true));
        // Without UNDERLINE_RGB or UNDERLINE_INDEX these bytes are ignored
        // by the rasterizer but make every row distinct for comparison.
        for (int i=0;i<rows;i++) cells[i*columns].underline_red=i;
        CHECK(termole_render(reference,width,height-crop,&font,&frame,true));
        CHECK(!memcmp(actual,reference,width*(height-crop)*sizeof *actual));
        for (int i=0;i<rows;i++) cells[i*columns].underline_red=0;
    }
    return 0;
}

int software_test(int argc,char **argv)
{
    CHECK(!repeated_rows());
    CHECK(!prompt_pixels());
    CHECK(!caption_search());
    CHECK(!client_border());
    CHECK(!opacity());
    CHECK(!overhang());
    CHECK(!geometry());
    CHECK(!boxes());
    CHECK(!frame_timer());
    CHECK(!short_rows());
    CHECK(!grid_splits());
    CHECK(!live_intensity());
    CHECK(!recolor_blocks());
    CHECK(!reverse_and_cursor());
    CHECK(!theme_defaults());
    CHECK(!overlay_palette());
    CHECK(!wide_label_suffix());
    CHECK(!url_styles());
    {
        termole_cell cell={.width=1,.background_is_default=1};
        termole_font font={2,2,0xffffff,0,NULL,record};
        font.style.pad_x=font.style.pad_y=1;
        termole_frame frame={.columns=1,.rows=1,.cells=&cell,.flash_argb=0x40ff8800};
        uint32_t surface[16];
        CHECK(termole_render(surface,4,4,&font,&frame,true));
        for (int i=0;i<16;++i) CHECK(surface[i]==0x402200);
        frame.flash_argb=0;
        CHECK(termole_render(surface,4,4,&font,&frame,true));
        for (int i=0;i<16;++i) CHECK(surface[i]==0);
    }
    CHECK(decorations()==0);
    CHECK(unicode_input_test()==0);
    CHECK(query_box_test()==0);
    CHECK(scroll_indicator()==0);
    cursor_timer timer={0};
    termole_frame sample={.cursor_visible=1,.cursor_code=5};
    CHECK(cursor_pixels(1.5f,true,192)==4 && cursor_pixels(3,false,192)==3);
    CHECK(cursor_pixels(1,false,192)==1 && cursor_pixels(1.5f,true,0)==2);
    termole_style style={.blink_ms=600};
    CHECK(!cursor_update(&timer,&sample,&style,true,100));
    CHECK(!cursor_update(&timer,&sample,&style,true,699));
    CHECK(cursor_update(&timer,&sample,&style,true,700) && timer.hidden);
    ++sample.serial;
    CHECK(!cursor_update(&timer,&sample,&style,true,701) && timer.hidden);
    ++sample.output_serial;
    CHECK(cursor_update(&timer,&sample,&style,true,702) && !timer.hidden);
    CHECK(cursor_update(&timer,&sample,&style,true,1302) && timer.hidden);
    CHECK(cursor_update(&timer,&sample,&style,false,1303) && !timer.hidden);
    termole_font font = {2, 4, 0xffffff, 0, NULL, mask};
    termole_cell cells[3] = {
        {.codepoints = {'A'}, .codepoint_count = 1, .width = 2, .foreground = 0xff0000},
        {.continuation = 1},
        {.codepoints = {'B'}, .codepoint_count = 1, .width = 1, .foreground = 0x123456,
         .attributes = TERMOLE_CELL_INVERSE | TERMOLE_CELL_INVISIBLE}
    };
    termole_frame frame = {.columns = 3, .rows = 1, .cells = cells};
    uint32_t pixels[26] = {0};
    pixels[20] = 0xcafe;
    CHECK(termole_render(pixels, 5, 4, &font, &frame, false));
    CHECK(pixels[0] == 0xff0000 && pixels[1] == 0x800000 && pixels[2] == 0);
    CHECK(pixels[3] == 0xff0000 && pixels[4] == 0x123456);
    CHECK(pixels[19] == 0x123456 && pixels[20] == 0xcafe);
    termole_font lcd=font;
    lcd.glyph=lcd_mask;
    lcd.rgb_coverage=true;
    cells[0].foreground=0xffffff;
    cells[0].background=0x204060;
    CHECK(termole_render(pixels,5,4,&lcd,&frame,false));
    CHECK(pixels[0]==0xffa060 && pixels[1]==0x20a0ff);
    CHECK(pixels[2]==0xff4060 && pixels[3]==0x2040ff);
    lcd.placement.gamma_correct=true;
    cells[0].background=0;
    CHECK(termole_render(pixels,5,4,&lcd,&frame,false));
    CHECK(pixels[0]==0xffbc00 && pixels[1]==0x00bcff);
    lcd.rgb_coverage=false;
    lcd.glyph=mask;
    CHECK(termole_render(pixels,5,4,&lcd,&frame,false) && pixels[1]==0xbcbcbc);
    cells[0].foreground=0;
    cells[0].background=0xffffff;
    CHECK(termole_render(pixels,5,4,&lcd,&frame,false) && pixels[1]==0xbbbbbb);
    cells[0].foreground=0x101010;
    cells[0].background=0xc8c8c8;
    CHECK(termole_render(pixels,5,4,&lcd,&frame,false) && pixels[0]==0x101010 && pixels[2]==0xc8c8c8);
    lcd.argb=true;
    lcd.effect=(background_effect){.specified=true,.mode=ALPHA_ALL,.alpha=0};
    cells[0].foreground=0xffffff;
    CHECK(termole_render(pixels,5,4,&lcd,&frame,false) && !pixels[2] && pixels[1]==0x80808080);
    lcd.effect.alpha=0.5f;
    cells[0].background=0;
    CHECK(termole_render(pixels,5,4,&lcd,&frame,false) && pixels[1]==0xc0a0a0a0);
    cells[0].foreground=cells[0].background=0x808080;
    CHECK(termole_render(pixels,5,4,&lcd,&frame,false) && pixels[1]==0xc0606060);
    lcd.color_glyph=edge_color;
    cells[0].background=0;
    CHECK(termole_render(pixels,5,4,&lcd,&frame,false) && pixels[0]==0xc0a05000);
    lcd.argb=false;
    CHECK(termole_render(pixels,5,4,&lcd,&frame,false));
    CHECK(pixels[0]==0xbc5d00 && pixels[1]==0x010203 && !pixels[2]);
    cells[0].foreground=0;
    cells[0].background=0x0000ff;
    lcd.color_glyph=color;
    CHECK(termole_render(pixels,5,4,&lcd,&frame,false));
    CHECK(pixels[0]==0xbc00bb && pixels[1]==0x112233 && pixels[2]==0x0000ff);
    cells[0].foreground=0xff0000;
    cells[0].background=0;
    font.style.dim_amount=1.5f;
    text_timer text={0};
    cells[0].attributes = TERMOLE_CELL_BLINK;
    CHECK(!text_update(&text,&frame,font.style.dim_amount,true,10) && text.active);
    CHECK(!text_update(&text,&frame,font.style.dim_amount,false,509));
    ++frame.output_serial;
    CHECK(text_update(&text,&frame,font.style.dim_amount,true,510) && text.dim);
    frame.text_dim = text.dim;
    CHECK(termole_render(pixels,6,4,&font,&frame,true) && pixels[0]==0xaa0000);
    cells[0].attributes |= TERMOLE_CELL_INVISIBLE;
    CHECK(text_update(&text,&frame,font.style.dim_amount,true,520) && !text.active && !text.dim);
    cells[0].codepoints[0]=' ';
    cells[0].attributes = TERMOLE_CELL_BLINK;
    CHECK(!viewport_blinks(&frame));
    cells[0].attributes |= TERMOLE_CELL_STRIKETHROUGH;
    CHECK(viewport_blinks(&frame));
    CHECK(!text_update(&text,&frame,0,true,550) && !text.active);
    CHECK(!text_update(&text,&frame,1,true,600) && !text.active);
    CHECK(!text_update(&text,&frame,2,true,650) && text.active);
    CHECK(text_update(&text,&frame,2,false,1150) && text.dim);
    CHECK(text_update(&text,&frame,0,true,1151) && !text.active && !text.dim);
    CHECK(termole_render(pixels,6,4,&font,&frame,true) && pixels[12]==0xaa0000);
    cells[0].codepoints[0]='A';
    font.style.dim_amount=2;
    cells[0].foreground=0x78a0c8;
    CHECK(termole_render(pixels,6,4,&font,&frame,true) && pixels[0]==0x3c5064);
    frame.text_dim=0;
    font.style.bold_bright=2;
    font.style.dim_mask=2;
    font.style.dim_palette[1]=0x331122;
    cells[0].foreground=0xc50f1f;
    cells[0].attributes=TERMOLE_CELL_FAINT;
    CHECK(termole_render(pixels,6,4,&font,&frame,true) && pixels[0]==0x331122);
    cells[0].attributes=TERMOLE_CELL_BOLD;
    CHECK(termole_render(pixels,6,4,&font,&frame,true) && pixels[0]==0xe74856);
    cells[0].foreground=0xff0000;
    cells[0].selected = 1;
    cells[0].attributes = TERMOLE_CELL_UNDERLINE;
    CHECK(termole_render(pixels, 6, 4, &font, &frame, true));
    CHECK(pixels[6] == 0x265b98 && pixels[18] == 0xffffff);
    cells[0].attributes |= TERMOLE_CELL_INVISIBLE | TERMOLE_CELL_OVERLINE;
    CHECK(termole_render(pixels,6,4,&font,&frame,true));
    CHECK(pixels[2]==0xffffff && pixels[18]==0xffffff && pixels[4]==0x123456);
    cells[0].selected=0;
    CHECK(termole_render(pixels,6,4,&font,&frame,true));
    CHECK(pixels[0]==0 && pixels[2]==0 && pixels[18]==0);
    cells[0].selected=1;
    cells[0].attributes=TERMOLE_CELL_UNDERLINE;
    frame.cursor_visible = 1;
    CHECK(termole_render(pixels, 6, 4, &font, &frame, true));
    CHECK(pixels[6] == 0xffffff && pixels[7] == 0x265b98);
    font.style = (termole_style){.pad_x = 1, .pad_y = 1, .palette_mask = {1 << 4},
        .palette = {[4] = 0x61afef}, .cursor_shape = 1, .beam = 1, .has_cursor = 1,
        .cursor_color = 0xffffff};
    uint32_t padded[8 * 6];
    cells[0].foreground_slot = 5;
    cells[0].selected = 0;
    cells[0].attributes = 0;
    CHECK(termole_render(padded, 8, 6, &font, &frame, true));
    CHECK(padded[0] == 0 && padded[9] == 0xffffff && padded[12] == 0x61afef);
    CHECK(padded[33] == 0xffffff && padded[34] == 0 && padded[47] == 0);
    font.style.palette[4] = 0x123456;
    CHECK(termole_render(padded, 8, 6, &font, &frame, false));
    CHECK(padded[9] == 0x123456);
    font.style.unfocused_cursor = 2;
    CHECK(termole_render(padded,8,6,&font,&frame,false));
    CHECK(padded[9]==0xffffff && padded[10]!=0xffffff);
    font.style.unfocused_cursor = 1;
    CHECK(termole_render(padded,8,6,&font,&frame,false));
    CHECK(padded[9]==0xffffff && padded[10]==0xffffff);
    font.style.unfocused_cursor = 0;
    frame.cursor_code = 4;
    CHECK(termole_render(padded,8,6,&font,&frame,true));
    CHECK(padded[9]!=0xffffff && padded[33]==0xffffff);
    font.color_glyph = color;
    cells[0].background = 0x0000ff;
    CHECK(termole_render(padded, 8, 6, &font, &frame, false));
    CHECK(padded[9] == 0x80007f && padded[10] == 0x112233 && padded[11] == 0x0000ff);
    return 0;
}
