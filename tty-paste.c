/* User-initiated clipboard paste events from the outside terminal. */

#include <sys/types.h>
#include <sys/time.h>

#include <netinet/in.h>

#include <resolv.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "tmux.h"

#define PASTE_PNG "aW1hZ2UvcG5n"
#define PASTE_TEXT "dGV4dC9wbGFpbg=="
#define PASTE_PATH _PATH_TMP "tmux-paste-XXXXXXXX.png"

/* Files belong to the pane, so disconnecting a client keeps drafts usable. */
struct tty_paste_file {
	struct tty_paste_file	*next;
	char			 path[sizeof PASTE_PATH];
};

struct tty_paste {
	struct event		 timer;
	u_int			 pane;
	char			 password[513];
	char			 id[32];
	enum { PASTE_LIST, PASTE_WAIT, PASTE_READ } phase;
	int			 png;
	struct evbuffer		*data;
};

void
tty_paste_cleanup(struct window_pane *wp)
{
	struct tty_paste_file	*f;

	while ((f = wp->paste_files) != NULL) {
		wp->paste_files = f->next;
		unlink(f->path);
		free(f);
	}
}

void
tty_paste_cancel(struct tty *tty)
{
	struct tty_paste	*p = tty->paste;

	if (p == NULL)
		return;
	evtimer_del(&p->timer);
	evbuffer_free(p->data);
	free(p);
	tty->paste = NULL;
}

static void
tty_paste_timeout(__unused int fd, __unused short events, void *arg)
{
	tty_paste_cancel(arg);
}

static const char *
tty_paste_save(struct window_pane *wp, const char *data, size_t len)
{
	struct tty_paste_file	*f;
	int			 fd, error;
	FILE			*stream;

	if (len < 8 || memcmp(data, "\211PNG\r\n\032\n", 8) != 0)
		return (NULL);
	f = xcalloc(1, sizeof *f);
	memcpy(f->path, PASTE_PATH, sizeof f->path);
	fd = mkstemps(f->path, 4);
	if (fd == -1) {
		free(f);
		return (NULL);
	}
	stream = fdopen(fd, "wb");
	if (stream == NULL) {
		close(fd);
		error = 1;
	} else {
		error = (fwrite(data, 1, len, stream) != len);
		if (fclose(stream) != 0)
			error = 1;
	}
	if (error) {
		unlink(f->path);
		free(f);
		return (NULL);
	}
	f->next = wp->paste_files;
	wp->paste_files = f;
	return (f->path);
}

/* Pass through the same key queue and sanitization as bracketed paste. */
static void
tty_paste_key(struct client *c, key_code key, const char *buf, size_t len)
{
	struct key_event	*event;

	event = xcalloc(1, sizeof *event);
	event->key = key|KEYC_PASTE;
	event->buf = xmalloc(len);
	memcpy(event->buf, buf, len);
	event->len = len;
	if (!server_client_handle_key(c, event)) {
		free(event->buf);
		free(event);
	}
}

static void
tty_paste_deliver(struct tty *tty, struct window_pane *wp)
{
	struct tty_paste	*p = tty->paste;
	struct client		*c = tty->client;
	struct window_pane	*other;
	struct evbuffer		*in;
	const char		*data = EVBUFFER_DATA(p->data);
	size_t			 len = EVBUFFER_LENGTH(p->data);

	if (len == 0)
		return;
	if (p->png) {
		if (wp->fd == -1 || wp->flags & PANE_INPUTOFF ||
		    !TAILQ_EMPTY(&wp->modes))
			return;
		data = tty_paste_save(wp, data, len);
		if (data == NULL) {
			status_message_set(tty->client, -1, 1, 0, 0,
			    "Could not save clipboard PNG");
			return;
		}
		len = strlen(data);
	}

	/*
	 * Prompts need individual keys. For a pane, queue the entire payload
	 * as one paste event instead of allocating a key event per byte.
	 */
	if (c->prompt == NULL && wp->window->menu == NULL) {
		TAILQ_FOREACH(other, &wp->window->panes, entry) {
			if (window_pane_has_prompt(other))
				break;
		}
		if (other == NULL) {
			tty_paste_key(c, KEYC_PASTE_START, "\033[200~", 6);
			tty_paste_key(c, KEYC_NONE, data, len);
			tty_paste_key(c, KEYC_PASTE_END, "\033[201~", 6);
			return;
		}
	}

	/* Do not let clipboard contents terminate the prompt paste early. */
	if (memchr(data, '\033', len) != NULL)
		return;
	in = evbuffer_new();
	if (in == NULL)
		fatalx("evbuffer_new failed");
	evbuffer_add(in, "\033[200~", 6);
	evbuffer_add(in, data, len);
	evbuffer_add(in, "\033[201~", 6);
	evbuffer_add_buffer(in, tty->in);
	evbuffer_free(tty->in);
	tty->in = in;
}

/* Select a single MIME type and redeem the one-use paste grant. */
static int
tty_paste_request(struct tty *tty)
{
	static u_int		 next_id;
	struct tty_paste	*p = tty->paste;
	char			*list, *s, *query;
	int			 text = 0;

	evbuffer_add(p->data, "", 1);
	list = EVBUFFER_DATA(p->data);
	while ((s = strsep(&list, " \t\r\n")) != NULL) {
		if (strcmp(s, "image/png") == 0)
			p->png = 1;
		if (strcmp(s, "text/plain") == 0)
			text = 1;
	}
	if (!p->png && !text)
		return (-1);
	evbuffer_drain(p->data, EVBUFFER_LENGTH(p->data));
	p->phase = PASTE_WAIT;
	xsnprintf(p->id, sizeof p->id, "tmux%u", next_id++);
	xasprintf(&query, "\033]5522;type=read:id=%s:"
	    "name=UGFzdGUgZXZlbnQ=:pw=%s;%s\033\\",
	    p->id, p->password, p->png ? PASTE_PNG : PASTE_TEXT);
	tty_puts(tty, query);
	free(query);
	return (0);
}

static int
tty_paste_data(struct tty_paste *p, const char *mime, const char *payload)
{
	const char	*expected;
	size_t		 limit, size;
	u_char		*bytes;
	int		 n;

	if (p->phase == PASTE_LIST) {
		expected = "Lg=="; /* MIME list (.) */
		limit = 65536;
	} else {
		expected = p->png ? PASTE_PNG : PASTE_TEXT;
		limit = p->png ? 16 * 1024 * 1024 : OSC52_MAX_BYTES;
	}
	if (strcmp(mime, expected) != 0)
		return (-1);
	size = 3 * ((strlen(payload) + 3) / 4) + 1;
	bytes = xmalloc(size);
	n = b64_pton(payload, bytes, size);
	if (n < 0 || EVBUFFER_LENGTH(p->data) + n > limit) {
		free(bytes);
		return (-1);
	}
	evbuffer_add(p->data, bytes, n);
	free(bytes);
	return (0);
}

/* Unsolicited listings have no id. Only accept data for our own request. */
void
tty_paste_receive(struct tty *tty, const char *buf, size_t len)
{
	struct client		*c = tty->client;
	struct window_pane	*wp = c->session->curw->window->active;
	struct tty_paste	*p = tty->paste;
	struct timeval		 tv = { .tv_sec = 10 };
	char			*copy, *payload, *header, *field;
	const char		*status = "", *mime = "", *id = "", *pw = "";
	const char		*base64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
				    "abcdefghijklmnopqrstuvwxyz0123456789+/=";
	int			 is_read = 0;

	if (wp == NULL || (c->flags & (CLIENT_READONLY|CLIENT_UNATTACHEDFLAGS)) ||
	    memchr(buf, '\0', len) != NULL) {
		tty_paste_cancel(tty);
		return;
	}
	copy = payload = xmalloc(len + 1);
	memcpy(copy, buf, len);
	copy[len] = '\0';
	header = strsep(&payload, ";");
	while ((field = strsep(&header, ":")) != NULL) {
		if (strcmp(field, "type=read") == 0)
			is_read = 1;
		else if (strncmp(field, "status=", 7) == 0)
			status = field + 7;
		else if (strncmp(field, "mime=", 5) == 0)
			mime = field + 5;
		else if (strncmp(field, "pw=", 3) == 0)
			pw = field + 3;
		else if (strncmp(field, "id=", 3) == 0)
			id = field + 3;
	}
	if (!is_read)
		goto out;
	if (*id == '\0' && strcmp(status, "OK") == 0) {
		tty_paste_cancel(tty);
		if (*pw == '\0' || strlen(pw) >= sizeof p->password ||
		    pw[strspn(pw, base64)] != '\0')
			goto out;
		tty->paste = p = xcalloc(1, sizeof *p);
		p->pane = wp->id;
		strlcpy(p->password, pw, sizeof p->password);
		p->data = evbuffer_new();
		if (p->data == NULL)
			fatalx("evbuffer_new failed");
		evtimer_set(&p->timer, tty_paste_timeout, tty);
	} else if (p == NULL || strcmp(id, p->id) != 0)
		goto out;
	else if (p->pane != wp->id)
		goto cancel;
	else if (p->phase == PASTE_WAIT) {
		if (strcmp(status, "OK") != 0)
			goto cancel;
		p->phase = PASTE_READ;
	} else if (strcmp(status, "DATA") == 0) {
		if (payload == NULL)
			payload = "";
		if (tty_paste_data(p, mime, payload) != 0)
			goto cancel;
	} else if (strcmp(status, "DONE") == 0) {
		if (p->phase == PASTE_READ) {
			tty_paste_deliver(tty, wp);
			goto cancel;
		}
		if (tty_paste_request(tty) != 0)
			goto cancel;
	} else
		goto cancel;

	evtimer_add(&p->timer, &tv);
	goto out;

cancel:
	tty_paste_cancel(tty);
out:
	free(copy);
}
