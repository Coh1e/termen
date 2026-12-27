#pragma once
#include <string.h>

/* 100 writes of this block produce 10,000 rows. Keep the prior color
   until the child sends the final marker so partial output cannot match. */
typedef char latency_block[100][78];

static void fill_latency_block(latency_block block)
{
    for (int row=0;row<100;++row) {
        memset(block[row],'T',76);
        block[row][76]='\r';
        block[row][77]='\n';
    }
}
