/*

Directory Opus 5
AxRT (Linux) port: Select by size and kind of file, host code

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_SELECT_HOST_H
#define LINUX_SELECT_HOST_H

/* The kinds of file Select can match (Select KIND=, the Size and kind page
   of its window); the order is that of their names in the window */
enum {
	SELECT_KIND_ANY,
	SELECT_KIND_IMAGE,
	SELECT_KIND_AUDIO,
	SELECT_KIND_VIDEO,
	SELECT_KIND_TEXT,
	SELECT_KIND_ARCHIVE,
	SELECT_KIND_DOCUMENT,
	SELECT_KIND_COUNT
};

/* A size as text: a number, a fraction with "." or ",", and an optional
   unit B, K, KB, M, MB, G, GB, T or TB (any case, of 1024). Sets *bytes and
   returns 1; 0 for a text that is no size (*bytes unchanged). */
int selecthost_size(const char *text, unsigned long long *bytes);

/* The kind of a MIME type, SELECT_KIND_ANY when it is none of them */
int selecthost_kind_of_type(const char *mime);

/* The kind of a file by its name, as the MIME type of the desktop gives it */
int selecthost_kind_of_name(const char *name);

/* The kind named in Select KIND= (image, audio, video, text, archive,
   document; any case, also plural), -1 for another word */
int selecthost_kind_word(const char *word);

#endif
