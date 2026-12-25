/* Directory Opus 5, previews of the entries of an archive (AxRT). AROS Public
 * License 1.1. A lister asks for the entries that its Preview shows
 * (dopus/linux_handler_preview.h). They are unpacked between the messages of
 * the lister: a message stops the unpacking, which starts again after it. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <sys/mman.h>

#include "XADopus.h"
#include "XADopus_linux.h"
#include <dopus/linux_mounts.h>
#include <dopus/path_size.h>

// A larger entry has no preview: it would take long and fill /tmp
#define PREVIEW_MAX_BYTES (256 << 20)

struct preview_output
{
	struct xoData *data;
	int fd;
	xadERROR error;
};

static BOOL queue_request(struct xoData *data, struct Message *msg)
{
	LinuxPreviewRequest **link = &data->previews;

	if (!msg->mn_Node.ln_Name || strcmp(msg->mn_Node.ln_Name, LINUX_PREVIEW_NAME))
		return FALSE;
	while (*link)
		link = &(*link)->next;
	*link = (LinuxPreviewRequest *)msg;
	return TRUE;
}

struct Message *xad_next_message(struct xoData *data)
{
	struct Message *msg = data->message;

	data->message = NULL;
	while (!msg && (msg = GetMsg(data->mp)))
		if (queue_request(data, msg))
			msg = NULL;
	return msg;
}

/* TRUE when the lister dropped the entry or has another message, which the
 * loop of the module takes next */
static BOOL stop_preview(void *arg)
{
	struct xoData *data = arg;

	if (!data->message)
		data->message = xad_next_message(data);
	return data->message || DOPUS_ATOMIC_LOAD(data->previews->cancelled);
}

static xadERROR write_output(struct preview_output *output, struct xadHookParam *param)
{
	const char *buffer = param->xhp_BufferPtr;
	size_t left = param->xhp_BufferSize;
	off_t pos = param->xhp_DataPos;

	if (stop_preview(output->data))
		return XADERR_BREAK;
	if (pos + left > PREVIEW_MAX_BYTES)
		return XADERR_OUTPUT;
	while (left)
	{
		ssize_t done = pwrite(output->fd, buffer, left, pos);
		if (done < 0 && errno == EINTR)
			continue;
		if (done <= 0)
			return XADERR_OUTPUT;
		buffer += done;
		pos += done;
		left -= done;
	}
	param->xhp_DataPos = pos;
	return XADERR_OK;
}

static ULONG LIBFUNC output_hook(REG(a0, struct Hook *hook), REG(a2, APTR info), REG(a1, struct xadHookParam *param))
{
	switch (param->xhp_Command)
	{
	case XADHC_WRITE:
		return write_output(hook->h_Data, param);
	case XADHC_SEEK:
		param->xhp_DataPos += param->xhp_CommandData;
		return XADERR_OK;
	case XADHC_INIT:
		param->xhp_DataPos = 0;
		return XADERR_OK;
	case XADHC_ABORT:
	case XADHC_FREE:
		return XADERR_OK;
	}
	return XADERR_NOTSUPPORTED;
}

static struct Tree *find_entry(struct xoData *data, const char *path)
{
	size_t length = strlen(data->listpath);
	struct Tree *entry = data->cur->Child;

	// The lister may have asked before it learned of another directory
	if (strncmp(path, data->listpath, length))
		return NULL;
	path += length + (path[length] == '/');
	while (entry && strcmp(entry->fib.fib_FileName, path))
		entry = entry->Next;
	return entry;
}

static void count_drawer(LinuxPreviewRequest *request, const struct Tree *drawer, BOOL top)
{
	const struct Tree *entry;

	for (entry = drawer->Child; entry; entry = entry->Next)
	{
		if (entry->fib.fib_DirEntryType > 0)
		{
			request->folders += top;
			count_drawer(request, entry, FALSE);
			continue;
		}
		request->files += top;
		if (entry->xfi->xfi_Flags & XADFIF_NOUNCRUNCHSIZE)
			request->partial = TRUE;
		else
			request->bytes += entry->xfi->xfi_Size;
	}
}

/* A file without a name, which is gone with its last descriptor */
static int open_output(void)
{
	const char *dir = getenv("TMPDIR");
	int fd = open(dir && *dir ? dir : "/tmp", O_TMPFILE | O_RDWR | O_CLOEXEC, 0600);

	return fd >= 0 ? fd : memfd_create("dopus-archive", MFD_CLOEXEC);
}

static BOOL unpack(struct xoData *data, LinuxPreviewRequest *request, const struct Tree *entry)
{
	struct preview_output output = {data, open_output()};
	struct Hook hook = {.h_Entry = (HOOKFUNC)HookEntry, .h_SubEntry = (HOOKFUNC)output_hook, .h_Data = &output};
	xadERROR error;

	if (output.fd < 0)
		return FALSE;
	xad_linux_stop(data->ArcInf, stop_preview, data);
	// A password that Copy asked for also serves here; Preview asks for none
	error = xadFileUnArc(data->ArcInf,
						 XAD_ENTRYNUMBER,
						 entry->xfi->xfi_EntryNumber,
						 XAD_OUTHOOK,
						 (IPTR)&hook,
						 (*data->password) ? XAD_PASSWORD : TAG_IGNORE,
						 (IPTR)data->password,
						 TAG_DONE);
	xad_linux_stop(data->ArcInf, NULL, NULL);
	if (error)
		close(output.fd);
	else
		request->fd = output.fd;
	return !error;
}

static BOOL preview_allowed(struct xoData *data, const LinuxPreviewRequest *request)
{
	char *buf = AllocVec(2 * DOPUS_PATH_SIZE, 0);
	BOOL allowed =
		buf &&
		linux_mount_object_path(
			data->arcname, buf, DOPUS_PATH_SIZE, buf + DOPUS_PATH_SIZE, DOPUS_PATH_SIZE, linux_mount_to_host) &&
		request->allowed(buf + DOPUS_PATH_SIZE, stop_preview, data);

	FreeVec(buf);
	return allowed;
}

static BOOL answer(struct xoData *data, LinuxPreviewRequest *request)
{
	const struct Tree *entry = find_entry(data, request->path);

	if (!entry || (entry->fib.fib_DirEntryType > 0) != !!request->folder || !preview_allowed(data, request))
		return FALSE;
	if (request->folder)
	{
		count_drawer(request, entry, TRUE);
		return TRUE;
	}
	return !(entry->xfi->xfi_Flags & XADFIF_NOUNCRUNCHSIZE ? 0 : entry->xfi->xfi_Size > PREVIEW_MAX_BYTES) &&
		   unpack(data, request, entry);
}

static void finish(struct xoData *data, BOOL ready)
{
	LinuxPreviewRequest *request = data->previews;

	data->previews = request->next;
	DOPUS_ATOMIC_STORE(request->state, ready ? LINUX_PREVIEW_READY : LINUX_PREVIEW_FAILED);
	linux_preview_release(request);
}

void xad_wait_message(struct xoData *data)
{
	while (data->previews)
	{
		BOOL ready = !stop_preview(data) && answer(data, data->previews);
		// Keep the request for after the message, unless it is done with
		if (!ready && data->message && !DOPUS_ATOMIC_LOAD(data->previews->cancelled))
			return;
		finish(data, ready);
	}
	if (!data->message)
		Wait(1L << data->mp->mp_SigBit);
}

void xad_end_previews(struct xoData *data)
{
	while (data->previews)
		finish(data, FALSE);
}
