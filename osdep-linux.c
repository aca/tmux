/* $OpenBSD$ */

/*
 * Copyright (c) 2009 Nicholas Marriott <nicholas.marriott@gmail.com>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF MIND, USE, DATA OR PROFITS, WHETHER
 * IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING
 * OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/param.h>

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "tmux.h"

char *
osdep_get_name(int fd, __unused char *tty)
{
	FILE	*f;
	char	 path[64], *buf = NULL;
	size_t	 len = 0;
	ssize_t	 n;
	pid_t	 pgrp;

	if ((pgrp = tcgetpgrp(fd)) == -1)
		return (NULL);

	xsnprintf(path, sizeof path, "/proc/%lld/cmdline", (long long)pgrp);
	if ((f = fopen(path, "r")) == NULL)
		return (NULL);

	/* Only argv[0] is needed, and it need not fit in a fixed buffer. */
	n = getdelim(&buf, &len, '\0', f);
	fclose(f);
	if (n == -1 || *buf == '\0') {
		free(buf);
		return (NULL);
	}
	return (buf);
}

char *
osdep_get_cwd(int fd)
{
	static char	 target[MAXPATHLEN + 1];
	char		 path[64];
	pid_t		 pgrp, sid;
	ssize_t		 n;

	if ((pgrp = tcgetpgrp(fd)) == -1)
		return (NULL);

	xsnprintf(path, sizeof path, "/proc/%lld/cwd", (long long)pgrp);
	n = readlink(path, target, MAXPATHLEN);

	if (n == -1 && ioctl(fd, TIOCGSID, &sid) != -1) {
		xsnprintf(path, sizeof path, "/proc/%lld/cwd", (long long)sid);
		n = readlink(path, target, MAXPATHLEN);
	}

	if (n > 0) {
		target[n] = '\0';
		return (target);
	}
	return (NULL);
}

struct event_base *
osdep_event_init(void)
{
	struct event_base	*base;

	/* On Linux, epoll doesn't work on /dev/null (yes, really). */
	setenv("EVENT_NOEPOLL", "1", 1);

	base = event_init();
	unsetenv("EVENT_NOEPOLL");
	return (base);
}
