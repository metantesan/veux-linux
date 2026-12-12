// SPDX-License-Identifier: GPL-2.0-only
/*
 * veux FPC1542 platform power/reset through the GPIO character device.
 *
 * The sensor is powered from an always-on rail. GPIO18 is reset (active low
 * pulse, left high), GPIO17 is the finger-detect IRQ. Both lines are exposed
 * by the mainline TLMM controller; no DTB change is needed.
 */

#ifndef _GNU_SOURCE
#endif
#include <errno.h>
#include <fcntl.h>
#include <linux/gpio.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include "fpc1542_power.h"

#define CHIP_LABEL "500000.pinctrl"
#define RESET_LINE 18
#define IRQ_LINE 17

static void sleep_ms(unsigned int milliseconds)
{
	struct timespec delay = {
		.tv_sec = milliseconds / 1000,
		.tv_nsec = (long)(milliseconds % 1000) * 1000000L,
	};

	while (nanosleep(&delay, &delay) && errno == EINTR)
		;
}

static int find_chip(void)
{
	struct gpiochip_info info;
	char path[32];

	for (int i = 0; i < 16; i++) {
		int fd;

		snprintf(path, sizeof(path), "/dev/gpiochip%d", i);
		fd = open(path, O_RDWR | O_CLOEXEC);
		if (fd < 0)
			continue;
		memset(&info, 0, sizeof(info));
		if (!ioctl(fd, GPIO_GET_CHIPINFO_IOCTL, &info) &&
		    !strcmp(info.label, CHIP_LABEL))
			return fd;
		close(fd);
	}

	errno = ENODEV;
	return -1;
}

static int request_output(int chip_fd, unsigned int line, unsigned int value)
{
	struct gpio_v2_line_request request = {};

	request.offsets[0] = line;
	request.num_lines = 1;
	snprintf(request.consumer, sizeof(request.consumer), "fpc1542-reset");
	request.config.flags = GPIO_V2_LINE_FLAG_OUTPUT;
	request.config.num_attrs = 1;
	request.config.attrs[0].attr.id = GPIO_V2_LINE_ATTR_ID_OUTPUT_VALUES;
	request.config.attrs[0].attr.values = value;
	request.config.attrs[0].mask = 1;
	if (ioctl(chip_fd, GPIO_V2_GET_LINE_IOCTL, &request))
		return -1;
	return request.fd;
}

static int request_irq(int chip_fd, unsigned int line)
{
	struct gpio_v2_line_request request = {};

	request.offsets[0] = line;
	request.num_lines = 1;
	snprintf(request.consumer, sizeof(request.consumer), "fpc1542-irq");
	request.config.flags = GPIO_V2_LINE_FLAG_INPUT |
			       GPIO_V2_LINE_FLAG_EDGE_RISING |
			       GPIO_V2_LINE_FLAG_EDGE_FALLING |
			       GPIO_V2_LINE_FLAG_BIAS_PULL_UP;
	if (ioctl(chip_fd, GPIO_V2_GET_LINE_IOCTL, &request))
		return -1;
	if (fcntl(request.fd, F_SETFL, O_NONBLOCK)) {
		int saved = errno;

		close(request.fd);
		errno = saved;
		return -1;
	}
	return request.fd;
}

static int set_value(int line_fd, unsigned int value)
{
	struct gpio_v2_line_values values = {
		.bits = value ? 1 : 0,
		.mask = 1,
	};

	return ioctl(line_fd, GPIO_V2_LINE_SET_VALUES_IOCTL, &values);
}

int fpc1542_power_open(void)
{
	int chip_fd, reset_fd, irq_fd;

	chip_fd = find_chip();
	if (chip_fd < 0)
		return -1;

	irq_fd = request_irq(chip_fd, IRQ_LINE);
	if (irq_fd < 0)
		goto err_chip;

	reset_fd = request_output(chip_fd, RESET_LINE, 0);
	if (reset_fd < 0)
		goto err_irq;

	sleep_ms(10);
	if (set_value(reset_fd, 1))
		goto err_reset;
	sleep_ms(10);
	if (set_value(reset_fd, 0))
		goto err_reset;
	sleep_ms(10);
	if (set_value(reset_fd, 1))
		goto err_reset;
	sleep_ms(10);

	/* Closing the output leaves the pad high. */
	close(reset_fd);
	close(chip_fd);
	fpc1542_irq_drain(irq_fd);
	return irq_fd;

err_reset:
	close(reset_fd);
err_irq:
	close(irq_fd);
err_chip:
	close(chip_fd);
	return -1;
}

void fpc1542_power_close(int fd)
{
	if (fd >= 0)
		close(fd);
}

static int read_event(int fd)
{
	struct gpio_v2_line_event event;
	ssize_t count;

	do {
		count = read(fd, &event, sizeof(event));
	} while (count < 0 && errno == EINTR);

	if (count == (ssize_t)sizeof(event))
		return 0;
	if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
		return 1;
	return -1;
}

int fpc1542_irq_read(int fd)
{
	return read_event(fd) == 0 ? 0 : -1;
}

int fpc1542_irq_drain(int fd)
{
	int result;

	do {
		result = read_event(fd);
	} while (result == 0);
	return result < 0 ? -1 : 0;
}
