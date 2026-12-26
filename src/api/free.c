#include <termole/status.h>
#include <stdlib.h>

void TERMOLE_CALL termole_free(void* memory)
{
    free(memory);
}
