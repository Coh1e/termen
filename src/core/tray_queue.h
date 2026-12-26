#pragma once
#include <stddef.h>

enum tray_action { TRAY_SHOW, TRAY_CLOSE, TRAY_ALIVE, TRAY_RESET, TRAY_REPLY };
typedef void (*tray_dispatch)(void *context, enum tray_action action, unsigned index,
                              const char *bytes, size_t length);

#ifdef __cplusplus
#include <string>
#include <string_view>
#include <vector>
namespace termole {
// Only Win32 GUI sessions install this queue. Keep the published shell batch
// layout independent of the number and length of OSC 99 control requests.
struct TrayQueue {
    struct Item {
        tray_action action;
        unsigned index;
        std::string data;
    };
    std::vector<Item> pending, draining;
    size_t bytes = 0;
    bool busy = false;

    void add(tray_action action, unsigned index = 0, std::string_view text = {}) {
        pending.push_back({action,index,std::string(text)});
        bytes += sizeof(Item) + text.size();
    }
    void take() {
        draining.swap(pending);
        bytes = 0;
        busy = !draining.empty();
    }
};
}
#endif
