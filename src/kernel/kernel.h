/*
 * The Kernel owns all simulated operating system state. It is passed by
 * pointer to whatever needs it, so MiniOS has no mutable global variables.
 */
#ifndef MINIOS_KERNEL_KERNEL_H
#define MINIOS_KERNEL_KERNEL_H

#include <stdint.h>

typedef struct Kernel {
    /* Simulated time. One executed instruction will take one tick; MiniOS
     * never uses real time to make simulation decisions. */
    uint64_t clock_ticks;
} Kernel;

/* Put the kernel in its power-on state. Call before any other use. */
void kernel_init(Kernel *kernel);

#endif
