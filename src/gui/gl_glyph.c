#define _POSIX_C_SOURCE 200809L
#define GL_GLEXT_PROTOTYPES
#include "gui/gl_glyph.h"
#include "gui/gpu_retry.h"
#include "common/render_trace.h"
#include <GL/glx.h>
#include <stdlib.h>

struct gl_glyph {
    Display *display;
    Window window;
    GLXContext context;
    GLuint program,atlas,instances,vao;
    GLint size;
    unsigned side,epoch,uploaded;
    int width,height;
    const draw_list *source;
};

static const char vertex[]=
    "#version 330 core\n"
    "layout(location=0) in uvec4 rect;"
    "layout(location=1) in uvec4 data;"
    "layout(location=2) in uint mode;"
    "uniform vec2 size;"
    "flat out uvec2 origin; flat out uvec4 tile; flat out uint kind;"
    "void main(){"
    "  uvec2 corner=uvec2(gl_VertexID&1,gl_VertexID>>1);"
    "  vec2 p=vec2(rect.xy+corner*rect.zw)/size;"
    "  gl_Position=vec4(2*p.x-1,1-2*p.y,0,1);"
    "  origin=rect.xy; tile=data; kind=mode;}";

static const char fragment[]=
    "#version 330 core\n"
    "uniform usampler2D atlas; uniform vec2 size;"
    "flat in uvec2 origin; flat in uvec4 tile; flat in uint kind;"
    "out vec4 result;"
    "uvec3 rgb(uint p){return uvec3(p>>16,p>>8,p)&255u;}"
    "void main(){"
    "  uvec3 c=rgb(tile.w); uint clear=tile.w>>24;"
    "  if(kind!=0u){"
    "    uvec2 pos=uvec2(gl_FragCoord.x,size.y-gl_FragCoord.y);"
    "    uint p=texelFetch(atlas,ivec2(tile.xy+pos-origin),0).r;"
    "    uvec3 a=kind==1u ? uvec3(p&255u) : rgb(p);"
    "    c=kind==3u ? rgb(p) : (c*(255u-a)+rgb(tile.z)*a+127u)/255u;"
    "    clear=kind==3u ? p>>24 : (clear*(255u-(kind==1u ? a.r : p>>24))+127u)/255u;"
    "  } result=vec4(vec3(c),255u-clear)/255.0;}";

static bool attach(GLuint program, GLenum type,const char *source)
{
    GLuint shader=glCreateShader(type);
    if (!shader) return false;
    glShaderSource(shader,1,&source,NULL);
    glCompileShader(shader);
    GLint ok=0;
    glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
    if (ok) glAttachShader(program,shader);
    glDeleteShader(shader);
    return ok!=0;
}

void gl_glyph_close(gl_glyph *g)
{
    if (!g) return;
    if (g->context) {
        if (glXGetCurrentContext()==g->context) glXMakeCurrent(g->display,None,NULL);
        // Each window owns an unshared context and all its GL objects.
        glXDestroyContext(g->display,g->context);
    }
    free(g);
}

gl_glyph *gl_glyph_open(Display *d,Window window)
{
    XWindowAttributes a;
    int event,error;
    if (!glXQueryExtension(d,&event,&error) || !XGetWindowAttributes(d,window,&a)) return NULL;
    XVisualInfo match={.visualid=XVisualIDFromVisual(a.visual)};
    int count,db=0,rgba=0;
    XVisualInfo *v=XGetVisualInfo(d,VisualIDMask,&match,&count);
    if (!v) return NULL;
    gl_glyph *g=calloc(1,sizeof(*g));
    if (g && !glXGetConfig(d,v,GLX_DOUBLEBUFFER,&db) && db &&
        !glXGetConfig(d,v,GLX_RGBA,&rgba) && rgba) {
        g->display=d;
        g->window=window;
        g->context=glXCreateContext(d,v,NULL,True);
    }
    XFree(v);
    if (!g || !g->context || !glXMakeCurrent(d,window,g->context)) goto fail;
    GLint major=0,minor=0,ok=0;
    glGetIntegerv(GL_MAJOR_VERSION,&major);
    glGetIntegerv(GL_MINOR_VERSION,&minor);
    if (major<3 || (major==3 && minor<3)) goto fail;
    g->program=glCreateProgram();
    if (!g->program || !attach(g->program,GL_VERTEX_SHADER,vertex) ||
        !attach(g->program,GL_FRAGMENT_SHADER,fragment)) goto fail;
    glLinkProgram(g->program);
    glGetProgramiv(g->program,GL_LINK_STATUS,&ok);
    if (!ok) goto fail;
    glUseProgram(g->program);
    g->size=glGetUniformLocation(g->program,"size");
    glDisable(GL_DITHER);
    glGenTextures(1,&g->atlas);
    glBindTexture(GL_TEXTURE_2D,g->atlas);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glGenVertexArrays(1,&g->vao);
    glBindVertexArray(g->vao);
    glGenBuffers(1,&g->instances);
    glBindBuffer(GL_ARRAY_BUFFER,g->instances);
    for (unsigned i=0;i<3;i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribIPointer(i,i==2 ? 1 : 4,GL_UNSIGNED_INT,sizeof(draw_instance),
                               (void *)(uintptr_t)(i*4*sizeof(uint32_t)));
        glVertexAttribDivisor(i,1);
    }
    if (glGetError()==GL_NO_ERROR) return g;
fail:
    gl_glyph_close(g);
    return NULL;
}

bool gl_glyph_render(gl_glyph *g,const draw_list *list,uint64_t *bytes)
{
    if (!g || !list->valid || glXGetCurrentContext()!=g->context) return false;
    TRACE_TIME(start);
    if (g->width && (g->width!=list->width || g->height!=list->height) && gpu_fault("resize")) return false;
    g->width=list->width;
    g->height=list->height;
    if (g->side!=list->side) {
        if (gpu_fault("atlas")) return false;
        g->side=list->side;
        glTexImage2D(GL_TEXTURE_2D,0,GL_R32UI,g->side,g->side,0,GL_RED_INTEGER,GL_UNSIGNED_INT,NULL);
        g->uploaded=0;
    }
    if (g->source!=list || g->epoch!=list->epoch) {
        g->source=list;
        g->epoch=list->epoch;
        g->uploaded=0;
    }
    *bytes=0;
    glPixelStorei(GL_UNPACK_ROW_LENGTH,list->side);
    for (;g->uploaded<list->used;g->uploaded++) {
        const draw_tile *t=list->tiles+g->uploaded;
        glTexSubImage2D(GL_TEXTURE_2D,0,t->u,t->v,t->width,t->height,GL_RED_INTEGER,GL_UNSIGNED_INT,
                        list->pixels+(size_t)t->v*list->side+t->u);
        *bytes+=(uint64_t)t->width*t->height*4;
    }
    glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
    TRACE_TIME(uploaded);
    TRACE_SPAN("atlas",start,uploaded,*bytes);
    glViewport(0,0,list->width,list->height);
    glUniform2f(g->size,list->width,list->height);
    uint32_t c=list->canvas;
    glClearColor(((c>>16)&255)/255.f,((c>>8)&255)/255.f,(c&255)/255.f,1.f-(c>>24)/255.f);
    glClear(GL_COLOR_BUFFER_BIT);
    if (list->count) {
        glBufferData(GL_ARRAY_BUFFER,list->count*sizeof(draw_instance),list->items,GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP,0,4,list->count);
    }
    TRACE_SPAN("draw",uploaded,render_ticks(),list->count);
    return glGetError()==GL_NO_ERROR;
}

bool gl_glyph_swap(gl_glyph *g)
{
    TRACE_TIME(start);
    if (gpu_fault("context")) glXMakeCurrent(g->display,None,NULL);
    if (glXGetCurrentContext()!=g->context || gpu_fault("present")) return false;
    glXSwapBuffers(g->display,g->window);
    TRACE_SPAN("glswap",start,render_ticks(),0);
    return glGetError()==GL_NO_ERROR;
}
