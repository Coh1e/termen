#include "mouse.h"
#include <stdio.h>

static int coordinate(int pixel, unsigned cell, unsigned count, int precise)
{
    if (pixel < 0) pixel = 0;
    if (!cell) cell = 1;
    if (!count) count = 1;
    if ((unsigned)pixel >= cell * count) pixel = (int)(cell * count - 1);
    return 1 + (precise ? pixel : pixel / (int)cell);
}

static int utf8_pair(char *out, int value)
{
    if (value < 128) { *out = (char)value; return 1; }
    out[0] = (char)(0xc0 | (value >> 6));
    out[1] = (char)(0x80 | (value & 63));
    return 2;
}

size_t mouse_encode(mouse_position *previous, int tracking, int format,
                    const termole_mouse_event *e, char out[64])
{
    int button = e->button;
    int motion = e->action == TERMOLE_MOUSE_MOTION;
    int release = e->action == TERMOLE_MOUSE_RELEASE;
    if (!tracking || (tracking == 4 && (release || motion || button > 2))) return 0;
    if (motion && (tracking == 1 || (button == 3 && tracking != 3))) return 0;
    int x = coordinate(e->x, e->cell_width, e->columns, format == 1016);
    int y = coordinate(e->y, e->cell_height, e->rows, format == 1016);
    int code = button | (motion ? 32 : 0) | (tracking == 4 ? 0 : e->modifiers & 28);
    if (motion && previous->x == x && previous->y == y && previous->code == code &&
        previous->format == format && previous->tracking == tracking) return 0;
    *previous = (mouse_position){x,y,code,format,tracking};
    if (format == 1006 || format == 1016)
        return (size_t)snprintf(out,64,"\033[<%d;%d;%d%c",code,x,y,release ? 'm' : 'M');
    code = 32 + (release ? 3 : code);
    if (format == 1015) return (size_t)snprintf(out,64,"\033[%d;%d;%dM",code,x,y);
    int limit = format == 1005 ? 2015 : 223;
    if (x > limit || y > limit) return 0;
    memcpy(out,"\033[M",3);
    if (format == 1005) {
        int n = 3;
        n += utf8_pair(out+n,code);
        n += utf8_pair(out+n,x+32);
        n += utf8_pair(out+n,y+32);
        return (size_t)n;
    }
    out[3] = (char)code;
    out[4] = (char)(x+32);
    out[5] = (char)(y+32);
    return 6;
}
