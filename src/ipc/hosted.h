#pragma once
#include "ipc/local_transport.h"
#include "ipc/share.h"

namespace termole::ipc {
constexpr uint8_t open_window=0x33;
std::string host_endpoint(uint32_t pid);
void run_hosted(LocalHandle peer, uint32_t size, hosted_entry entry,
                const std::atomic_bool& stopping);
}
