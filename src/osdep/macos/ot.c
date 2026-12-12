/* Open Transport for 68k Mac OS: TCP endpoints and DNS lookups behind plain
 * C calls (macintern.h), for the BSD socket layer in net.c and vfd.c.
 *
 * Endpoints are synchronous and non-blocking; their state is read with
 * OTLook() when ELinks asks. A notifier on each endpoint and DNS lookup
 * wakes the application (WakeUpProcess), so select() can sleep in
 * WaitNextEvent until something happens. Notifiers run at deferred task
 * time: they only set fields of their own context and call WakeUpProcess. */

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <OpenTransport.h>
#include <OpenTptInternet.h>
#include <Processes.h>

#include "osdep/macos/macintern.h"

/* Shared with every notifier. */
struct ot_wake {
	ProcessSerialNumber psn;
	volatile int activity;
};

enum sock_state { ST_IDLE, ST_CONNECTING, ST_CONNECTED, ST_CLOSED };

struct mac_socket {
	EndpointRef ep;
	enum sock_state state;
	int error;		/* for SO_ERROR, then for reads and writes */
	int eof;		/* the peer has closed its side */
	int wr_shut;		/* we have closed our side */
	int flow;		/* the last OTSnd was flow controlled */
	volatile int connect_event;	/* T_CONNECT came to the notifier */
	InetAddress peer;
	struct ot_wake *wake;
	struct mac_socket *next;
};

struct mac_dns {
	InetSvcRef svc;
	InetHostInfo info;
	volatile int done;
	volatile OTResult result;
	mac_dns_done_fn *fn;
	void *ctx;
	struct ot_wake *wake;
	struct mac_dns *next;
};

static int ot_state;	/* 0 not tried, 1 running, -1 unavailable */
static struct ot_wake wake;
static OTNotifyUPP endpoint_upp, dns_upp;
static struct mac_socket *sockets;
static struct mac_dns *lookups;

/* Notifiers */

static pascal void
endpoint_notifier(void *context, OTEventCode code, OTResult result, void *cookie)
{
	struct mac_socket *s = context;

	if (code == T_CONNECT) s->connect_event = 1;
	s->wake->activity = 1;
	WakeUpProcess(&s->wake->psn);
}

static pascal void
dns_notifier(void *context, OTEventCode code, OTResult result, void *cookie)
{
	struct mac_dns *d = context;

	if (code == T_DNRSTRINGTOADDRCOMPLETE) {
		d->result = result;
		d->done = 1;
	}
	d->wake->activity = 1;
	WakeUpProcess(&d->wake->psn);
}

/* Start-up */

static int
ot_ready(void)
{
	if (!ot_state) {
		if (InitOpenTransport() != kOTNoError) {
			ot_state = -1;
		} else {
			ot_state = 1;
			GetCurrentProcess(&wake.psn);
			endpoint_upp = NewOTNotifyUPP(endpoint_notifier);
			dns_upp = NewOTNotifyUPP(dns_notifier);
			/* An application must close Open Transport before it
			 * quits; _exit() (sys.c) calls mac_net_done() too. */
			atexit(mac_net_done);
		}
	}
	return ot_state > 0;
}

void
mac_net_done(void)
{
	struct mac_socket *s;

	if (ot_state <= 0) return;
	/* The descriptors keep their sockets until close(); only the
	 * endpoints go. */
	for (s = sockets; s; s = s->next) {
		OTRemoveNotifier(s->ep);
		OTCloseProvider(s->ep);
		s->ep = NULL;
		s->state = ST_CLOSED;
		if (!s->error) s->error = ENETDOWN;
		s->eof = 1;
	}
	while (lookups) {
		struct mac_dns *d = lookups;

		lookups = d->next;
		OTCloseProvider(d->svc);
		free(d);
	}
	CloseOpenTransport();
	ot_state = -1;
}

int
mac_net_busy(void)
{
	return sockets != NULL || lookups != NULL;
}

int
mac_net_activity(int clear)
{
	int a = wake.activity;

	if (clear) wake.activity = 0;
	return a;
}

/* Errors */

static int
ot_errno(OSStatus err)
{
	switch (err) {
	case kOTNoDataErr: return EAGAIN;
	case kOTFlowErr: return EAGAIN;
	case kOTOutOfMemoryErr: return ENOMEM;	/* = kENOMEMErr */
	case kOTBadAddressErr: case kEADDRNOTAVAILErr: return EADDRNOTAVAIL;
	case kOTAddressBusyErr: case kEADDRINUSEErr: return EADDRINUSE;
	case kOTBadNameErr: return ENOENT;
	case kOTOutStateErr: return ENOTCONN;
	case kOTNotSupportedErr: return EOPNOTSUPP;
	case kEINVALErr: return EINVAL;
	case kEPIPEErr: return EPIPE;
	case kENETDOWNErr: return ENETDOWN;
	case kENETUNREACHErr: return ENETUNREACH;
	case kECONNRESETErr: return ECONNRESET;
	case kETIMEDOUTErr: return ETIMEDOUT;
	case kECONNREFUSEDErr: return ECONNREFUSED;
	case kEHOSTDOWNErr: return EHOSTDOWN;
	case kEHOSTUNREACHErr: return EHOSTUNREACH;
	default: return EIO;
	}
}

/* Endpoints */

void *
mac_sock_open(int *err)
{
	struct mac_socket *s;
	OSStatus status;

	if (!ot_ready()) {
		*err = ENETDOWN;
		return NULL;
	}
	s = calloc(1, sizeof(*s));
	if (!s) {
		*err = ENOMEM;
		return NULL;
	}
	s->wake = &wake;
	s->ep = OTOpenEndpoint(OTCreateConfiguration(kTCPName), 0, NULL, &status);
	if (status != kOTNoError) {
		free(s);
		*err = status == kOTBadConfigurationErr ? ENETDOWN : ot_errno(status);
		return NULL;
	}
	OTSetSynchronous(s->ep);
	OTSetNonBlocking(s->ep);
	OTInstallNotifier(s->ep, endpoint_upp, s);
	s->next = sockets;
	sockets = s;
	return s;
}

void
mac_sock_close(void *handle)
{
	struct mac_socket *s = handle, **p;

	for (p = &sockets; *p; p = &(*p)->next) {
		if (*p == s) {
			*p = s->next;
			break;
		}
	}
	if (s->ep) {
		OTRemoveNotifier(s->ep);
		if (s->state == ST_CONNECTED && !s->wr_shut)
			OTSndOrderlyDisconnect(s->ep);
		OTCloseProvider(s->ep);
	}
	free(s);
}

/* Handles the endpoint's pending event, if any. Data is left for reads; an
 * orderly release is taken only once all data has been read. */
static void
sock_poll(struct mac_socket *s)
{
	OTResult event;

	if (!s->ep) return;
	if (s->state == ST_CONNECTING && s->connect_event) {
		OSStatus err;

		s->connect_event = 0;
		err = OTRcvConnect(s->ep, NULL);
		if (err == kOTNoError) {
			s->state = ST_CONNECTED;
		} else if (err != kOTNoDataErr && err != kOTLookErr) {
			s->state = ST_CLOSED;
			s->error = ECONNREFUSED;
		}
	}
	for (;;) {
		event = OTLook(s->ep);
		switch (event) {
		case T_CONNECT:
			s->connect_event = 0;
			if (OTRcvConnect(s->ep, NULL) == kOTNoError) {
				s->state = ST_CONNECTED;
			} else {
				s->state = ST_CLOSED;
				s->error = ECONNREFUSED;
			}
			continue;
		case T_DISCONNECT:
			OTRcvDisconnect(s->ep, NULL);
			s->error = s->state == ST_CONNECTING ? ECONNREFUSED : ECONNRESET;
			s->state = ST_CLOSED;
			s->eof = 1;
			return;
		case T_ORDREL: {
			OTByteCount n;

			if (OTCountDataBytes(s->ep, &n) == kOTNoError && n > 0)
				return;
			OTRcvOrderlyDisconnect(s->ep);
			s->eof = 1;
			if (s->wr_shut) s->state = ST_CLOSED;
			return;
		}
		case T_GODATA:
			s->flow = 0;
			continue;
		default:
			return;
		}
	}
}

int
mac_sock_connect(void *handle, unsigned long ip, unsigned short port)
{
	struct mac_socket *s = handle;
	TCall call;
	OSStatus err;

	if (!s->ep) return ENETDOWN;
	if (s->state != ST_IDLE) return s->state == ST_CONNECTING ? EALREADY : EISCONN;

	err = OTBind(s->ep, NULL, NULL);
	if (err != kOTNoError) return ot_errno(err);

	OTInitInetAddress(&s->peer, port, ip);
	memset(&call, 0, sizeof(call));
	call.addr.buf = (UInt8 *) &s->peer;
	call.addr.len = sizeof(s->peer);

	/* A synchronous OTConnect waits for the connection even on a
	 * non-blocking endpoint, which freezes the Mac until the peer answers
	 * or TCP gives up. Asynchronously it returns at once and T_CONNECT
	 * comes to the notifier; sock_poll() completes it. The endpoint stays
	 * asynchronous and non-blocking: OTRcv and OTSnd return
	 * kOTNoDataErr and kOTFlowErr as before. */
	OTSetAsynchronous(s->ep);
	s->state = ST_CONNECTING;
	err = OTConnect(s->ep, &call, NULL);
	if (err == kOTNoError || err == kOTNoDataErr || err == kOTLookErr) {
		sock_poll(s);
		if (s->state == ST_CONNECTED) return 0;
		if (s->state == ST_CLOSED) return s->error;
		return EINPROGRESS;
	}
	s->state = ST_CLOSED;
	return ot_errno(err);
}

int
mac_sock_error(void *handle)
{
	struct mac_socket *s = handle;
	int err;

	sock_poll(s);
	if (s->state == ST_CONNECTING) return EINPROGRESS;
	err = s->state == ST_CONNECTED ? 0 : s->error;
	return err;
}

long
mac_sock_read(void *handle, void *buf, size_t len)
{
	struct mac_socket *s = handle;
	OTFlags flags;
	OTResult n;

	if (!len) return 0;
	if (!s->ep) return -(s->error ? s->error : ENETDOWN);
	for (;;) {
		if (s->state == ST_CONNECTING || s->state == ST_IDLE) return -ENOTCONN;
		n = OTRcv(s->ep, buf, len, &flags);
		if (n >= 0) return n;
		if (n == kOTLookErr) {
			int was_eof = s->eof;

			sock_poll(s);
			if (s->eof && was_eof) break;
			if (s->eof || s->state == ST_CLOSED) {
				/* Data may still be queued before the release. */
				OTByteCount left;

				if (s->state != ST_CLOSED
				    && OTCountDataBytes(s->ep, &left) == kOTNoError
				    && left > 0)
					continue;
				break;
			}
			continue;
		}
		if (n == kOTNoDataErr) {
			sock_poll(s);
			if (s->eof) break;
			return -EAGAIN;
		}
		if (n == kOTOutStateErr && (s->eof || s->state == ST_CLOSED)) break;
		return -ot_errno(n);
	}
	/* End of data: a reset is an error, an orderly release is EOF. */
	if (s->error == ECONNRESET) return -ECONNRESET;
	return 0;
}

long
mac_sock_write(void *handle, const void *buf, size_t len)
{
	struct mac_socket *s = handle;
	OTResult n;

	if (!len) return 0;
	for (;;) {
		if (s->wr_shut) return -EPIPE;
		if (s->state == ST_CLOSED) return -(s->error ? s->error : EPIPE);
		if (s->state != ST_CONNECTED) return -ENOTCONN;
		n = OTSnd(s->ep, (void *) buf, len, 0);
		if (n >= 0) return n;
		if (n == kOTFlowErr) {
			s->flow = 1;
			return -EAGAIN;
		}
		if (n == kOTLookErr) {
			OTResult event = OTLook(s->ep);

			sock_poll(s);
			/* T_DATA or an orderly release do not stop sending. */
			if (event == T_DATA || event == T_EXDATA) return -EAGAIN;
			continue;
		}
		return -ot_errno(n);
	}
}

int
mac_sock_readable(void *handle)
{
	struct mac_socket *s = handle;
	OTByteCount n;

	sock_poll(s);
	if (s->state == ST_CONNECTING || s->state == ST_IDLE) return 0;
	if (s->eof || s->state == ST_CLOSED) return 1;
	return OTCountDataBytes(s->ep, &n) == kOTNoError && n > 0;
}

int
mac_sock_writable(void *handle)
{
	struct mac_socket *s = handle;

	sock_poll(s);
	switch (s->state) {
	case ST_CONNECTING: return 0;
	case ST_CONNECTED: return !s->flow;
	default: return 1;	/* the next call reports the error */
	}
}

int
mac_sock_shutdown(void *handle, int how)
{
	struct mac_socket *s = handle;

	if (s->state != ST_CONNECTED) return ENOTCONN;
	if (how != 0 && !s->wr_shut) {
		OSStatus err = OTSndOrderlyDisconnect(s->ep);

		if (err != kOTNoError && err != kOTLookErr) return ot_errno(err);
		s->wr_shut = 1;
	}
	return 0;
}

int
mac_sock_peer(void *handle, unsigned long *ip, unsigned short *port)
{
	struct mac_socket *s = handle;

	if (s->state == ST_IDLE) return ENOTCONN;
	*ip = s->peer.fHost;
	*port = s->peer.fPort;
	return 0;
}

int
mac_sock_local(void *handle, unsigned long *ip, unsigned short *port)
{
	struct mac_socket *s = handle;
	InetAddress addr;
	TBind bound;
	OSStatus err;

	if (!s->ep) return ENOTCONN;
	memset(&addr, 0, sizeof(addr));
	memset(&bound, 0, sizeof(bound));
	bound.addr.buf = (UInt8 *) &addr;
	bound.addr.maxlen = sizeof(addr);
	/* Asynchronously the answer would come later, to the notifier. */
	OTSetSynchronous(s->ep);
	err = OTGetProtAddress(s->ep, &bound, NULL);
	if (s->state != ST_IDLE) OTSetAsynchronous(s->ep);
	if (err != kOTNoError) return ot_errno(err);
	*ip = addr.fHost;
	*port = addr.fPort;
	return 0;
}

/* DNS */

static void
copy_addrs(const InetHostInfo *info, unsigned long *addrs, int *n, int max)
{
	int i;

	*n = 0;
	for (i = 0; i < kMaxHostAddrs && *n < max && info->addrs[i]; i++)
		addrs[(*n)++] = info->addrs[i];
}

int
mac_dns_start(const char *name, mac_dns_done_fn *fn, void *ctx)
{
	struct mac_dns *d;
	OSStatus err;

	if (!ot_ready()) return ENETDOWN;
	d = calloc(1, sizeof(*d));
	if (!d) return ENOMEM;
	d->fn = fn;
	d->ctx = ctx;
	d->wake = &wake;

	d->svc = OTOpenInternetServices(kDefaultInternetServicesPath, 0, &err);
	if (err != kOTNoError) {
		free(d);
		return ot_errno(err);
	}
	OTInstallNotifier(d->svc, dns_upp, d);
	OTSetAsynchronous(d->svc);
	err = OTInetStringToAddress(d->svc, (char *) name, &d->info);
	if (err != kOTNoError) {
		OTCloseProvider(d->svc);
		free(d);
		return ot_errno(err);
	}
	d->next = lookups;
	lookups = d;
	return 0;
}

void
mac_dns_poll(void)
{
	struct mac_dns **p = &lookups;

	while (*p) {
		struct mac_dns *d = *p;
		unsigned long addrs[kMaxHostAddrs];
		int n = 0;

		if (!d->done) {
			p = &d->next;
			continue;
		}
		*p = d->next;
		OTCloseProvider(d->svc);
		if (d->result == kOTNoError)
			copy_addrs(&d->info, addrs, &n, kMaxHostAddrs);
		d->fn(d->ctx, addrs, n);
		free(d);
	}
}

int
mac_dns_lookup(const char *name, unsigned long *addrs, int max)
{
	InetSvcRef svc;
	InetHostInfo info;
	OSStatus err;
	int n;

	if (!ot_ready()) return -1;
	svc = OTOpenInternetServices(kDefaultInternetServicesPath, 0, &err);
	if (err != kOTNoError) return -1;
	err = OTInetStringToAddress(svc, (char *) name, &info);
	OTCloseProvider(svc);
	if (err != kOTNoError) return -1;
	copy_addrs(&info, addrs, &n, max);
	return n;
}
