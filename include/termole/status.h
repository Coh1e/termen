#pragma once

#if defined(_WIN32)
#if defined(TERMOLE_BUILDING_DLL)
#define TERMOLE_API __declspec(dllexport)
#elif defined(TERMOLE_STATIC)
#define TERMOLE_API
#else
#define TERMOLE_API __declspec(dllimport)
#endif
#define TERMOLE_CALL __cdecl
#else
#define TERMOLE_API
#define TERMOLE_CALL
#endif

typedef enum termole_status {
    TERMOLE_STATUS_OK = 0,
    /* A required argument was null or outside its valid range. */
    TERMOLE_STATUS_INVALID_ARGUMENT = 1,
    /* The object is not in a state where the operation is meaningful. */
    TERMOLE_STATUS_INVALID_STATE = 2,
    /* The caller and DLL disagree about the ABI/options layout. */
    TERMOLE_STATUS_ABI_MISMATCH = 3,
    /* A system call or script evaluation failed. */
    TERMOLE_STATUS_SYSTEM_ERROR = 4,
    /* The requested program or default shell could not be found. */
    TERMOLE_STATUS_NOT_FOUND = 5,
    TERMOLE_STATUS_OUT_OF_MEMORY = 6,
    TERMOLE_STATUS_UNSUPPORTED = 7,
    /* No queued event is currently available. */
    TERMOLE_STATUS_EMPTY = 8
} termole_status;

#ifdef __cplusplus
extern "C" {
#endif
/* Releases a string returned by this library. NULL is accepted. */
TERMOLE_API void TERMOLE_CALL termole_free(void* memory);

#ifdef __cplusplus
}
#endif
