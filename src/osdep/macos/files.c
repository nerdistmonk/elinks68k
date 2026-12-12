/* Files and directories for 68k Mac OS, on the File Manager.
 *
 * ELinks uses POSIX paths. "/Volume/Folder/file" is the HFS path
 * "Volume:Folder:file"; relative paths are resolved against the current
 * directory kept here (initially the application's folder). HFS names may
 * contain '/' but not ':', so a '/' in an HFS name is ':' in a POSIX path,
 * as on Mac OS X. "/" itself lists the mounted volumes. Full HFS paths are
 * limited to 255 bytes. */

#include <errno.h>
#include <fcntl.h>
#include <reent.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <utime.h>
#include <dirent.h>

#include <Files.h>
#include <Folders.h>
#include <OSUtils.h>
#include <Errors.h>

#include "osdep/macos/macintern.h"

#define MAC_EPOCH_OFFSET 2082844800UL	/* 1904-01-01 to 1970-01-01 */

/* Type and creator of the files ELinks creates (SimpleText text). */
#define MAC_FILE_TYPE		'TEXT'
#define MAC_FILE_CREATOR	'ttxt'

static char *cwd;
static mode_t cur_umask = 022;

int
mac_errno(short err)
{
	switch (err) {
	case noErr: return 0;
	case fnfErr:
	case dirNFErr:
	case nsvErr:
	case paramErr:
		return ENOENT;
	case bdNamErr: return EINVAL;
	case dupFNErr: return EEXIST;
	case fBsyErr: return EBUSY;
	case opWrErr:
	case permErr:
	case afpAccessDenied:
	case fLckdErr:
		return EACCES;
	case wPrErr:
	case vLckdErr:
		return EROFS;
	case tmfoErr: return EMFILE;
	case dskFulErr: return ENOSPC;
	case memFullErr: return ENOMEM;
	case badMovErr: return EINVAL;
	default: return EIO;
	}
}

static long
gmt_delta(void)
{
	MachineLocation loc;
	long delta;

	ReadLocation(&loc);
	delta = loc.u.gmtDelta & 0x00FFFFFF;
	if (delta & 0x00800000) delta |= 0xFF000000;	/* sign-extend */
	return delta;
}

time_t
mac_time_to_unix(unsigned long mactime)
{
	return (time_t) (mactime - MAC_EPOCH_OFFSET - gmt_delta());
}

unsigned long
mac_time_from_unix(time_t t)
{
	return (unsigned long) t + MAC_EPOCH_OFFSET + gmt_delta();
}

/* POSIX paths */

static const char *
get_cwd_posix(void)
{
	if (!cwd) {
		short vrefnum;
		long dirid;
		char buf[512];

		if (HGetVol(NULL, &vrefnum, &dirid) == noErr
		    && !mac_dir_to_posix(vrefnum, dirid, buf, sizeof(buf)))
			cwd = strdup(buf);
		if (!cwd) cwd = strdup("/");
	}
	return cwd ? cwd : "/";
}

/* Makes @path absolute and removes ".", ".." and empty components. The
 * result in @out never ends with '/', except for "/" itself. */
static int
normalize_path(const char *path, char *out, size_t size)
{
	char tmp[1024];
	size_t len = 0;
	const char *p;

	if (!path || !*path) {
		errno = ENOENT;
		return -1;
	}
	if (path[0] == '/') {
		if (strlen(path) >= sizeof(tmp)) goto toolong;
		strcpy(tmp, path);
	} else {
		const char *base = get_cwd_posix();

		if (strlen(base) + 1 + strlen(path) >= sizeof(tmp)) goto toolong;
		strcpy(tmp, base);
		strcat(tmp, "/");
		strcat(tmp, path);
	}

	out[0] = '\0';
	for (p = tmp; *p; ) {
		const char *end;
		size_t n;

		while (*p == '/') p++;
		if (!*p) break;
		end = strchr(p, '/');
		if (!end) end = p + strlen(p);
		n = end - p;

		if (n == 1 && p[0] == '.') {
			/* nothing */
		} else if (n == 2 && p[0] == '.' && p[1] == '.') {
			while (len > 0 && out[len - 1] != '/') len--;
			if (len > 0) len--;
			out[len] = '\0';
		} else {
			if (len + 1 + n >= size) goto toolong;
			out[len++] = '/';
			memcpy(out + len, p, n);
			len += n;
			out[len] = '\0';
		}
		p = end;
	}
	if (!len) {
		if (size < 2) goto toolong;
		strcpy(out, "/");
	}
	return 0;

toolong:
	errno = ENAMETOOLONG;
	return -1;
}

int
mac_path_to_hfs(const char *path, unsigned char hfs[256])
{
	char abs[1024];
	const char *p;
	size_t len = 0;
	int components = 0;

	if (normalize_path(path, abs, sizeof(abs))) return -1;
	if (!strcmp(abs, "/")) {
		errno = ENOENT;
		return -1;
	}

	for (p = abs + 1; *p; p++) {
		if (len >= 255) {
			errno = ENAMETOOLONG;
			return -1;
		}
		if (*p == '/') {
			hfs[++len] = ':';
			components++;
		} else {
			hfs[++len] = *p == ':' ? '/' : *p;
		}
	}
	/* A volume on its own needs the trailing colon. */
	if (!components) {
		if (len >= 255) {
			errno = ENAMETOOLONG;
			return -1;
		}
		hfs[++len] = ':';
	}
	hfs[0] = len;
	return 0;
}

int
mac_dir_to_posix(short vrefnum, long dirid, char *buf, size_t size)
{
	/* Walk up to the root, collecting names from the end of @buf. */
	char tmp[512];
	size_t pos = sizeof(tmp) - 1;
	CInfoPBRec pb;
	Str63 name;
	OSErr err;

	tmp[pos] = '\0';
	for (;;) {
		size_t n, i;

		memset(&pb, 0, sizeof(pb));
		pb.dirInfo.ioNamePtr = name;
		pb.dirInfo.ioVRefNum = vrefnum;
		pb.dirInfo.ioFDirIndex = -1;
		pb.dirInfo.ioDrDirID = dirid;
		err = PBGetCatInfoSync(&pb);
		if (err != noErr) {
			errno = mac_errno(err);
			return -1;
		}
		n = name[0];
		if (pos < n + 1) {
			errno = ENAMETOOLONG;
			return -1;
		}
		pos -= n;
		for (i = 0; i < n; i++)
			tmp[pos + i] = name[1 + i] == '/' ? ':' : name[1 + i];
		tmp[--pos] = '/';
		if (dirid == fsRtDirID) break;
		dirid = pb.dirInfo.ioDrParID;
	}

	if (sizeof(tmp) - 1 - pos >= size) {
		errno = ENAMETOOLONG;
		return -1;
	}
	strcpy(buf, tmp + pos);
	return 0;
}

int
mac_preferences_dir(char *buf, size_t size)
{
	short vrefnum;
	long dirid;
	OSErr err;

	err = FindFolder(kOnSystemDisk, kPreferencesFolderType, kCreateFolder,
			 &vrefnum, &dirid);
	if (err != noErr) {
		errno = mac_errno(err);
		return -1;
	}
	return mac_dir_to_posix(vrefnum, dirid, buf, size);
}

/* Catalog information for @path. */
static int
get_cat_info(const char *path, CInfoPBRec *pb, unsigned char hfs[256])
{
	FSSpec spec;
	OSErr err;

	if (mac_path_to_hfs(path, hfs)) return -1;
	memset(pb, 0, sizeof(*pb));
	pb->hFileInfo.ioNamePtr = hfs;
	pb->hFileInfo.ioFDirIndex = 0;
	err = PBGetCatInfoSync(pb);
	if (err != noErr) {
		errno = mac_errno(err);
		return -1;
	}
	/* With a full path, ioVRefNum stays 0; readdir() and st_dev need
	 * the real volume. */
	if (FSMakeFSSpec(0, 0, hfs, &spec) == noErr)
		pb->hFileInfo.ioVRefNum = spec.vRefNum;
	return 0;
}

static int
is_dir(const CInfoPBRec *pb)
{
	return (pb->hFileInfo.ioFlAttrib & ioDirMask) != 0;
}

static void
fill_stat(const CInfoPBRec *pb, struct stat *st)
{
	memset(st, 0, sizeof(*st));
	st->st_nlink = 1;
	st->st_dev = pb->hFileInfo.ioVRefNum;
	if (is_dir(pb)) {
		st->st_mode = S_IFDIR | 0755;
		st->st_ino = pb->dirInfo.ioDrDirID;
		st->st_mtime = mac_time_to_unix(pb->dirInfo.ioDrMdDat);
		st->st_ctime = mac_time_to_unix(pb->dirInfo.ioDrCrDat);
	} else {
		st->st_mode = S_IFREG | ((pb->hFileInfo.ioFlAttrib & 0x01) ? 0444 : 0644);
		st->st_ino = pb->hFileInfo.ioDirID;
		st->st_size = pb->hFileInfo.ioFlLgLen;
		st->st_mtime = mac_time_to_unix(pb->hFileInfo.ioFlMdDat);
		st->st_ctime = mac_time_to_unix(pb->hFileInfo.ioFlCrDat);
	}
	st->st_atime = st->st_mtime;
}

static int
is_root(const char *path)
{
	char abs[1024];

	return !normalize_path(path, abs, sizeof(abs)) && !strcmp(abs, "/");
}

/* Syscalls used by newlib */

int
_open_r(struct _reent *reent, const char *path, int flags, int mode)
{
	unsigned char hfs[256];
	CInfoPBRec pb;
	SInt8 perm;
	short refnum;
	int exists, fd;
	OSErr err;

	if (is_root(path)) {
		reent->_errno = EISDIR;
		return -1;
	}
	exists = !get_cat_info(path, &pb, hfs);
	if (!exists && errno != ENOENT) {
		reent->_errno = errno;
		return -1;
	}
	if (exists && is_dir(&pb)) {
		reent->_errno = EISDIR;
		return -1;
	}
	if (exists && (flags & O_CREAT) && (flags & O_EXCL)) {
		reent->_errno = EEXIST;
		return -1;
	}
	if (!exists) {
		if (!(flags & O_CREAT)) {
			reent->_errno = ENOENT;
			return -1;
		}
		err = HCreate(0, 0, hfs, MAC_FILE_CREATOR, MAC_FILE_TYPE);
		if (err != noErr) {
			reent->_errno = mac_errno(err);
			return -1;
		}
	}

	switch (flags & O_ACCMODE) {
	case O_RDONLY: perm = fsRdPerm; break;
	case O_WRONLY: perm = fsWrPerm; break;
	default: perm = fsRdWrPerm; break;
	}

	err = HOpenDF(0, 0, hfs, perm, &refnum);
	if (err == paramErr) err = HOpen(0, 0, hfs, perm, &refnum);
	if (err != noErr) {
		reent->_errno = mac_errno(err);
		return -1;
	}
	if ((flags & O_TRUNC) && (flags & O_ACCMODE) != O_RDONLY) {
		err = SetEOF(refnum, 0);
		if (err != noErr) {
			FSClose(refnum);
			reent->_errno = mac_errno(err);
			return -1;
		}
	}

	fd = mac_fd_alloc(MAC_FD_FILE);
	if (fd < 0) {
		FSClose(refnum);
		reent->_errno = errno;
		return -1;
	}
	mac_fd_set_file(fd, refnum, flags);
	return fd;
}

int
_stat_r(struct _reent *reent, const char *path, struct stat *st)
{
	unsigned char hfs[256];
	CInfoPBRec pb;

	if (is_root(path)) {
		memset(st, 0, sizeof(*st));
		st->st_mode = S_IFDIR | 0555;
		st->st_nlink = 1;
		return 0;
	}
	if (get_cat_info(path, &pb, hfs)) {
		reent->_errno = errno;
		return -1;
	}
	fill_stat(&pb, st);
	return 0;
}

int
lstat(const char *path, struct stat *st)
{
	return stat(path, st);
}

int
_mkdir_r(struct _reent *reent, const char *path, int mode)
{
	unsigned char hfs[256];
	long dirid;
	OSErr err;

	if (is_root(path)) {
		reent->_errno = EEXIST;
		return -1;
	}
	if (mac_path_to_hfs(path, hfs)) {
		reent->_errno = errno;
		return -1;
	}
	err = DirCreate(0, 0, hfs, &dirid);
	if (err != noErr) {
		reent->_errno = mac_errno(err);
		return -1;
	}
	return 0;
}

int
mkdir(const char *path, mode_t mode)
{
	return _mkdir_r(_REENT, path, mode);
}

int
_unlink_r(struct _reent *reent, const char *path)
{
	unsigned char hfs[256];
	CInfoPBRec pb;
	OSErr err;

	if (is_root(path)) {
		reent->_errno = EISDIR;
		return -1;
	}
	if (get_cat_info(path, &pb, hfs)) {
		reent->_errno = errno;
		return -1;
	}
	if (is_dir(&pb)) {
		reent->_errno = EISDIR;
		return -1;
	}
	err = HDelete(0, 0, hfs);
	if (err != noErr) {
		reent->_errno = mac_errno(err);
		return -1;
	}
	return 0;
}

int
rmdir(const char *path)
{
	unsigned char hfs[256];
	CInfoPBRec pb;
	OSErr err;

	if (get_cat_info(path, &pb, hfs)) return -1;
	if (!is_dir(&pb)) {
		errno = ENOTDIR;
		return -1;
	}
	err = HDelete(0, 0, hfs);
	if (err != noErr) {
		errno = (err == fBsyErr) ? ENOTEMPTY : mac_errno(err);
		return -1;
	}
	return 0;
}

/* The directory ID of the directory @dir refers to. */
static OSErr
fsspec_dir_id(const FSSpec *dir, long *id)
{
	CInfoPBRec pb;
	Str63 name;
	OSErr err;

	memcpy(name, dir->name, dir->name[0] + 1);
	memset(&pb, 0, sizeof(pb));
	pb.dirInfo.ioNamePtr = name;
	pb.dirInfo.ioVRefNum = dir->vRefNum;
	pb.dirInfo.ioDrDirID = dir->parID;
	pb.dirInfo.ioFDirIndex = 0;
	err = PBGetCatInfoSync(&pb);
	if (err != noErr) return err;
	if (!(pb.hFileInfo.ioFlAttrib & ioDirMask)) return dirNFErr;
	*id = pb.dirInfo.ioDrDirID;
	return noErr;
}

/* Splits the normalized absolute @path into its parent and last name. */
static int
split_path(const char *path, char *parent, size_t size, char *name, size_t namesize)
{
	char abs[1024];
	char *slash;

	if (normalize_path(path, abs, sizeof(abs))) return -1;
	slash = strrchr(abs, '/');
	if (!slash || !slash[1] || slash == abs) {
		/* "/" or a volume: cannot be renamed here. */
		errno = EINVAL;
		return -1;
	}
	if (strlen(slash + 1) >= namesize || (size_t) (slash - abs) >= size) {
		errno = ENAMETOOLONG;
		return -1;
	}
	strcpy(name, slash + 1);
	*slash = '\0';
	strcpy(parent, abs);
	return 0;
}

int
_rename_r(struct _reent *reent, const char *from, const char *to)
{
	char from_dir[1024], to_dir[1024], from_name[256], to_name[256];
	unsigned char hfs_from[256], hfs_to[256], hfs_dir[256], new_name[256];
	CInfoPBRec pb_from, pb_to;
	FSSpec spec;
	OSErr err;
	size_t i;

	if (split_path(from, from_dir, sizeof(from_dir), from_name, sizeof(from_name))
	    || split_path(to, to_dir, sizeof(to_dir), to_name, sizeof(to_name))
	    || get_cat_info(from, &pb_from, hfs_from)) {
		reent->_errno = errno;
		return -1;
	}

	/* POSIX rename() replaces an existing file. */
	if (!get_cat_info(to, &pb_to, hfs_to)) {
		if (is_dir(&pb_to) || is_dir(&pb_from)) {
			reent->_errno = is_dir(&pb_to) ? EISDIR : ENOTDIR;
			return -1;
		}
		err = HDelete(0, 0, hfs_to);
		if (err != noErr) {
			reent->_errno = mac_errno(err);
			return -1;
		}
	} else if (errno != ENOENT) {
		reent->_errno = errno;
		return -1;
	}

	/* FSSpec calls: HRename() rejects a plain new name (bdNamErr)
	 * when the old name is a full path. */
	err = FSMakeFSSpec(0, 0, hfs_from, &spec);
	if (err != noErr) {
		reent->_errno = mac_errno(err);
		return -1;
	}

	if (strcmp(from_dir, to_dir)) {
		FSSpec dir;
		long dir_id;

		if (mac_path_to_hfs(to_dir, hfs_dir)) {
			reent->_errno = errno;
			return -1;
		}
		err = FSMakeFSSpec(0, 0, hfs_dir, &dir);
		if (err == noErr) err = fsspec_dir_id(&dir, &dir_id);
		if (err == noErr) err = FSpCatMove(&spec, &dir);
		if (err != noErr) {
			reent->_errno = mac_errno(err);
			return -1;
		}
		/* The item is now in the target directory. */
		spec.parID = dir_id;
	}

	if (strcmp(from_name, to_name)) {
		new_name[0] = strlen(to_name);
		for (i = 0; i < new_name[0]; i++)
			new_name[1 + i] = to_name[i] == ':' ? '/' : to_name[i];
		err = FSpRename(&spec, new_name);
		if (err != noErr) {
			reent->_errno = mac_errno(err);
			return -1;
		}
	}
	return 0;
}

int
_link_r(struct _reent *reent, const char *from, const char *to)
{
	reent->_errno = EPERM;
	return -1;
}

int
creat(const char *path, mode_t mode)
{
	return open(path, O_WRONLY | O_CREAT | O_TRUNC, mode);
}

int
access(const char *path, int mode)
{
	struct stat st;

	if (stat(path, &st)) return -1;
	if ((mode & W_OK) && !(st.st_mode & 0200)) {
		errno = EACCES;
		return -1;
	}
	return 0;
}

int
chdir(const char *path)
{
	char abs[1024];
	struct stat st;
	char *dir;

	if (normalize_path(path, abs, sizeof(abs)) || stat(abs, &st)) return -1;
	if (!S_ISDIR(st.st_mode)) {
		errno = ENOTDIR;
		return -1;
	}
	dir = strdup(abs);
	if (!dir) {
		errno = ENOMEM;
		return -1;
	}
	free(cwd);
	cwd = dir;
	return 0;
}

char *
getcwd(char *buf, size_t size)
{
	const char *dir = get_cwd_posix();

	if (!buf) {
		buf = strdup(dir);
		if (!buf) errno = ENOMEM;
		return buf;
	}
	if (strlen(dir) >= size) {
		errno = ERANGE;
		return NULL;
	}
	strcpy(buf, dir);
	return buf;
}

mode_t
umask(mode_t mask)
{
	mode_t old = cur_umask;

	cur_umask = mask & 0777;
	return old;
}

int
utime(const char *path, const struct utimbuf *times)
{
	unsigned char hfs[256];
	CInfoPBRec pb;
	unsigned long mactime;
	OSErr err;

	if (get_cat_info(path, &pb, hfs)) return -1;
	mactime = mac_time_from_unix(times ? times->modtime : time(NULL));
	/* PBSetCatInfo needs the directory ID the item lives in. */
	pb.hFileInfo.ioDirID = 0;
	pb.hFileInfo.ioNamePtr = hfs;
	if (is_dir(&pb))
		pb.dirInfo.ioDrMdDat = mactime;
	else
		pb.hFileInfo.ioFlMdDat = mactime;
	err = PBSetCatInfoSync(&pb);
	if (err != noErr) {
		errno = mac_errno(err);
		return -1;
	}
	return 0;
}

char *
basename(char *path)
{
	char *end, *slash;

	if (!path || !*path) return ".";
	end = path + strlen(path) - 1;
	while (end > path && *end == '/') *end-- = '\0';
	if (end == path && *end == '/') return path;
	slash = strrchr(path, '/');
	return slash ? slash + 1 : path;
}

/* Directories */

struct elinks_mac_dir {
	short vrefnum;		/* 0 for "/", which lists the volumes */
	long dirid;
	short index;		/* next entry, after "." and ".." */
	int special;		/* "." and ".." returned so far */
	struct dirent entry;
};

DIR *
opendir(const char *path)
{
	unsigned char hfs[256];
	CInfoPBRec pb;
	DIR *dir;

	dir = calloc(1, sizeof(*dir));
	if (!dir) {
		errno = ENOMEM;
		return NULL;
	}
	if (!is_root(path)) {
		if (get_cat_info(path, &pb, hfs)) {
			free(dir);
			return NULL;
		}
		if (!is_dir(&pb)) {
			free(dir);
			errno = ENOTDIR;
			return NULL;
		}
		dir->vrefnum = pb.dirInfo.ioVRefNum;
		dir->dirid = pb.dirInfo.ioDrDirID;
	}
	dir->index = 1;
	return dir;
}

static void
set_entry_name(DIR *dir, const unsigned char *name)
{
	size_t i;

	for (i = 0; i < name[0]; i++)
		dir->entry.d_name[i] = name[1 + i] == '/' ? ':' : name[1 + i];
	dir->entry.d_name[name[0]] = '\0';
}

struct dirent *
readdir(DIR *dir)
{
	Str63 name;

	if (dir->special < 2) {
		strcpy(dir->entry.d_name, dir->special ? ".." : ".");
		dir->special++;
		return &dir->entry;
	}

	if (!dir->vrefnum) {
		HParamBlockRec pb;

		memset(&pb, 0, sizeof(pb));
		pb.volumeParam.ioNamePtr = name;
		pb.volumeParam.ioVolIndex = dir->index++;
		if (PBHGetVInfoSync(&pb) != noErr) return NULL;
	} else {
		CInfoPBRec pb;

		memset(&pb, 0, sizeof(pb));
		pb.hFileInfo.ioNamePtr = name;
		pb.hFileInfo.ioVRefNum = dir->vrefnum;
		pb.hFileInfo.ioDirID = dir->dirid;
		pb.hFileInfo.ioFDirIndex = dir->index++;
		if (PBGetCatInfoSync(&pb) != noErr) return NULL;
	}
	set_entry_name(dir, name);
	return &dir->entry;
}

int
closedir(DIR *dir)
{
	free(dir);
	return 0;
}
