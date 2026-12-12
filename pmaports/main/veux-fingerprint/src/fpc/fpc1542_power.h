/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef FPC1542_POWER_H
#define FPC1542_POWER_H

/*
 * Open the veux FPC1542 platform resources.
 *
 * Pulses the TLMM GPIO18 reset line and returns a pollable file descriptor for
 * the GPIO17 IRQ line. The sensor itself is on an always-on rail. The returned
 * descriptor must be closed with fpc1542_power_close().
 *
 * Returns -1 with errno set on failure.
 */
int fpc1542_power_open(void);
void fpc1542_power_close(int fd);

/* GPIO character-device event helpers for the IRQ line. */
int fpc1542_irq_read(int fd);
int fpc1542_irq_drain(int fd);

#endif
