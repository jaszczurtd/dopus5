#include "config_lib.h"

extern long _funced_flaglist[];

struct TextExport
{
	APTR file;
	BOOL ok;
};

static void export_write(struct TextExport *out, const char *text, long length)
{
	if (length < 0)
		length = strlen(text);
	if (out->ok && WriteBuf(out->file, text, length) != length)
		out->ok = FALSE;
}

static void export_pair(struct TextExport *out, const char *label, const char *value)
{
	export_write(out, label, -1);
	export_write(out, value, -1);
	export_write(out, "\n", 1);
}

BOOL LIBFUNC L_FunctionExportASCII(REG(a0, char *filename),
								   REG(a1, Cfg_Button *button),
								   REG(a2, Cfg_Function *function),
								   REG(d0, ULONG a4))
{
	return function_export_text(filename, button, function, !a4, FALSE);
}

BOOL function_export_text(char *filename, Cfg_Button *button, Cfg_Function *function, BOOL concise, BOOL replace)
{
	struct TextExport out = {OpenBuf(filename, replace ? MODE_NEWFILE : MODE_READWRITE, 2048), TRUE};
	char *func_ptr;
	short func_len, type_len = 0, a;

	if (!out.file)
		return FALSE;
	if (!replace && SeekBuf(out.file, 0, OFFSET_END) < 0)
		out.ok = FALSE;

	// If we've been given a button, get first function
	if (button)
		function = (Cfg_Function *)button->function_list.mlh_Head;

	// Go through function type strings, find longest one
	for (a = MSG_FUNCED_FUNCTYPE_COMMAND; a <= MSG_FUNCED_FUNCTYPE_AREXX; a++)
	{
		short len;

		// Get length
		len = strlen(GetString(locale, a));

		// Longest?
		if (len > type_len)
			type_len = len;
	}

	// Cache pointer to Function label
	func_ptr = GetString(locale, MSG_FUNCTION_ASCII_FUNCTION);
	func_len = concise ? 0 : strlen(func_ptr);

	// Loop while we have a valid function
	while (function && (!button || function->node.ln_Succ))
	{
		Cfg_Instruction *ins;

		// Valid name?
		if (function->node.ln_Name)
		{
			char *ptr;

			// Get pointer
			ptr = GetString(locale, MSG_FUNCTION_ASCII_NAME);

			// Skip spaces for type 1
			if (concise)
				while (*ptr == ' ')
					++ptr;

			// Write string
			export_pair(&out, ptr, function->node.ln_Name);
		}

		// If we had a button, that means we have a label
		if (button && ((Cfg_ButtonFunction *)function)->label)
		{
			char *ptr;

			// Get pointer
			ptr = GetString(
				locale, (button->button.flags & BUTNF_GRAPHIC) ? MSG_FUNCTION_ASCII_IMAGE : MSG_FUNCTION_ASCII_LABEL);

			// Skip spaces for type 1
			if (concise)
				while (*ptr == ' ')
					++ptr;

			export_pair(&out, ptr, ((Cfg_ButtonFunction *)function)->label);
		}

		// Any key?
		if (function->function.code != 0xffff && !concise)
		{
			char buf[80];

			// Get key string
			BuildKeyString(function->function.code,
						   function->function.qual,
						   function->function.qual_mask,
						   function->function.qual_same,
						   buf);

			// Output key
			export_pair(&out, GetString(locale, MSG_FUNCTION_ASCII_KEY), buf);
		}

		// Function label
		if (!concise)
			export_write(&out, "\n", 1);
		export_write(&out, concise ? "---\n" : func_ptr, -1);

		// Go through instructions
		for (ins = (Cfg_Instruction *)function->instructions.mlh_Head, a = 0; ins->node.mln_Succ;
			 ins = (Cfg_Instruction *)ins->node.mln_Succ)
		{
			char *str;
			short len;

			// Skip labels
			if (ins->type >= INST_LABEL)
				continue;

			// If this isn't the first instruction, pad line start with spaces
			if (a++ > 0)
			{
				for (len = 0; len < func_len; len++)
					export_write(&out, " ", 1);
			}

			// Get pointer to type string
			str = GetString(locale, MSG_FUNCED_FUNCTYPE_COMMAND + ins->type);
			len = strlen(str);

			// Write type string
			export_write(&out, str, len--);

			// Pad with spaces
			while (len++ <= type_len)
				export_write(&out, " ", 1);

			// Write instruction string
			if (ins->string)
				export_write(&out, ins->string, -1);

			// CR
			export_write(&out, "\n", 1);
		}

		// End of the function definition
		export_write(&out, "\n", 1);

		// Any flags?
		if (function->function.flags && !concise)
		{
			long flag;
			BOOL first = 1;

			// Write flags label
			export_write(&out, GetString(locale, MSG_FUNCTION_ASCII_FLAGS), -1);

			// Go through flags
			for (flag = 0; _funced_flaglist[flag]; flag += 2)
			{
				// Is this flag set?
				if (function->function.flags & _funced_flaglist[flag])
				{
					// If not the first flag, pad with spaces
					if (!first)
					{
						short a;

						for (a = 0; a < func_len; a++)
							export_write(&out, " ", 1);
					}
					else
						first = 0;

					// Write flag string
					export_write(&out, GetString(locale, _funced_flaglist[flag + 1]), -1);
					export_write(&out, "\n", 1);
				}
			}

			// End of the flags
			export_write(&out, "\n", 1);
		}

		// If not a button, break out
		if (!button)
			break;

		// Get next function
		function = (Cfg_Function *)function->node.ln_Succ;
	}

	// Close file
	return CloseBuf(out.file) >= 0 && out.ok;
}

BOOL function_export_cmd(char *filename, Cfg_Button *button, Cfg_Function *function)
{
	APTR iff;
	BOOL ok = TRUE;

	// If we've been given a button, get first function
	if (button)
		function = (Cfg_Function *)button->function_list.mlh_Head;

	// Open IFF file
	if (!(iff = IFFOpen(filename, IFF_WRITE | IFF_SAFE, ID_OPUS)))
		return FALSE;

	// Loop while we have a valid function
	while (function && (!button || function->node.ln_Succ))
	{
		// Save the function
		if (!SaveFunction(iff, function))
		{
			IFFFailure(iff);
			ok = FALSE;
			break;
		}

		// No more functions?
		if (!button)
			break;

		// Get next function
		function = (Cfg_Function *)function->node.ln_Succ;
	}

	// Close file
	IFFClose(iff);
	return ok;
}
