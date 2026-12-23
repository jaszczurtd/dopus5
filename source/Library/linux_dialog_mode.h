/*

Directory Opus 5
AxRT (Linux) port: the permissions of Linux in the Protect windows of DOpus
and of the FTP module

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_DIALOG_MODE_H
#define LINUX_DIALOG_MODE_H

#include <stddef.h>
#include "linux_dialog_host.h"

/* Pages Owner, Group and Other (Read, Write, Execute), Special (Set user
   ID, Set group ID, Sticky) and All users, whose Read, Write and Execute
   change the three triads at once */
#define MODE_FORM_FIELDS 15
#define MODE_FORM_BITS 12

typedef struct
{
	struct DialogField fields[MODE_FORM_FIELDS];
	char answers[MODE_FORM_FIELDS][4];
	char *values[MODE_FORM_FIELDS];
	size_t capacities[MODE_FORM_FIELDS];
} ModeForm;

static inline unsigned int mode_form_bit(int field)
{
	static const unsigned int all_users[] = {0444, 0222, 0111};
	if (field < 9)
		return 0400U >> field;
	return field < MODE_FORM_BITS ? 04000U >> (field - 9) : all_users[field - MODE_FORM_BITS];
}

/* The fields for a file with the permissions current; set and clear (the
   answers for the previous file) preset the choices */
static inline void mode_form_init(ModeForm *form, unsigned int current, unsigned int set, unsigned int clear)
{
	static const char *const pages[] = {"Owner", "Group", "Other", "Special", "All users"};
	static const char *const names[] = {"_Read", "_Write", "E_xecute", "Set _user ID", "Set _group ID", "S_ticky"};
	static const char *const now_set[] = {"Leave set", "Set", "Clear"};
	static const char *const now_clear[] = {"Leave clear", "Set", "Clear"};
	static const char *const all_users[] = {"Use individual permissions", "Set for all", "Clear for all"};

	for (int i = 0; i < MODE_FORM_FIELDS; ++i)
	{
		unsigned int bit = mode_form_bit(i);
		int special = i >= 9 && i < MODE_FORM_BITS;
		const char *const *choices = (current & bit) ? now_set : now_clear;

		form->fields[i] = (struct DialogField){
			.page = pages[i / 3],
			.label = names[special ? i - 6 : i % 3],
			.kind = DIALOG_FIELD_COMBO,
			.maximum = 2,
			.choices = i < MODE_FORM_BITS ? choices : all_users,
			.number = i >= MODE_FORM_BITS ? 0
					  : (set & bit)		  ? 1
					  : (clear & bit)	  ? 2
										  : 0,
		};
		form->values[i] = form->answers[i];
		form->capacities[i] = sizeof(form->answers[i]);
	}
}

/* The bits to set and to clear: a choice of All users wins over those of
   the triads */
static inline void mode_form_masks(const ModeForm *form, unsigned int *set, unsigned int *clear)
{
	*set = *clear = 0;
	for (int i = 0; i < MODE_FORM_BITS; ++i)
	{
		char all = i < 9 ? form->answers[MODE_FORM_BITS + i % 3][0] : '0';
		char change = all != '0' ? all : form->answers[i][0];
		if (change == '1')
			*set |= mode_form_bit(i);
		else if (change == '2')
			*clear |= mode_form_bit(i);
	}
}

#endif
