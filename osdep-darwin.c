/* $OpenBSD$ */

/*
 * Copyright (c) 2009 Joshua Elsasser <josh@elsasser.org>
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

#include <sys/cdefs.h>
#include <sys/types.h>
#ifdef ENABLE_PANE_POLL
#include <sys/event.h>
#endif
#include <sys/ioctl_compat.h>
#include <sys/sysctl.h>

#include <AvailabilityMacros.h>
#if MAC_OS_X_VERSION_MIN_REQUIRED >= 1050
#include <libproc.h>
#endif
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "tmux.h"

char *
osdep_get_name(int fd, __unused char *tty)
{
#if MAC_OS_X_VERSION_MIN_REQUIRED >= 1070
	struct proc_bsdshortinfo	bsdinfo;
	pid_t				pgrp;
	int				ret;

	if ((pgrp = tcgetpgrp(fd)) == -1)
		return (NULL);

	ret = proc_pidinfo(pgrp, PROC_PIDT_SHORTBSDINFO, 0,
			&bsdinfo, sizeof bsdinfo);
	if (ret == sizeof bsdinfo && *bsdinfo.pbsi_comm != '\0')
		return (strdup(bsdinfo.pbsi_comm));
	return (NULL);
#else
	int	mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, 0 };
	size_t	size;
	struct kinfo_proc kp;

	if ((mib[3] = tcgetpgrp(fd)) == -1)
		return (NULL);

	size = sizeof kp;
	if (sysctl(mib, 4, &kp, &size, NULL, 0) == -1)
		return (NULL);
	if (size != (sizeof kp) || *kp.kp_proc.p_comm == '\0')
		return (NULL);

	return (strdup(kp.kp_proc.p_comm));
#endif
}

char *
osdep_get_cwd(int fd)
{
#if MAC_OS_X_VERSION_MIN_REQUIRED >= 1050
	static char			wd[PATH_MAX];
	struct proc_vnodepathinfo	pathinfo;
	pid_t				pgrp, sid;
	int				ret;

	if ((pgrp = tcgetpgrp(fd)) == -1)
		return (NULL);

	ret = proc_pidinfo(pgrp, PROC_PIDVNODEPATHINFO, 0, &pathinfo,
	    sizeof pathinfo);
	if (ret != sizeof pathinfo && ioctl(fd, TIOCGSID, &sid) != -1) {
		ret = proc_pidinfo(sid, PROC_PIDVNODEPATHINFO, 0, &pathinfo,
		    sizeof pathinfo);
	}
	if (ret == sizeof pathinfo) {
		strlcpy(wd, pathinfo.pvi_cdir.vip_path, sizeof wd);
		return (wd);
	}
#endif
	return (NULL);
}

#ifdef ENABLE_PANE_POLL
static int	pane_kq_disabled;
#endif

struct event_base *
osdep_event_init(void)
{
	struct event_base	*base;

	/* kqueue misses EOF on regular files and named pipes on macOS. */
#ifdef ENABLE_PANE_POLL
	pane_kq_disabled = (getenv("EVENT_NOKQUEUE") != NULL);
#endif
	setenv("EVENT_NOKQUEUE", "1", 1);
	setenv("EVENT_NOPOLL", "1", 1);
	base = event_init();
	unsetenv("EVENT_NOKQUEUE");
	unsetenv("EVENT_NOPOLL");
	return (base);
}

#ifdef ENABLE_PANE_POLL
int
osdep_pane_poll_open(void)
{
	if (pane_kq_disabled)
		return (-1);
	return (kqueue());
}

int
osdep_pane_poll_wait(int fd)
{
	struct kevent	 ready[64];
	struct timespec	 ts = { 0, 0 };
	int		 i, n;

	n = kevent(fd, NULL, 0, ready, nitems(ready), &ts);
	for (i = 0; i < n; i++)
		window_pane_poll_ready((uintptr_t)ready[i].udata, ready[i].ident);
	return (n);
}

int
osdep_pane_poll_update(int fd, struct window_pane *wp, int watch)
{
	struct kevent	 change;

	/* EV_ONESHOT has already removed a ready filter. */
	if (wp->read_state == PANE_READY)
		return (0);
	EV_SET(&change, wp->fd, EVFILT_READ,
	    watch ? EV_ADD|EV_ONESHOT : EV_DELETE, 0, 0,
	    (void *)(uintptr_t)wp->id);
	return (kevent(fd, &change, 1, NULL, 0, NULL));
}
#endif
