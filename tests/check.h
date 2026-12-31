#pragma once
#include <stdio.h>

// Test helpers return a nonzero status to their driver, even in Release builds.
#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#expr); \
    return 1; \
} } while (0)
