/* Both GUI probes have 24 rows and keep the last two history lines. */
#define PIPE_MARK "\033[24;5H\033]133;C\a28\033]133;D;0\a"
static int pipe_received(int index)
{
#ifdef _WIN32
    wchar_t name[MAX_PATH+8];
    swprintf(name,MAX_PATH+8,L"%ls.%d",path,index);
    FILE *file=_wfopen(name,L"rb");
#else
    char name[32];
    snprintf(name,sizeof name,"pipe 目录/probe.%d",index);
    FILE *file=fopen(name,"rb");
#endif
    if (!file) return 0;
    char visible[256]={0},actual[300];
    for (int i=5;i<=28;i++)
        snprintf(visible+strlen(visible),sizeof visible-strlen(visible),"%s    %d",i==5?"":"\n",i);
    const char history[]="    3\n    4";
    char document[sizeof history+sizeof visible];
    snprintf(document,sizeof document,"%s\n%s",history,visible);
    const char *expected[]={visible,document,"27","28",document};
    size_t n=fread(actual,1,sizeof actual,file);
    fclose(file);
    if (n!=strlen(expected[index]) || memcmp(actual,expected[index],n)) {
        fprintf(stderr,"pipe %d got %zu bytes [%.*s]\n",index,n,(int)n,actual);
        return 0;
    }
#ifdef _WIN32
    DeleteFileW(name);
#else
    unlink(name);
#endif
    return 1;
}
