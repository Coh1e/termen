#pragma once
#include "ipc/local_transport.h"
#include "ipc/share.h"

namespace termole::ipc {
// The server owns its duplicates only until the PTY child has inherited them.
struct HostedStreams {
#ifdef _WIN32
    void* handles[3]{};
#else
    int handles[3]{-1,-1,-1};
#endif
    bool acquire(LocalHandle peer, unsigned count);
    void close();
    ~HostedStreams() { close(); }
};
int relay_streams(LocalHandle peer, unsigned count, int (*wait)(LocalHandle));
}
