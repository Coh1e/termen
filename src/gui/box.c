#include "gui/box.h"
#include <math.h>

/* Edges are rounded once in cell coordinates, so complementary pieces share
   one boundary even at odd sizes. All coordinates are local to the cell. */
int box_stroke(int w,int h,unsigned dpi,float factor)
{
    int limit=(w<h ? w : h)/3;
    double pixels=factor*sqrt((double)w*w+(double)h*h)*dpi/72;
    if (limit<1 || !(pixels>=1)) return 1;
    return pixels>=limit ? limit : (int)pixels;
}

static int edge(double x) { return (int)floor(x+0.5); }
static int eighth(int n,int part) { return (n*part+4)/8; }

/* U+2500..257F. Left, right, up, down: absent, light, heavy, double. */
static const char arms[128][5]={
    "1100","2200","0011","0022","1100","2200","0011","0022",
    "1100","2200","0011","0022","0101","0201","0102","0202",
    "1001","2001","1002","2002","0110","0210","0120","0220",
    "1010","2010","1020","2020","0111","0211","0121","0112",
    "0122","0221","0212","0222","1011","2011","1021","1012",
    "1022","2021","2012","2022","1101","2101","1201","2201",
    "1102","2102","1202","2202","1110","2110","1210","2210",
    "1120","2120","1220","2220","1111","2111","1211","2211",
    "1121","1112","1122","2121","1221","2112","1212","2221",
    "2212","2122","1222","2222","1100","2200","0011","0022",
    "3300","0033","0301","0103","0303","3001","1003","3003",
    "0310","0130","0330","3010","1030","3030","0311","0133",
    "0333","3011","1033","3033","3301","1103","3303","3310",
    "1130","3330","3311","1133","3333","0101","1001","1010",
    "0110","0000","0000","0000","1000","0010","0100","0001",
    "2000","0020","0200","0002","1200","0012","2100","0021",
};

static bool lines(unsigned cp,int x,int y,int w,int h,int t)
{
    const char *a=arms[cp-0x2500];
    double cx=(w-t)/2+t*0.5,cy=(h-t)/2+t*0.5;
    if (cp>=0x256d && cp<=0x2570) {
        int radius=(w<h ? w : h)/3;
        double u=(x+0.5-cx)*(a[1]=='0' ? -1 : 1);
        double v=(y+0.5-cy)*(a[3]=='0' ? -1 : 1);
        if (u>=radius) return y>=edge(cy-t*0.5) && y<edge(cy+t*0.5);
        if (v>=radius) return x>=edge(cx-t*0.5) && x<edge(cx+t*0.5);
        return fabs(hypot(radius-u,radius-v)-radius)<=t*0.5;
    }
    if (cp>=0x2571 && cp<=0x2573) {
        double limit=t*hypot(w,h);
        double dx=(2*x+1)*(double)h,dy=(2*y+1)*(double)w;
        return (cp!=0x2571 && fabs(dx-dy)<=limit) ||
               (cp!=0x2572 && fabs(dx+dy-2.0*w*h)<=limit);
    }
    int dashes=cp>=0x2504 && cp<=0x250b ? (cp<0x2508 ? 3 : 4) :
               cp>=0x254c && cp<=0x254f ? 2 : 0;
    if (dashes) {
        bool horizontal=a[0]!='0';
        int along=horizontal ? x : y, across=horizontal ? y : x;
        double axis=horizontal ? cy : cx,half=(cp&1) ? t : t*0.5;
        if (across<edge(axis-half) || across>=edge(axis+half)) return false;
        double step=(double)(horizontal ? w : h)/dashes;
        for (int i=0;i<dashes;++i)
            if (along>=edge((i+0.15)*step) && along<edge((i+0.85)*step)) return true;
        return false;
    }
    for (int i=0;i<4;++i) {
        if (a[i]=='0') continue;
        int cross=i<2 ? 2 : 0;
        int along=i<2 ? x : y,across=i<2 ? y : x;
        double mid=i<2 ? cx : cy,axis=i<2 ? cy : cx;
        double half=a[i]=='2' ? t : t*0.5;
        bool rails=a[i]=='3';
        for (int k=0;k<1+rails;++k) {
            double pos=axis+(rails ? (k ? t : -t) : 0);
            if (across<edge(pos-half) || across>=edge(pos+half)) continue;
            char adjacent=a[cross+k],opposite=a[cross+1-k];
            double join=rails && adjacent=='3' ? -0.5*t :
                adjacent=='3' || opposite=='3' ? 1.5*t :
                adjacent=='2' || opposite=='2' ? t :
                adjacent!='0' || opposite!='0' ? 0.5*t : 0;
            if ((i&1) ? along>=edge(mid-join) : along<edge(mid+join)) return true;
        }
    }
    return false;
}

static bool wedge(unsigned cp,int x,int y,int w,int h)
{
    double v=(y+0.5)/h;
    if (cp>=0x1fb68) {
        int direction=cp%4;
        double span=w*fmin(v,1-v);
        if (cp<0x1fb9a && !(direction&1)) {
            int cut=edge(direction ? w-span : span);
            return (x<cut)==((direction==0)==(cp>=0x1fb6c));
        }
        if (cp<0x1fb9a) span=w*(direction==1 ? v : 1-v);
        bool inside=x>=edge(span) && x<edge(w-span);
        return inside==(cp==0x1fb9a || (cp>=0x1fb6c && cp<0x1fb9a));
    }
    int index=cp-0x1fb3c,shape=index%11;
    bool mirror=index%22>=11,upper=shape>=5;
    if (shape==10) return (x<edge(w*(mirror ? 3*v-1 : 2-3*v)))==(mirror!=(index>=22));
    double depth=(shape%5/2+1)/3.0;
    double length=(shape%5%2 ? w : w*0.5)*fmax(0,1-(upper ? v : 1-v)/depth);
    return (x<edge(mirror ? w-length : length))==(mirror==((index>=22)!=upper));
}

static bool mosaic(unsigned cp,int x,int y,int w,int h)
{
    int rows,bits;
    if (cp<0x2600) {
        static const unsigned char quadrants[]={4,8,1,13,9,7,11,2,6,14};
        bits=quadrants[cp-0x2596];
        rows=2;
    } else if (cp<0x1fb00) {
        /* Octants already encoded in earlier Unicode blocks are omitted. */
        static const unsigned char skip[]={0,1,2,3,5,10,15,20,40,63,64,80,85,90,95,128,160,165,170,175,192,240,245,250,252};
        bits=cp-0x1cd00;
        for (unsigned i=0;i<sizeof skip && bits>=skip[i];++i) ++bits;
        rows=4;
    } else {
        bits=cp-0x1fb00+1;
        bits+=(bits>=21)+(bits>=41);
        rows=3;
    }
    int row=0;
    while (row+1<rows && y>=edge((row+1)*(double)h/rows)) ++row;
    return bits&(1<<(2*row+(x>=(w+1)/2)));
}

static bool block(unsigned cp,int x,int y,int w,int h,int t)
{
    if (cp<0x2580) return lines(cp,x,y,w,h,t);
    if (cp==0x2580) return y<(h+1)/2;
    if (cp<=0x2588) return y>=eighth(h,0x2588-cp);
    if (cp<=0x258f) return x<eighth(w,0x2590-cp);
    if (cp==0x2590) return x>=(w+1)/2;
    if (cp<=0x2593) {
        bool even=!((y/t)&1),check=!((x/t+y/t)&1);
        return cp==0x2591 ? even && check : cp==0x2592 ? check : even || check;
    }
    if (cp==0x2594) return y<eighth(h,1);
    if (cp==0x2595) return x>=eighth(w,7);
    if (cp>=0x2800 && cp<=0x28ff) {
        static const int order[]={0,3,1,4,2,5,6,7};
        int size=(int)fmax(1,floor(fmin(w/2.0,h/4.0)*0.7));
        for (int i=0;i<8;++i) if (cp&(1u<<order[i])) {
            int left=edge(w*(0.25+0.5*(i%2))-size*0.5);
            int top=edge(h*(0.125+0.25*(i/2))-size*0.5);
            if (x>=left && x<left+size && y>=top && y<top+size) return true;
        }
        return false;
    }
    if (cp<0x1fb3c) return mosaic(cp,x,y,w,h);
    if (cp<=0x1fb6f || cp>=0x1fb9a) return wedge(cp,x,y,w,h);
    if (cp<=0x1fb7b) {
        int k=(cp-0x1fb70)%6+1;
        int a=cp<0x1fb76 ? x : y,n=cp<0x1fb76 ? w : h;
        return a>=eighth(n,k) && a<eighth(n,k+1);
    }
    if (cp<=0x1fb81) {
        if (cp<=0x1fb7d && x<eighth(w,1)) return true;
        if (cp>=0x1fb7e && cp<=0x1fb7f && x>=eighth(w,7)) return true;
        if (cp!=0x1fb7c && cp!=0x1fb7f && y<eighth(h,1)) return true;
        if (cp!=0x1fb7d && cp!=0x1fb7e && y>=eighth(h,7)) return true;
        return cp==0x1fb81 && ((y>=eighth(h,2) && y<eighth(h,3)) || (y>=eighth(h,4) && y<eighth(h,5)));
    }
    static const int parts[]={2,3,5,6,7};
    int k=parts[(cp-0x1fb82)%5];
    return cp<0x1fb87 ? y<eighth(h,k) : x>=eighth(w,8-k);
}

unsigned box_coverage(unsigned cp,int x,int y,int w,int h,int t,bool patterned)
{
    if (!patterned && cp>=0x2591 && cp<=0x2593)
        return ((cp-0x2590)*255+2)/4;
    return block(cp,x,y,w,h,t) ? 255 : 0;
}
