// SPDX-License-Identifier: GPL-2.0-only
/*
 * Minimal force-feedback pulse for the veux AW8624 haptics.
 *
 * usage: fpc_vibrate DURATION_MS [COUNT] [GAP_MS]
 *
 * Defaults to one pulse. The effect is uploaded, played, stopped and erased;
 * no persistent input-device state is left behind.
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define DEVICE "/dev/input/veux-fingerprint-haptics"

static int write_event(int fd, unsigned int type, unsigned int code, int value)
{
	struct input_event event = {
		.type = type,
		.code = code,
		.value = value,
	};

	return write(fd, &event, sizeof(event)) == (ssize_t)sizeof(event) ? 0 : -1;
}

int main(int argc, char **argv)
{
	struct ff_effect effect = {
		.type = FF_RUMBLE,
		.id = -1,
		.direction = 0,
		.u.rumble.strong_magnitude = 0xffff,
		.u.rumble.weak_magnitude = 0xffff,
	};
	unsigned long duration;
	unsigned int count = 1, gap = 100;
	int fd, result = 1;
	char *end;

	if (argc < 2 || argc > 4) {
		fprintf(stderr, "usage: %s DURATION_MS [COUNT] [GAP_MS]\n", argv[0]);
		return 2;
	}
	errno = 0;
	duration = strtoul(argv[1], &end, 10);
	if (errno || end == argv[1] || *end || !duration || duration > 5000)
		return 2;
	if (argc >= 3) {
		errno = 0;
		count = strtoul(argv[2], &end, 10);
		if (errno || end == argv[2] || *end || !count || count > 20)
			return 2;
	}
	if (argc == 4) {
		errno = 0;
		gap = strtoul(argv[3], &end, 10);
		if (errno || end == argv[3] || *end || gap > 2000)
			return 2;
	}

	fd = open(DEVICE, O_RDWR | O_CLOEXEC);
	if (fd < 0) {
		perror("open haptics");
		return 1;
	}
	effect.replay.length = (unsigned short)duration;
	if (ioctl(fd, EVIOCSFF, &effect)) {
		perror("upload ff effect");
		goto out;
	}
	for (unsigned int pulse = 0; pulse < count; pulse++) {
		if (write_event(fd, EV_FF, effect.id, 1))
			goto erase;
		usleep((useconds_t)(duration * 1000));
		if (write_event(fd, EV_FF, effect.id, 0))
			goto erase;
		if (pulse + 1 < count)
			usleep((useconds_t)gap * 1000);
	}
	result = 0;
erase:
	if (ioctl(fd, EVIOCRMFF, effect.id))
		result = 1;
out:
	close(fd);
	return result;
}
