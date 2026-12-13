#ifndef SDV_ML_PREVIEW_H
#define SDV_ML_PREVIEW_H
#include "types.h"
/* Display only; never supplies a control heartbeat. */
bool ml_preview_read(const char *path, TrafficSign *sign, float *confidence);
#endif
