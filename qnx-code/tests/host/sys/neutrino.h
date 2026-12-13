/* Host-only declarations for the deterministic echo test. */
#define _NTO_TCTL_IO_LEVEL 1
#define _NTO_IO_LEVEL_1 1
int ThreadCtl(int, void *);
int nanospin_ns(unsigned long);
