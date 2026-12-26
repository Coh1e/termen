#pragma once
#include "core/notice_icon.h"
#include <stdbool.h>

typedef struct {
    char name[1024];
    bool temporary;
} notice_file;

void notice_file_clear(notice_file *file);
void notice_file_set(notice_file *file,const notice_icon *icon);
