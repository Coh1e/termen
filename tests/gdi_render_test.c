#include "gui/gdi_render.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void check(int condition, const char* what)
{
    if (condition) {
        printf("PASS: %s\n", what);
    } else {
        fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

static int CALLBACK installed(const LOGFONTW *font, const TEXTMETRICW *metric, DWORD type, LPARAM data)
{
    (void)font;
    (void)metric;
    (void)type;
    *(int *)data = 1;
    return 0;
}

int main(void)
{
    termole_vt* vt = NULL;
    if (termole_vt_create(20, 4, &vt) != TERMOLE_CORE_OK || !vt) {
        fprintf(stderr, "FAIL: create terminal\n");
        return 1;
    }
    const char* text = "Hi C GUI";
    check(termole_vt_feed(vt, text, strlen(text)) == TERMOLE_CORE_OK, "feed text");
    const termole_frame* frame = NULL;
    check(termole_vt_frame(vt, &frame) == TERMOLE_CORE_OK && frame != NULL, "frame");

    termole_gdi_renderer* renderer = termole_gdi_create(L"Consolas", 20, 0);
    check(renderer != NULL, "create GDI renderer");
    if (!renderer) {
        termole_vt_free(vt);
        return 1;
    }
    check(termole_gdi_cell_width(renderer) > 1.0f, "cell width");
    check(termole_gdi_cell_height(renderer) > 1.0f, "cell height");

    termole_gdi_renderer *chain = termole_gdi_create(
        L"TermoleMissingFont, Consolas, Microsoft YaHei, Segoe UI Emoji", 20, 0);
    check(chain != NULL, "create fallback chain");
    if (!chain) return 1;
    for (unsigned s = 0; s < 4; ++s) {
        check(!wcscmp(termole_gdi_family(chain, 'A', s), L"Consolas"), "first installed font");
        check(!wcscmp(termole_gdi_family(chain, 0x1f600, s), L"Segoe UI Emoji"), "emoji fallback");
    }
    LOGFONTW request = {0};
    request.lfCharSet = DEFAULT_CHARSET;
    wcscpy(request.lfFaceName, L"Microsoft YaHei");
    HDC probe = CreateCompatibleDC(NULL);
    int has_yahei = 0;
    EnumFontFamiliesExW(probe, &request, installed, (LPARAM)&has_yahei, 0);
    DeleteDC(probe);
    if (has_yahei) {
        for (unsigned s = 0; s < 4; ++s)
            check(!wcscmp(termole_gdi_family(chain, 0x4e2d, s), L"Microsoft YaHei"), "CJK fallback");
    } else fprintf(stderr, "Microsoft YaHei unavailable for CJK test\n");
    check(termole_gdi_cell_width(chain) == 11 && termole_gdi_cell_height(chain) ==
          termole_gdi_cell_height(renderer), "fallback preserves Consolas grid");
    termole_gdi_renderer *courier = termole_gdi_create(L"Courier New", 20, 0);
    check(termole_gdi_cell_width(courier) == 12, "Courier New grid");
    termole_gdi_destroy(courier);
    termole_gdi_destroy(chain);

    HDC screen = GetDC(NULL);
    HDC memory = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, 400, 160);
    HGDIOBJ previous = SelectObject(memory, bitmap);
    RECT clear = { 0, 0, 400, 160 };
    HBRUSH black = CreateSolidBrush(RGB(0, 0, 0));
    FillRect(memory, &clear, black);
    DeleteObject(black);

    termole_gdi_paint(renderer, memory, frame, 1);

    int ink = 0;
    for (int y = 0; y < 160; y += 2) {
        for (int x = 0; x < 400; x += 2) {
            const COLORREF pixel = GetPixel(memory, x, y);
            if (pixel != RGB(0, 0, 0)) ++ink;
        }
    }
    check(ink > 20, "renderer paints non-background pixels");

    SelectObject(memory, previous);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(NULL, screen);
    termole_gdi_destroy(renderer);
    termole_vt_free(vt);

    if (failures != 0) {
        fprintf(stderr, "%d GDI renderer check(s) failed\n", failures);
        return 1;
    }
    printf("PASS: C GDI renderer\n");
    return 0;
}
