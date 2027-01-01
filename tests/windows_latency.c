/* v0.1.1 visual_t21_latency. Sample actual client pixels without painting during timed input. */
#include <termole/cview.h>
#include <psapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "latency_block.h"

static int child(void)
{
    HANDLE in=GetStdHandle(STD_INPUT_HANDLE), out=GetStdHandle(STD_OUTPUT_HANDLE);
    if (!SetConsoleMode(in,ENABLE_PROCESSED_INPUT) ||
        !SetConsoleMode(out,ENABLE_PROCESSED_OUTPUT|ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 3;
    char key=0;
    for (;;) {
        const char *rgb=key=='a' ? "220;30;55" : key=='b' ? "30;220;55" : "30;55;220";
        char frame[640];
        int n=snprintf(frame,sizeof frame,"%s\033[H\033[0m\033[48;2;%smT21 %s\033[38;2;%sm",
            key ? "" : "\033[?25l",rgb,key=='a' ? "FRAME A" : key=='b' ? "FRAME B" : "READY",rgb);
        for (int row=2;row<=8;++row) {
            n+=snprintf(frame+n,sizeof frame-n,"\033[%d;1H",row);
            memset(frame+n,'X',40);
            n+=40;
        }
        DWORD count;
        if (!WriteFile(out,frame,n,&count,NULL) || count!=(DWORD)n) return 3;
        do {
            if (!ReadFile(in,&key,1,&count,NULL) || count!=1) return 3;
            if (key=='q') return 0;
            if (key=='f' || key=='g') {
                latency_block block;
                fill_latency_block(block);
                for (int i=0;i<100;++i)
                    if (!WriteFile(out,block,sizeof block,&count,NULL) || count!=sizeof block) return 4;
                key=key=='f' ? 'a' : 'b';
            }
        } while (key!='a' && key!='b');
    }
}

static double now(void)
{
    LARGE_INTEGER t,f;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&f);
    return 1000.0*t.QuadPart/f.QuadPart;
}

static int wait_frame(HWND view,int channel,double *read_ms)
{
    double end=now()+5000;
    COLORREF last=CLR_INVALID;
    double retry=end-4850;
    do {
        MSG msg;
        while (PeekMessageW(&msg,NULL,0,0,PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        double read_start=read_ms ? now() : 0;
        HDC dc=GetDC(view);
        if (!dc) return 0;
        int ok=1;
        for (int x=80;x<=240;x+=80) {
            COLORREF p=GetPixel(dc,x,80);
            int v[]={GetRValue(p),GetGValue(p),GetBValue(p)};
            if (p==CLR_INVALID || v[channel]<=90 || v[channel]<=v[(channel+1)%3]+40 ||
                v[channel]<=v[(channel+2)%3]+40) ok=0;
        }
        if (channel==2 && ok) {
            COLORREF outside=GetPixel(dc,80,300);
            if (last!=outside) {
                printf("candidate RGB=%06lx outside=%06lx\n",(unsigned long)GetPixel(dc,80,80),(unsigned long)outside);
                last=outside;
            }
            if (outside==CLR_INVALID || (GetBValue(outside)>90 &&
                GetBValue(outside)>GetRValue(outside)+40 && GetBValue(outside)>GetGValue(outside)+40))
                ok=0;
        }
        ReleaseDC(view,dc);
        if (read_ms) *read_ms+=now()-read_start;
        if (ok) return 1;
        if (channel==2 && now()>=retry) {
            // An early move can race desktop composition. Only retry exposure
            // during startup, never during a timed key-to-frame sample.
            RedrawWindow(GetAncestor(view,GA_ROOT),NULL,NULL,RDW_INVALIDATE|RDW_ALLCHILDREN);
            retry=now()+250;
        }
        Sleep(2);
    } while (now()<end);
    return 0;
}

static int capture(HWND view,const char *file)
{
    RECT r;
    if (!GetClientRect(view,&r) || r.right<=0 || r.bottom<=0) return 0;
    BITMAPINFO info={0};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=r.right;
    info.bmiHeader.biHeight=-r.bottom;
    info.bmiHeader.biPlanes=1;
    info.bmiHeader.biBitCount=32;
    DWORD size=r.right*r.bottom*4;
    BITMAPFILEHEADER header={0};
    header.bfType=0x4d42;
    header.bfOffBits=sizeof header+sizeof info.bmiHeader;
    header.bfSize=header.bfOffBits+size;
    HDC dc=GetDC(view), copy=CreateCompatibleDC(dc);
    void *bits=NULL;
    HBITMAP image=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,NULL,0);
    HGDIOBJ old=SelectObject(copy,image);
    int ok=image && BitBlt(copy,0,0,r.right,r.bottom,dc,0,0,SRCCOPY);
    GdiFlush();
    FILE *f=ok ? fopen(file,"wb") : NULL;
    ok=f && fwrite(&header,sizeof header,1,f)==1 && fwrite(&info.bmiHeader,sizeof info.bmiHeader,1,f)==1 &&
       fwrite(bits,size,1,f)==1;
    if (f && fclose(f)) ok=0;
    SelectObject(copy,old);
    DeleteObject(image);
    DeleteDC(copy);
    ReleaseDC(view,dc);
    return ok;
}

static int compare(const void *a,const void *b)
{
    double x=*(const double *)a,y=*(const double *)b;
    return (x>y)-(x<y);
}

static int measure(HWND view,HANDLE process,double start,int standalone,int own_child)
{
    double samples[20];
    int ok=wait_frame(view,2,NULL);
    double observed=now();
    printf("startup_to_observed_frame_ms=%.3f ready=%d\n",observed-start,ok);
    RECORD_OBSERVATION(0,start,observed,ok);
    for (int i=0;ok && i<20;++i) {
        double begin=now();
        ok=PostMessageW(view,WM_CHAR,i%2 ? 'b' : 'a',1) && wait_frame(view,i%2,NULL);
        samples[i]=now()-begin;
        RECORD_OBSERVATION(i+1,begin,begin+samples[i],ok);
        printf("frame_sample=%d input_to_observed_frame_ms=%.3f observed=%d\n",i,samples[i],ok);
    }
    if (ok) {
        qsort(samples,20,sizeof(double),compare);
        printf("frame_min_ms=%.3f frame_median_ms=%.3f frame_p95_ms=%.3f frame_max_ms=%.3f\n",
               samples[0],(samples[9]+samples[10])/2,samples[18],samples[19]);
    }
    if (!capture(view,view==GetAncestor(view,GA_ROOT) ? "t21-single.bmp" : standalone ? "t21-standalone.bmp" : "t21-embedded.bmp")) ok=0;
    PROCESS_MEMORY_COUNTERS mem={0};
    if (!GetProcessMemoryInfo(process,&mem,sizeof mem)) return 0;
    printf("working_set_bytes=%llu peak_working_set_bytes=%llu\n",
           (unsigned long long)mem.WorkingSetSize,(unsigned long long)mem.PeakWorkingSetSize);
    /* External legacy probes only understand a/b. Keep both original
       measurements and their screenshot ahead of this additional workload. */
    if (own_child && ok) {
        Sleep(1000);
        for (int i=0;ok && i<2;++i) {
            double read_ms=0,begin=now();
            ok=PostMessageW(view,WM_CHAR,'f'+i,1) && wait_frame(view,i,&read_ms);
            observed=now();
            printf("batch=%d rows=10000 elapsed_ms=%.3f read_ms=%.3f observed=%d\n",
                   i,observed-begin,read_ms,ok);
            RECORD_OBSERVATION(21+i,begin,observed,ok);
        }
    }
    return ok;
}

int wmain(int argc,wchar_t **argv)
{
    if (argc==2 && !wcscmp(argv[1],L"--latency")) return child();
    wchar_t self[MAX_PATH],folder[MAX_PATH],path[MAX_PATH]={0},cmd[2048],title[80];
    if (argc<2 || !GetModuleFileNameW(NULL,self,MAX_PATH)) return 2;
    const wchar_t *program=argc>2 ? argv[2] : self;
    int standalone=wcscmp(argv[1],L"embedded")!=0,ok=0;
    HWND parent=NULL,view=NULL;
    termole_session *session=NULL;
    termole_cview *embedded=NULL;
    PROCESS_INFORMATION pi={0};
    HANDLE job=NULL,gui=NULL;
    double start=now();
    if (standalone) {
        if (!GetTempPathW(MAX_PATH,folder) || !GetTempFileNameW(folder,L"t21",0,path)) return 2;
        FILE *config=_wfopen(path,L"wb");
        if (!config) goto done;
        int written=fputs("return {}",config);
        if (fclose(config) || written<0) goto done;
        swprintf(title,80,L"T21 latency %lu",(unsigned long)GetCurrentProcessId());
        int n=swprintf(cmd,2048,L"\"%ls\" --config \"%ls\" --borderless --title \"%ls\" -e \"%ls\" --latency",
                        argv[1],argc==5 && !wcscmp(argv[3],L"--config") ? argv[4] : path,title,program);
        STARTUPINFOW si={0};
        si.cb=sizeof si;
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit={0};
        limit.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        job=CreateJobObjectW(NULL,NULL);
        if (n<0 || n>=2048 || !job || !SetInformationJobObject(job,JobObjectExtendedLimitInformation,&limit,sizeof limit) ||
            !CreateProcessW(argv[1],cmd,NULL,NULL,FALSE,CREATE_NO_WINDOW|CREATE_SUSPENDED,NULL,NULL,&si,&pi)) goto done;
        if (!AssignProcessToJobObject(job,pi.hProcess)) {
            TerminateProcess(pi.hProcess,1);
            goto done;
        }
        ResumeThread(pi.hThread);
        while (now()-start<15000 && WaitForSingleObject(pi.hProcess,10)==WAIT_TIMEOUT) {
            DWORD pid=0;
            parent=FindWindowW(NULL,title);
            if (parent) GetWindowThreadProcessId(parent,&pid);
            if (!pid || !IsWindowVisible(parent)) continue;
            HANDLE candidate=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ,FALSE,pid);
            BOOL owned=FALSE;
            if (candidate && IsProcessInJob(candidate,job,&owned) && owned) {
                view = argc==4 && !wcscmp(argv[3],L"--single-window") ? parent : GetWindow(parent,GW_CHILD);
                if (view) {
                    gui=candidate;
                    break;
                }
            }
            if (candidate) CloseHandle(candidate);
        }
    } else {
        const wchar_t *args[]={L"--latency"};
        termole_session_options opts=TERMOLE_SESSION_OPTIONS_INIT;
        opts.program=program;
        opts.arguments=args;
        opts.argument_count=1;
        if (termole_session_create(&opts,&session)!=TERMOLE_STATUS_OK) goto done;
        parent=CreateWindowExW(0,L"STATIC",L"T21 embedded latency",WS_POPUP,40,40,1000,640,
                               NULL,NULL,GetModuleHandleW(NULL),NULL);
        termole_cview_options vo=TERMOLE_CVIEW_OPTIONS_INIT;
        if (!parent || termole_cview_create(parent,session,&vo,&embedded)!=TERMOLE_STATUS_OK) goto done;
        view=termole_cview_hwnd(embedded);
        MoveWindow(view,0,0,1000,640,TRUE);
    }
    if (!view) goto done;
    SetWindowPos(parent,HWND_TOPMOST,40,40,0,0,SWP_NOSIZE|SWP_SHOWWINDOW|SWP_NOCOPYBITS);
    ok=measure(view,standalone ? gui : GetCurrentProcess(),start,standalone,argc==2);
    if (standalone) {
        PostMessageW(parent,WM_CLOSE,0,0);
        if (WaitForSingleObject(pi.hProcess,15000)!=WAIT_OBJECT_0) ok=0;
    }
done:
    if (embedded) termole_cview_destroy(embedded);
    if (session) termole_session_destroy(session);
    if (!standalone && parent) DestroyWindow(parent);
    if (gui) CloseHandle(gui);
    if (pi.hThread) CloseHandle(pi.hThread);
    if (pi.hProcess) CloseHandle(pi.hProcess);
    if (job) CloseHandle(job);
    if (*path) DeleteFileW(path);
    return !ok;
}
