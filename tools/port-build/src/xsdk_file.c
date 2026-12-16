/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the Rac360ForXenon contributors
 *
 * Reading disc files at 64-bit offsets: the disc's lumps are ~4 GB, and newlib's off_t is a
 * 32-bit long, so stdio cannot seek past 2 GB. The console's own kernel calls take a 64-bit byte
 * offset, so these do the reads for the port on the 360. Paths are the port's POSIX ones,
 * relative to the .xex's folder (the working folder there, game:\).
 */
#include <stdint.h>
#include <string.h>

#include "xsdk/kernel.h"

#define PATH_BYTES 512

/* The kernel path of a POSIX path: "game:\" for a relative one, '\' for '/', and the "."
 * and ".." components taken out (the kernel takes neither). */
static int kernel_path(const char* path, char out[PATH_BYTES])
{
	size_t n = 0;
	size_t root = 0;
	if (strchr(path, ':') == NULL) {
		static const char prefix[] = "game:\\";
		memcpy(out, prefix, sizeof prefix - 1);
		n = sizeof prefix - 1;
		root = n;
	}
	for (const char* at = path; *at != '\0';) {
		const char* end = at;
		while (*end != '\0' && *end != '/')
			end++;
		const size_t length = (size_t)(end - at);

		if (length == 0 || (length == 1 && at[0] == '.')) {
			/* Nothing: an empty or the current folder. */
		} else if (length == 2 && at[0] == '.' && at[1] == '.') {
			/* Back one folder, never above the root. */
			while (n > root && out[n - 1] != '\\')
				n--;
			if (n > root)
				n--;
		} else {
			if (n > 0 && out[n - 1] != '\\') {
				if (n + 1 >= PATH_BYTES)
					return -1;
				out[n++] = '\\';
			}
			if (n + length >= PATH_BYTES)
				return -1;
			memcpy(out + n, at, length);
			n += length;
			if (root == 0)
				root = n + 1;
		}
		at = *end != '\0' ? end + 1 : end;
	}
	out[n] = '\0';
	return 0;
}

/* Opens PATH for reading; the handle in *HANDLE. 0, or -1 when it cannot be opened. */
int openrac_file_open(const char* path, void** handle)
{
	char resolved[PATH_BYTES];

	if (path == NULL || handle == NULL || kernel_path(path, resolved) != 0)
		return -1;

	const ANSI_STRING name = {
		.length = (uint16_t)strlen(resolved),
		.maximum_length = (uint16_t)(strlen(resolved) + 1),
		.pointer = resolved,
	};
	/* A drive path is looked up among the DOS devices (path.c). */
	const OBJECT_ATTRIBUTES attributes = { .root_directory = OB_DOS_DEVICES, .name = &name, .attributes = 0 };
	IO_STATUS_BLOCK io;
	HANDLE file;

	const NTSTATUS status = NtCreateFile(&file, GENERIC_READ | SYNCHRONIZE, &attributes, &io, NULL,
		FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_OPEN,
		FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE);
	if (!NT_SUCCESS(status))
		return -1;

	*handle = (void*)(uintptr_t)file;
	return 0;
}

/* Reads SIZE bytes at OFFSET into BUFFER; 0, or -1 on a failed or short read. */
int openrac_file_read_at(void* handle, unsigned long long offset, void* buffer, unsigned size)
{
	IO_STATUS_BLOCK io;
	uint64_t at = offset;

	const NTSTATUS status = NtReadFile((HANDLE)(uintptr_t)handle, 0, NULL, NULL, &io, buffer, size, &at);
	if (!NT_SUCCESS(status))
		return -1;

	return io.information == size ? 0 : -1;
}

/* Closes the file. */
void openrac_file_close(void* handle)
{
	(void)NtClose((HANDLE)(uintptr_t)handle);
}
