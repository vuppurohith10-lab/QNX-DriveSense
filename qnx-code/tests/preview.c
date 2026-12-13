#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <utime.h>
#include <time.h>
#include "config.h"
#include "ml_preview.h"
int main(void) {
 char path[]="build/host-tests/sdv-preview-XXXXXX"; int fd=mkstemp(path); assert(fd>=0);
 FILE *f=fdopen(fd,"w"); assert(f);
 fputs("1970-01-01 00:19:30 | no_entry | Conf:0.85 | Action:stop_or_reroute | Speed:0\n",f); assert(!fclose(f));
 TrafficSign sign; float conf;
 assert(ml_preview_read(path,&sign,&conf)); assert(sign==SIGN_NO_ENTRY && conf>0.84f && conf<0.86f);
 assert(SDV_ML_PREVIEW_TIMEOUT_S == 5);
 struct utimbuf recent={time(NULL)-3,time(NULL)-3}; assert(!utime(path,&recent));
 assert(ml_preview_read(path,&sign,&conf));
 struct utimbuf old={1,1}; assert(!utime(path,&old)); assert(!ml_preview_read(path,&sign,&conf)); unlink(path); puts("file preview tests passed");
}
