/* The QuickJS ECMAScript backend heartbeat fuctionality. */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <sys/time.h>    /* setitimer(2) */
#include <signal.h>

#include "elinks.h"

#include "config/options.h"
#include "document/view.h"
#include "js/ecmascript.h"
#include "js/quickjs.h"
#include "js/quickjs/heartbeat.h"
#include "osdep/signals.h"
#include "session/session.h"
#include "util/lists.h"
#include "util/math.h"   /* int_upper_bound */
#include "util/memory.h"
#ifdef CONFIG_OS_MACOS
#include "osdep/macos/macos.h"
#endif
#include "viewer/text/vs.h"



static INIT_LIST_OF(struct heartbeat, heartbeats);

#if !defined(CONFIG_OS_DOS) && !defined(CONFIG_OS_WIN32) && !defined(CONFIG_OS_MACOS)
#define HEARTBEAT_TIMER
static struct itimerval heartbeat_timer = { { 1, 0 }, { 1, 0 } };
#endif


/* This callback is installed by JS_SetInterruptHandler.
 * Returning 1 terminates script execution immediately. */

int
js_heartbeat_callback(JSContext *ctx, void *opaque)
{
	ELOG
	/* The interpreter of the running context: @opaque is the one given
	 * to JS_SetInterruptHandler(), which is per runtime and so is the
	 * interpreter made last, not necessarily the one running. */
	struct ecmascript_interpreter *interpreter = (struct ecmascript_interpreter *)JS_GetContextOpaque(ctx);

	(void) opaque;
#ifdef CONFIG_OS_MACOS
	/* No SIGVTALRM: QuickJS calls this handler while a script runs, so
	 * end the script here once it has run for its time to live. */
	if (interpreter && interpreter->heartbeat && interpreter->heartbeat->ttl > 0) {
		struct heartbeat *hb = interpreter->heartbeat;

		if ((mac_ticks() - hb->start_ticks) / 60 >= (unsigned long) hb->ttl) {
			hb->ttl = 0;
			if (interpreter->vs
				&& interpreter->vs->doc_view
				&& interpreter->vs->doc_view->session
				&& interpreter->vs->doc_view->session->tab
				&& interpreter->vs->doc_view->session->tab->term) {
				struct session *ses = interpreter->vs->doc_view->session;

				ecmascript_timeout_dialog(ses->tab->term,
					get_opt_int("ecmascript.max_exec_time", ses));
			}
		}
	}
#endif

	if (!interpreter || !interpreter->heartbeat || interpreter->heartbeat->ttl > 0) {
		return 0;
	}
	return 1;
}

/* Callback for SIGVTALRM.  Go through all heartbeats, decrease each
 * one's TTL, and call JS_RequestInterruptCallback if a heartbeat's TTL
 * goes to 0. */
void
check_heartbeats(void *data)
{
	ELOG
	struct heartbeat *hb;

	foreach (hb, heartbeats) {
		assert(hb->interpreter);
		--hb->ttl;

		if (hb->ttl <= 0) {
			if (hb->interpreter->vs
				&& hb->interpreter->vs->doc_view
				&& hb->interpreter->vs->doc_view->session
				&& hb->interpreter->vs->doc_view->session->tab
				&& hb->interpreter->vs->doc_view->session->tab->term) {
				struct session *ses = hb->interpreter->vs->doc_view->session;
				struct terminal *term = ses->tab->term;
				int max_exec_time = get_opt_int("ecmascript.max_exec_time", ses);

				ecmascript_timeout_dialog(term, max_exec_time);
			}
		}
	}
#ifdef HEARTBEAT_TIMER
	install_signal_handler(SIGVTALRM, check_heartbeats, NULL, 1);
#endif
}

/* Create a new heartbeat for the given interpreter. */
struct heartbeat *
add_heartbeat(struct ecmascript_interpreter *interpreter)
{
	ELOG
	struct session *ses;
	struct heartbeat *hb;

	assert(interpreter);

	if (interpreter->heartbeat) {
		interpreter->heartbeat->ref_count++;
		return interpreter->heartbeat;
	}

	if (!interpreter->vs || !interpreter->vs->doc_view)
		ses = NULL;
	else
		ses = interpreter->vs->doc_view->session;

	hb = (struct heartbeat *)mem_alloc(sizeof(struct heartbeat));

	if (!hb) return NULL;

	hb->ttl = get_opt_int("ecmascript.max_exec_time", ses);
	hb->interpreter = interpreter;
	hb->ref_count = 1;
	add_to_list(heartbeats, hb);

#ifdef CONFIG_OS_MACOS
	hb->start_ticks = mac_ticks();
#endif
#ifdef HEARTBEAT_TIMER
	/* Update the heartbeat timer. */
	if (list_is_singleton(*hb)) {
		heartbeat_timer.it_value.tv_sec = 1;
		setitimer(ITIMER_VIRTUAL, &heartbeat_timer, NULL);
	}

	/* We install the handler every call to add_heartbeat instead of only on
	 * module initialisation because other code may set other handlers for
	 * the signal.  */
	install_signal_handler(SIGVTALRM, check_heartbeats, NULL, 1);
#endif
	return hb;
}

/* Destroy the given heartbeat. */
void
done_heartbeat(struct heartbeat *hb)
{
	ELOG
	if (!hb) return; /* add_heartbeat returned NULL */
	assert(hb->interpreter);

	if (--hb->ref_count > 0) {
		return;
	}

#ifdef HEARTBEAT_TIMER
	/* Stop the heartbeat timer if this heartbeat is the only one. */
	if (list_is_singleton(*hb)) {
		heartbeat_timer.it_value.tv_sec = 0;
		setitimer(ITIMER_VIRTUAL, &heartbeat_timer, NULL);
	}
#endif

	del_from_list(hb);
	hb->interpreter->heartbeat = NULL;
	mem_free(hb);
}
