/* malloc() for the Mac: dlmalloc (third_party/dlmalloc) over large NewPtr
 * blocks.
 *
 * Retro68's malloc() is one NewPtr per block. NewPtr walks the heap from
 * the bottom, so its cost grows with the number of live blocks; a 165 KB
 * page (about 62,000 allocations) took 22 minutes to render on a IIci.
 * dlmalloc asks the Memory Manager for 64 KB segments (and for one block
 * per request of 256 KB or more) and sub-allocates them itself. Large
 * blocks go back to the Memory Manager when freed; empty segments go back
 * when select() is about to sleep (mac_heap_trim()), so the Toolbox can
 * use memory ELinks no longer needs.
 *
 * dlmalloc's "mmap" is NewPtr, "munmap" DisposePtr (whole blocks only) and
 * "mremap" SetPtrSize in place. Trimming a segment's tail tries mremap
 * before munmap; shrinking with SetPtrSize always succeeds, so munmap is
 * never asked to free part of a block. Blocks are never adjacent (each has
 * a Memory Manager header), so dlmalloc never merges two of them into one
 * segment. */

#include <stddef.h>
#include <errno.h>
#include <reent.h>
#include <MacMemory.h>

#include "macintern.h"

#define MAC_MFAIL ((void *) ~(size_t) 0)

static void *
mac_mmap(size_t size)
{
	Ptr p = NewPtr((Size) size);

	return p ? (void *) p : MAC_MFAIL;
}

static int
mac_munmap(void *p, size_t size)
{
	(void) size;
	DisposePtr((Ptr) p);
	return 0;
}

static void *
mac_mremap(void *p, size_t old_size, size_t new_size, int may_move)
{
	(void) old_size;
	(void) may_move;
	SetPtrSize((Ptr) p, (Size) new_size);
	return MemError() == noErr ? p : MAC_MFAIL;
}

#define USE_DL_PREFIX 1
#define USE_LOCKS 0
#define HAVE_MORECORE 0
#define HAVE_MMAP 1
#define HAVE_MREMAP 1
#define MMAP_CLEARS 0
#define MMAP(s) mac_mmap(s)
#define DIRECT_MMAP(s) mac_mmap(s)
#define MUNMAP(a, s) mac_munmap((a), (s))
#define MREMAP(a, o, n, m) mac_mremap((a), (o), (n), (m))
#define LACKS_SYS_MMAN_H 1
#define NO_MALLINFO 1
#define NO_MALLOC_STATS 1
#define malloc_getpagesize ((size_t) 4096U)
/* Configuration that keeps the unused parts of malloc.c warning-free:
 * without DEBUG, assert() is empty and leaves `nfences` in add_segment()
 * set but unused, so reference the expression without evaluating it; and
 * with no <sys/mman.h>, MAP_ANONYMOUS selects the anonymous-mmap default
 * (never expanded, MMAP is ours) instead of a static /dev/zero fd. */
#define assert(x) ((void) sizeof(x))
#define MAP_ANONYMOUS 0

#include "../../../third_party/dlmalloc/malloc.c"

/* Set when memory may have been freed since the last trim. */
static int heap_freed;

void
mac_heap_trim(void)
{
	if (heap_freed) {
		heap_freed = 0;
		dlmalloc_trim(0);
	}
}

/* These replace Retro68's libretrocrt malloc.c; newlib's stdio uses the
 * reentrant forms. */

void *
malloc(size_t size)
{
	return dlmalloc(size);
}

void *
calloc(size_t count, size_t size)
{
	return dlcalloc(count, size);
}

void *
realloc(void *p, size_t size)
{
	heap_freed = 1;
	return dlrealloc(p, size);
}

void
free(void *p)
{
	heap_freed = 1;
	dlfree(p);
}

void *
memalign(size_t alignment, size_t size)
{
	return dlmemalign(alignment, size);
}

void *
_malloc_r(struct _reent *reent, size_t size)
{
	void *p = dlmalloc(size);

	if (!p) reent->_errno = ENOMEM;
	return p;
}

void *
_calloc_r(struct _reent *reent, size_t count, size_t size)
{
	void *p = dlcalloc(count, size);

	if (!p) reent->_errno = ENOMEM;
	return p;
}

void *
_realloc_r(struct _reent *reent, void *p, size_t size)
{
	void *q;

	heap_freed = 1;
	q = dlrealloc(p, size);

	if (!q && size) reent->_errno = ENOMEM;
	return q;
}

void
_free_r(struct _reent *reent, void *p)
{
	(void) reent;
	heap_freed = 1;
	dlfree(p);
}
