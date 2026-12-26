#pragma once
#include "common/win.h"
#include <atomic>

namespace termole::platform {
// Console handles belong to the outer console and cannot be inherited by
// another ConPTY. Only those streams need forwarding in the client.
struct ConsoleForwarder {
    HANDLE console=nullptr;
    bool input=false;
    win::unique_handle child,local,thread;
    std::atomic_bool stopping=false;

    static DWORD WINAPI pump(void *context) {
        auto& self=*static_cast<ConsoleForwarder*>(context);
        HANDLE source=self.input ? self.console : self.local.get();
        HANDLE target=self.input ? self.local.get() : self.console;
        char buffer[8192];
        DWORD n=0;
        while (!self.stopping && ReadFile(source,buffer,sizeof buffer,&n,nullptr) && n) {
            if (self.input && buffer[0]==26) break;
            for (DWORD offset=0;offset<n;) {
                DWORD written=0;
                if (self.stopping || !WriteFile(target,buffer+offset,n-offset,&written,nullptr) ||
                    !written) { self.local.reset(); return 1; }
                offset+=written;
            }
        }
        self.local.reset();
        return 0;
    }

    HANDLE prepare(HANDLE stream,bool reading) {
        DWORD mode=0;
        if (!GetConsoleMode(stream,&mode)) return stream;
        console=stream;
        input=reading;
        HANDLE r,w;
        if (!CreatePipe(&r,&w,nullptr,65536)) return nullptr;
        child.reset(input ? r : w);
        local.reset(input ? w : r);
        return child.get();
    }

    bool start() {
        if (!console) return true;
        child.reset();
        thread.reset(CreateThread(nullptr,0,pump,this,0,nullptr));
        return thread!=nullptr;
    }

    ~ConsoleForwarder() {
        if (!thread) return;
        if (!input && WaitForSingleObject(thread.get(),3000)==WAIT_OBJECT_0) return;
        stopping=true;
        while (WaitForSingleObject(thread.get(),0)==WAIT_TIMEOUT) {
            CancelSynchronousIo(thread.get());
            WaitForSingleObject(thread.get(),10);
        }
    }
};
}
