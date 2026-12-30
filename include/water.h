#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// Optional world provider. All calls on the simulation thread. x0,z0 are the
// world coordinates of the grid's lower corner; indices are zero-based.
typedef struct DTMWaterV1 {
    uint32_t version, size;
    int (*grid)(double* x0,double* z0,double* cell,uint32_t* width,uint32_t* height);
    // Return the latest queued depth, or the applied depth if not pending.
    int (*read)(uint32_t x,uint32_t z,double* metres);
    // Exactly 1 only in a verified single-player site. Unknown must return 0.
    int (*singlePlayer)(void);
    int (*queued)(uint32_t* count);
    int (*write)(uint32_t x,uint32_t z,double metres);
} DTMWaterV1;
#ifdef __cplusplus
}
#endif
