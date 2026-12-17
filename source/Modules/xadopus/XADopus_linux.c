/* Linux archive reader for the XAD lister. XAD still owns the file list,
 * destination, progress hook and overwrite decisions. An encrypted entry
 * (ZIP with ZipCrypto or AES, 7z, RAR) asks XADopus for the password
 * (XADERR_PASSWORD); its retry brings it as xai_Password. */
#define _GNU_SOURCE
#include <archive.h>
#include <archive_entry.h>
#include <locale.h>
#include <stdint.h>
#include <stdio.h>

#include "module_deps.h"

struct linux_archive
{
	struct archive *reader;
	locale_t utf8;
	BPTR file;
	uint64_t ordinal;
	char password[512];	 // the passphrase of the reader, "" for none
	char buffer[32768];
	unsigned char output[32768];
};

static int next_header(struct linux_archive *input, struct archive_entry **entry, const char **name)
{
	/* libarchive converts Unicode archive names to the calling
	   thread's locale, which can still be C under AxRuntime. */
	locale_t previous = input->utf8 ? uselocale(input->utf8) : (locale_t)0;
	int result = archive_read_next_header(input->reader, entry);
	if (name)
		*name = result == ARCHIVE_OK ? archive_entry_pathname(*entry) : NULL;
	if (previous)
		uselocale(previous);
	return result;
}

static la_ssize_t read_archive(struct archive *reader, void *arg, const void **buffer)
{
	struct linux_archive *input = arg;
	(void)reader;

	*buffer = input->buffer;
	return Read(input->file, input->buffer, sizeof(input->buffer));
}

static la_int64_t seek_archive(struct archive *reader, void *arg, la_int64_t offset, int whence)
{
	struct linux_archive *input = arg;
	LONG mode = whence == SEEK_SET ? OFFSET_BEGINNING : whence == SEEK_END ? OFFSET_END : OFFSET_CURRENT;
	(void)reader;

	if (Seek64(input->file, offset, mode) < 0)
		return ARCHIVE_FATAL;
	return Seek64(input->file, 0, OFFSET_CURRENT);
}

static xadERROR start_reader(struct linux_archive *input)
{
	if (input->reader)
		archive_read_free(input->reader);
	input->reader = NULL;
	input->ordinal = 0;
	if (Seek64(input->file, 0, OFFSET_BEGINNING) < 0)
		return XADERR_INPUT;
	if (!(input->reader = archive_read_new()))
		return XADERR_NOMEMORY;

	archive_read_support_filter_gzip(input->reader);
	archive_read_support_filter_bzip2(input->reader);
	archive_read_support_filter_xz(input->reader);
	archive_read_support_filter_zstd(input->reader);
	archive_read_support_format_tar(input->reader);
	archive_read_support_format_zip(input->reader);
	archive_read_support_format_7zip(input->reader);
	archive_read_support_format_rar(input->reader);
	archive_read_support_format_rar5(input->reader);
	archive_read_support_format_raw(input->reader);
	archive_read_set_seek_callback(input->reader, seek_archive);
	if (input->password[0] && archive_read_add_passphrase(input->reader, input->password) != ARCHIVE_OK)
		return XADERR_NOMEMORY;
	if (archive_read_open(input->reader, input, NULL, read_archive, NULL) != ARCHIVE_OK)
		return XADERR_FILETYPE;
	return XADERR_OK;
}

static void close_linux_archive(struct xadArchiveInfo *info)
{
	struct linux_archive *input = info->xai_PrivateClient;

	if (input->reader)
		archive_read_free(input->reader);
	if (input->utf8)
		freelocale(input->utf8);
	Close(input->file);
	FreeVec(input);
	info->xai_PrivateClient = NULL;
}

static xadERROR extract_linux_entry(struct xadArchiveInfo *info)
{
	struct linux_archive *input = info->xai_PrivateClient;
	struct archive_entry *entry;
	const char *password = info->xai_Password ? (const char *)info->xai_Password : "";
	uint64_t target;
	la_ssize_t size;
	xadERROR error;
	BOOL new_password = strcmp(password, input->password) != 0;

	memcpy(&target, info->xai_CurFile->xfi_PrivateInfo, sizeof(target));
	if (new_password)
		snprintf(input->password, sizeof(input->password), "%s", password);
	if (!input->reader || target <= input->ordinal || new_password)
	{
		if ((error = start_reader(input)))
			return error;
	}
	do
	{
		if (next_header(input, &entry, NULL) != ARCHIVE_OK)
			return XADERR_DECRUNCH;
		++input->ordinal;
	} while (input->ordinal < target);

	// An encrypted entry needs the password; a wrong one fails the reading
	if (archive_entry_is_encrypted(entry) > 0 && !input->password[0])
		return XADERR_PASSWORD;
	while ((size = archive_read_data(input->reader, input->output, sizeof(input->output))) > 0)
	{
		if ((error = xadHookAccess(XADAC_WRITE, size, input->output, info)))
			return error;
	}
	if (size < 0)
		return (archive_entry_is_encrypted(entry) > 0) ? XADERR_PASSWORD : XADERR_DECRUNCH;
	return XADERR_OK;
}

static struct xadClient linux_archive_client = {
	.xc_Version = XADCLIENT_VERSION,
	.xc_Flags = XADCF_FILEARCHIVER | XADCF_FREEFILEINFO,
	.xc_ArchiverName = (xadSTRPTR) "libarchive",
	.xc_UnArchive = extract_linux_entry,
	.xc_Free = close_linux_archive,
};

static xadERROR add_linux_entry(struct xadArchiveInfo *info,
								struct archive_entry *entry,
								const char *name,
								size_t length,
								uint64_t ordinal)
{
	struct xadFileInfo *file;
	la_int64_t size = archive_entry_size(entry);
	int type = archive_entry_filetype(entry);

	if (length >= 512 || (type != AE_IFREG && type != AE_IFDIR) || archive_entry_hardlink(entry) ||
		archive_entry_symlink(entry))
		return XADERR_OK;

	file = xadAllocObject(XADOBJ_FILEINFO, XAD_OBJNAMESIZE, length + 1, XAD_OBJPRIVINFOSIZE, sizeof(ordinal), TAG_DONE);
	if (!file)
		return XADERR_NOMEMORY;
	memcpy(file->xfi_FileName, name, length);
	file->xfi_FileName[length] = 0;
	memcpy(file->xfi_PrivateInfo, &ordinal, sizeof(ordinal));
	if (type == AE_IFDIR)
		file->xfi_Flags |= XADFIF_DIRECTORY;
	if (!archive_entry_size_is_set(entry) || size < 0 || size > UINT32_MAX)
		file->xfi_Flags |= XADFIF_NOUNCRUNCHSIZE;
	else
		file->xfi_Size = (xadSize)size;

	if (archive_entry_mtime_is_set(entry))
		xadConvertDates(
			XAD_DATEUNIX, (IPTR)archive_entry_mtime(entry), XAD_GETDATEXADDATE, (IPTR)&file->xfi_Date, TAG_DONE);
	else
		file->xfi_Flags |= XADFIF_NODATE;
	xadConvertProtection(
		XAD_PROTUNIX, archive_entry_perm(entry), XAD_GETPROTAMIGA, (IPTR)&file->xfi_Protection, TAG_DONE);
	return xadAddFileEntry(file, info, TAG_DONE);
}

xadERROR xad_linux_open(struct xadArchiveInfo *info, const char *path)
{
	struct linux_archive *input;
	struct archive_entry *entry;
	xadERROR error;
	int result, format, filter;

	if (!(input = AllocVec(sizeof(*input), MEMF_CLEAR)))
		return XADERR_NOMEMORY;
	if (!(input->file = Open((STRPTR)path, MODE_OLDFILE)))
	{
		FreeVec(input);
		return XADERR_OPENFILE;
	}

	info->xai_Client = &linux_archive_client;
	info->xai_PrivateClient = input;
	input->utf8 = newlocale(LC_CTYPE_MASK, "C.UTF-8", (locale_t)0);
	error = start_reader(input);
	if (!error)
	{
		const char *name;
		result = next_header(input, &entry, &name);
		format = archive_format(input->reader) & ARCHIVE_FORMAT_BASE_MASK;
		filter = archive_filter_code(input->reader, 0);

		/* Plain gzip and bzip2 already have XAD readers. Keep their
		 * original member name and metadata. Raw input without a filter
		 * is an ordinary file. */
		if (format == ARCHIVE_FORMAT_RAW &&
			(filter == ARCHIVE_FILTER_NONE || filter == ARCHIVE_FILTER_GZIP || filter == ARCHIVE_FILTER_BZIP2))
			error = XADERR_FILETYPE;
		else
		{
			while (result == ARCHIVE_OK)
			{
				size_t length = name ? strlen(name) : 0;

				if (format == ARCHIVE_FORMAT_RAW)
				{
					const char *extension;
					name = FilePart((STRPTR)path);
					extension = strrchr(name, '.');
					length = (extension && extension > name) ? (size_t)(extension - name) : strlen(name);
				}
				++input->ordinal;
				if (length && (error = add_linux_entry(info, entry, name, length, input->ordinal)))
					break;
				result = next_header(input, &entry, &name);
			}
			if (!error && (result != ARCHIVE_EOF || !format))
				error = format ? XADERR_ILLEGALDATA : XADERR_FILETYPE;
		}
	}
	if (error)
		xadFreeInfo(info);
	else
	{
		archive_read_free(input->reader);
		input->reader = NULL;
	}
	return error;
}
