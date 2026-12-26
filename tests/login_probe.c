#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <wchar.h>
#define EQ(a,b) (wcscmp(a,L##b)==0)
int wmain(int argc,wchar_t **argv)
#else
#define EQ(a,b) (strcmp(a,b)==0)
int main(int argc,char **argv)
#endif
{
    if (argv[0][0]=='-') {
#ifdef _WIN32
        const wchar_t *expected=_wgetenv(L"TERMOLE_TEST_IMAGE");
        if (!expected || wcscmp(argv[0]+1,expected)) return 34;
#else
        const char *expected=getenv("TERMOLE_TEST_IMAGE");
        if (!expected || strcmp(argv[0]+1,expected)) return 34;
#endif
    }
    if (argc==1 && getenv("TERMOLE_TEST_DEFAULT")) {
        if (argv[0][0]!='-') return 35;
    } else if (argc!=5 || !EQ(argv[1],"中文 a") || !EQ(argv[2],"") ||
        !EQ(argv[3],"a\"b") || !EQ(argv[4],"tail\\")) return 31;
    if (!*argv[0] || (argv[0][0]=='-' && (!argv[0][1] || argv[0][1]=='-'))) return 32;
    const char *term=getenv("TERMOLE_TEST_TERM");
    if (term && (!getenv("TERM") || strcmp(getenv("TERM"),term))) return 36;
    FILE *f=fopen("login.result","wb");
    if (!f) return 33;
    fputs(argv[0][0]=='-' ? "login" : "regular",f);
    return fclose(f)!=0;
}
