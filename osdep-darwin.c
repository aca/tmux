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
#ifdef ENABLE_DARWIN_KQUEUE
#include <sys/event.h>
#endif
#include <sys/ioctl_compat.h>
#include <sys/sysctl.h>

#include <AvailabilityMacros.h>
#include <errno.h>
#include <fcntl.h>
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

#ifdef ENABLE_DARWIN_KQUEUE
static int		pane_kq = -1;
static int		pane_kq_disabled;
static struct event	pane_event;
#endif

struct event_base *
osdep_event_init(void)
{
	struct event_base	*base;

	/* kqueue misses EOF on regular files and named pipes on macOS. */
#ifdef ENABLE_DARWIN_KQUEUE
	pane_kq_disabled = (getenv("EVENT_NOKQUEUE") != NULL);
#endif
	setenv("EVENT_NOKQUEUE", "1", 1);
	setenv("EVENT_NOPOLL", "1", 1);
	base = event_init();
	unsetenv("EVENT_NOKQUEUE");
	unsetenv("EVENT_NOPOLL");
	return (base);
}

#ifdef ENABLE_DARWIN_KQUEUE
/* Hand ready PTYs back to libevent for the next pass through the loop. */
static void
osdep_pane_callback(int fd, __unused short events, __unused void *arg)
{
	struct kevent		 ready[64];
	struct timespec		 ts = { 0, 0 };
	struct window_pane	*wp;
	int			 i, n;

	n = kevent(fd, NULL, 0, ready, nitems(ready), &ts);
	if (n == -1) {
		if (errno == EINTR)
			return;
		/* The next server loop will re-enable each pane directly. */
		log_debug("disabling pane kqueue: %s", strerror(errno));
		event_del(&pane_event);
		close(pane_kq);
		pane_kq = -1;
		pane_kq_disabled = 1;
		return;
	}
	for (i = 0; i < n; i++) {
		wp = window_pane_find_by_id((uintptr_t)ready[i].udata);
		if (wp != NULL && wp->fd == (int)ready[i].ident &&
		    wp->read_state == PANE_QUEUED)
			wp->read_state = PANE_READY;
	}
}

/* Select on one kqueue descriptor for all idle background PTYs. */
static int
osdep_pane_init(void)
{
	if ((pane_kq = kqueue()) == -1)
		return (-1);
	event_set(&pane_event, pane_kq, EV_READ|EV_PERSIST, osdep_pane_callback,
	    NULL);
	if (fcntl(pane_kq, F_SETFD, FD_CLOEXEC) == -1 ||
	    event_add(&pane_event, NULL) == -1) {
		close(pane_kq);
		pane_kq = -1;
		return (-1);
	}
	log_debug("using kqueue for background pane reads");
	return (0);
}

/* Return 1 if kqueue is watching the pane instead of its bufferevent. */
int
osdep_pane_read(struct window_pane *wp, int enable)
{
	struct kevent	 change;
	int		 watch, result;

	if (pane_kq_disabled || wp->read_state == PANE_FALLBACK)
		return (0);
	if (wp->read_state == PANE_READY) {
		wp->read_state = PANE_DIRECT;
		return (0);
	}

	/* Keep interactive panes and ongoing bursts on the direct path. */
	watch = enable && (~wp->flags & PANE_ACTIVITY) &&
	    (wp->visible_scenes == 0 || wp != wp->window->active);
	if (watch == (wp->read_state == PANE_QUEUED))
		return (watch);
	if (pane_kq == -1) {
		if (RB_MIN(window_pane_tree, &all_window_panes) ==
		    RB_MAX(window_pane_tree, &all_window_panes))
			return (0);
		if (osdep_pane_init() != 0) {
			pane_kq_disabled = 1;
			return (0);
		}
	}

	/* Closing the PTY also removes its filter, including on respawn. */
	EV_SET(&change, wp->fd, EVFILT_READ,
	    watch ? EV_ADD|EV_ONESHOT : EV_DELETE, 0, 0,
	    (void *)(uintptr_t)wp->id);
	do
		result = kevent(pane_kq, &change, 1, NULL, 0, NULL);
	while (result == -1 && errno == EINTR);
	if (result == -1) {
		wp->read_state = PANE_FALLBACK;
		return (0);
	}
	if (watch)
		bufferevent_disable(wp->event, EV_READ);
	wp->read_state = watch ? PANE_QUEUED : PANE_DIRECT;
	return (watch);
}
#endif
