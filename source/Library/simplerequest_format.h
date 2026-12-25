/*

Directory Opus 5
Original APL release version 5.82
Copyright 1993-2012 Jonathan Potter & GP Software

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
AROS Public License for more details.

*/

// The message of SimpleRequest(): a RawDoFmt() format and its arguments.
// Plain C, so that the host test (axrt/tests/simplerequest-host.c) uses the
// same code.

#ifndef DOPUS_SIMPLEREQUEST_FORMAT_H
#define DOPUS_SIMPLEREQUEST_FORMAT_H

#include <string.h>

// simple_format_number: the conversion type takes a number (a size
// modifier applies to it)
static inline int simple_format_number(char type)
{
	return type && strchr("cdDuUxX", type) != 0;
}

// simple_format_iptr: the copy of format in out that reads every number as
// a whole IPTR (size modifier i), for arguments of one IPTR each, as
// SimpleRequestTags() passes them. out holds twice the length of format and
// one byte more.
static inline void simple_format_iptr(const char *format, char *out)
{
	while (*format)
	{
		if ((*out++ = *format++) != '%')
			continue;

		// Flags, width and limit as they are
		while (*format && strchr("-0123456789.", *format))
			*out++ = *format++;

		// The size of a number as i
		if (*format == 'l' || *format == 'i')
			format++;
		if (simple_format_number(*format))
			*out++ = 'i';
		if (*format)
			*out++ = *format++;
	}
	*out = 0;
}

// simple_format_spec: past the flags, width and limit of the conversion at
// *format (after its %), with the width in *width; returns the size
// modifier ('l', 'i' or 0), which *format then follows
static inline char simple_format_spec(const char **format, unsigned long *width)
{
	const char *f = *format;
	char size = 0;

	*width = 0;
	while (*f == '-' || *f == '0')
		f++;
	while (*f >= '0' && *f <= '9')
		*width = *width * 10 + (unsigned long)(*f++ - '0');
	if (*f == '.')
		for (f++; *f >= '0' && *f <= '9'; f++)
			;
	if (*f == 'l' || *f == 'i')
		size = *f++;
	*format = f;
	return size;
}

// simple_format_arg: the most characters the conversion type with that size
// gives, taking its argument from *args as RawDoFmt() reads it: a pointer
// for %s, %b and %p, for a number an IPTR with size i, 4 bytes with size l
// and 2 without. Without arguments (args 0) nothing is taken.
static inline unsigned long simple_format_arg(char type, char size, const unsigned char **args)
{
	const char *text = 0;
	unsigned long step = sizeof(void *), most;

	if (type == 's')
	{
		if (*args)
			memcpy(&text, *args, sizeof(text));
		most = text ? strlen(text) : 0;
	}
	else if (type == 'b')
		most = 255;
	else if (type == 'p' || type == 'P')
		most = 2 * sizeof(void *);
	else if (simple_format_number(type))
	{
		step = (size == 'i') ? sizeof(void *) : ((size == 'l') ? 4 : 2);
		most = 21;
	}
	else
		return 1;
	if (*args)
		*args += step;
	return most;
}

// simple_format_room: the bytes the text of format with the arguments at
// args takes at most, the terminating 0 included
static inline unsigned long simple_format_room(const char *format, const void *args)
{
	const unsigned char *arg = (const unsigned char *)args;
	unsigned long room = 1;

	while (*format)
	{
		unsigned long width, most;
		char size;

		if (*format++ != '%')
		{
			room++;
			continue;
		}
		size = simple_format_spec(&format, &width);
		most = simple_format_arg(*format, size, &arg);
		room += (most > width) ? most : width;
		if (*format)
			format++;
	}
	return room;
}

#endif
