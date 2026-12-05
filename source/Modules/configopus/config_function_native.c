/* Directory Opus 5, AxRT (Linux) port. */
#include "config_lib.h"
#include "config_native.h"
#include <dopus/linux_mounts.h>

struct FunctionPoll
{
	IPCData *ipc;
	FunctionStartup *editor;
	BOOL submit_on_close;
	int closing_polls;
};

static void append_instruction(Cfg_Function *function, Cfg_Instruction *instruction)
{
	if (instruction)
		AddTail((struct List *)&function->instructions, (struct Node *)instruction);
}

/* The button editor can change a function's identity or forward a drop while
   this process is in a GTK dialog. Keep the same ownership as FunctionEditor. */
static int poll_function(DialogHost *dialog, void *arg)
{
	struct FunctionPoll *poll = arg;
	FunctionStartup *editor = poll->editor;
	Cfg_Function *function = editor->function;
	struct MinNode *tail = editor->native_list && function ? function->instructions.mlh_TailPred : NULL;
	BOOL empty = tail && IsMinListEmpty(&function->instructions);
	IPCMessage *msg;
	int result = LINUX_DIALOG_CONTINUE;
	while ((msg = (IPCMessage *)GetMsg(poll->ipc->command_port)))
	{
		switch (msg->command)
		{
		case IPC_QUIT:
		case IPC_ABORT:
			editor->native_close = msg->command == IPC_QUIT && (!editor->data || msg->flags) ? 1 : -1;
			if (editor->native_close == 1 && poll->submit_on_close && dialoghost_form_accept(dialog))
				poll->closing_polls = 100;
			else
				result = LINUX_DIALOG_INTERRUPTED;
			if (msg->command == IPC_QUIT && editor->native_quit_reply && !*editor->native_quit_reply)
			{
				*editor->native_quit_reply = msg;
				continue;
			}
			break;
		case IPC_SHOW:
		case IPC_ACTIVATE:
			dialoghost_activate(dialog);
			break;
		case IPC_HIDE:
			dialoghost_hide(dialog);
			break;
		case CFG_NEW_ID:
			if (editor->data)
			{
				function->function.func_type = msg->flags;
				editor->object_flags = (IPTR)msg->data;
			}
			break;
		case CFG_APPMESSAGE_PASS: {
			struct AppMessage *app = msg->data;
			if (editor->data)
				for (int i = 0; i < app->am_NumArgs; ++i)
					append_instruction(function, instruction_from_wbarg(&app->am_ArgList[i], NULL));
			ReplyMsg((struct Message *)app);
			break;
		}
		case FUNCTIONEDIT_COPY_LINE: {
			FunctionEntry *line = msg->data;
			while (line)
			{
				FunctionEntry *next = (FunctionEntry *)line->node;
				if (editor->data)
					append_instruction(function, NewInstruction(NULL, line->type, line->buffer));
				FreeVec(line);
				line = next;
			}
			break;
		}
		case BUTTONEDIT_CLIP_BUTTON: {
			Cfg_Button *button = msg->data;
			Cfg_Function *source = FindFunctionType((struct List *)&button->function_list, FTYPE_LEFT_BUTTON);
			if (source && editor->data)
			{
				for (Cfg_Instruction *ins = (Cfg_Instruction *)source->instructions.mlh_Head; ins->node.mln_Succ;
					 ins = (Cfg_Instruction *)ins->node.mln_Succ)
					append_instruction(function, NewInstruction(NULL, ins->type, ins->string));
				function->function.flags = source->function.flags;
				function->function.code = source->function.code;
				function->function.qual = source->function.qual;
				function->function.qual_mask = source->function.qual_mask;
				function->function.qual_same = source->function.qual_same;
			}
			FreeButton(button);
			break;
		}
		}
		IPC_Reply(msg);
	}
	if (poll->closing_polls && --poll->closing_polls == 0)
		return LINUX_DIALOG_INTERRUPTED;
	if (tail && result == LINUX_DIALOG_CONTINUE)
	{
		for (Cfg_Instruction *ins = (Cfg_Instruction *)tail->mln_Succ; ins->node.mln_Succ;
			 ins = (Cfg_Instruction *)ins->node.mln_Succ)
		{
			char *row = config_function_row(ins);
			if (row)
				dialoghost_list_append(dialog, row, empty);
			free(row);
			empty = FALSE;
		}
	}
	return result;
}

static int run_form(IPCData *ipc,
					FunctionStartup *editor,
					struct DialogForm *form,
					char *const values[],
					const size_t capacities[],
					BOOL submit_on_close)
{
	if (!editor)
		return linux_dialog_ipc_form(ipc, form, values, capacities);
	if (editor->native_close)
		return LINUX_DIALOG_INTERRUPTED;
	struct FunctionPoll poll = {ipc, editor, submit_on_close, 0};
	form->parent = (IPTR)editor->window;
	return linux_dialog_form_loop(form, values, capacities, poll_function, &poll);
}

int config_function_form(IPCData *ipc,
						 FunctionStartup *editor,
						 struct DialogForm *form,
						 char *const values[],
						 const size_t capacities[])
{
	return run_form(ipc, editor, form, values, capacities, FALSE);
}

int config_function_edit_form(IPCData *ipc,
							  FunctionStartup *editor,
							  struct DialogForm *form,
							  char *const values[],
							  const size_t capacities[])
{
	return run_form(ipc, editor, form, values, capacities, TRUE);
}

static int function_notice(IPCData *ipc, FunctionStartup *editor, const char *text)
{
	const char *const buttons[] = {"Close"};
	struct DialogForm form = {.title = "Function Editor", .message = text, .buttons = buttons, .button_count = 1};
	return config_function_form(ipc, editor, &form, NULL, NULL);
}

/* Add the selected file as one word. The chooser returns ROOT: paths;
   the Linux shell accepts absolute paths and has its own quoting rules. */
static BOOL append_file(char *command, size_t capacity, const char *path, BOOL shell)
{
	char word[2048];
	size_t n = 0;
	char quote = shell ? '\'' : '"';
	word[n++] = quote;
	for (; *path; ++path)
	{
		if (n + 5 >= sizeof(word))
			return FALSE;
		if (shell && *path == '\'')
		{
			word[n++] = '\'';
			word[n++] = '\\';
			word[n++] = '\'';
		}
		else if (!shell && (*path == '"' || *path == '*'))
			word[n++] = '*';
		word[n++] = *path;
	}
	word[n++] = quote;
	word[n] = 0;
	size_t used = strlen(command);
	BOOL space = used && command[used - 1] != ' ';
	if (used + space + n >= capacity)
		return FALSE;
	if (space)
		command[used++] = ' ';
	strcpy(command + used, word);
	return TRUE;
}

int config_function_choose(IPCData *ipc,
						   FunctionStartup *editor,
						   int kind,
						   BOOL argument,
						   char *command,
						   size_t capacity)
{
	if (kind == INST_LABEL)
		return 0;
	if (!argument && kind != INST_COMMAND)
	{
		char path[1024] = "";
		int answer = config_native_file(ipc, editor, "Choose File", "", path, sizeof(path), 0);
		if (answer == 1 && *path)
		{
			BOOL fits;
			if (kind == INST_AMIGADOS)
			{
				struct
				{
					char resolved[4096], host[4096];
				} *paths = malloc(sizeof(*paths));
				if (!paths)
					return 0;
				struct Process *process = (struct Process *)FindTask(NULL);
				APTR parent = process->pr_WindowPtr;
				process->pr_WindowPtr = (APTR)-1;
				BOOL ok = linux_mount_object_path(path,
												  paths->resolved,
												  sizeof(paths->resolved),
												  paths->host,
												  sizeof(paths->host),
												  linux_mount_to_host);
				process->pr_WindowPtr = parent;
				fits = ok && append_file(command, capacity, paths->host, TRUE);
				free(paths);
				if (!ok)
					return function_notice(ipc, editor, "Choose an existing file accessible from Linux.");
			}
			else
				fits = append_file(command, capacity, path, FALSE);
			if (!fits)
				return function_notice(ipc, editor, "The file name exceeds the instruction length.");
		}
		return answer;
	}
	BOOL cmdarg;
	Att_List *list = funced_command_list(editor, argument ? -1 : INST_COMMAND, kind, command, &cmdarg);
	if (!list)
		return 0;
	int count = Att_NodeCount(list), index = 0, selected = 0, result = 0;
	const char **names = count ? calloc(count, sizeof(*names)) : NULL;
	if (names)
	{
		for (Att_Node *node = (Att_Node *)list->list.lh_Head; node->node.ln_Succ; node = (Att_Node *)node->node.ln_Succ)
			names[index++] = node->node.ln_Name;
		const char *const buttons[] = {"_Cancel", "_Select"};
		result = config_native_list_form(
			ipc, argument ? "Choose Argument" : "Choose Command", names, count, &selected, buttons, 2, 1, editor);
		if (result == 1 && selected >= 0)
		{
			const char *name = names[selected];
			size_t n = strcspn(name, cmdarg ? "=/" : "\t");
			size_t used = strlen(command);
			BOOL space = used && command[used - 1] != ' ';
			if (used + space + n >= capacity)
				result = function_notice(ipc, editor, "The selection exceeds the instruction length.");
			else
			{
				if (space)
					command[used++] = ' ';
				memcpy(command + used, name, n);
				command[used + n] = 0;
			}
		}
		free(names);
	}
	else if (!count)
		result = function_notice(ipc, editor, "There are no choices for this instruction.");
	Att_RemList(list, 0);
	return result;
}

static int properties(IPCData *ipc, FunctionStartup *editor, Cfg_Function *function)
{
	const char *const buttons[] = {"_Cancel", "_Apply"};
	struct DialogField fields[2];
	char key[128] = "", label[80] = "";
	char *values[2];
	size_t capacities[2];
	int count = 0;
	Cfg_Instruction *old_label = NULL;
	if (editor->flags & FUNCEDF_LABEL)
	{
		for (Cfg_Instruction *ins = (Cfg_Instruction *)function->instructions.mlh_Head; ins->node.mln_Succ;
			 ins = (Cfg_Instruction *)ins->node.mln_Succ)
			if (ins->type == INST_LABEL)
			{
				old_label = ins;
				break;
			}
		if (old_label && old_label->string)
			strlcpy(label, old_label->string, sizeof(label));
		fields[count] =
			(struct DialogField){.page = "",
								 .label = editor->flags & FUNCEDF_IMAGE ? "_Image" : "_Label",
								 .kind = editor->flags & FUNCEDF_IMAGE ? DIALOG_FIELD_FILE : DIALOG_FIELD_TEXT,
								 .maximum = sizeof(label) - 1,
								 .text = label};
		values[count] = label;
		capacities[count++] = sizeof(label);
	}
	if (!(editor->flags & FUNCEDF_NO_KEY))
	{
		if (function->function.code != 0xffff)
			BuildKeyString(function->function.code,
						   function->function.qual,
						   function->function.qual_mask,
						   function->function.qual_same,
						   key);
		fields[count] = (struct DialogField){
			.page = "", .label = "_Shortcut", .kind = DIALOG_FIELD_TEXT, .maximum = sizeof(key) - 1, .text = key};
		values[count] = key;
		capacities[count++] = sizeof(key);
	}
	if (!count)
		return 0;
	struct DialogForm form = {.title = "Function Properties",
							  .buttons = buttons,
							  .fields = fields,
							  .field_count = count,
							  .button_count = 2,
							  .default_button = 1,
							  .cancel_button = 0};
	for (;;)
	{
		int answer = config_function_edit_form(ipc, editor, &form, values, capacities);
		if (answer != 1)
			return answer;
		IX ix = {.ix_Code = 0xffff};
		if (*key && ParseIX(key, &ix))
		{
			if (function_notice(ipc, editor, "Enter a key name with optional modifiers, such as Ctrl Alt R.") ==
				LINUX_DIALOG_INTERRUPTED)
				return LINUX_DIALOG_INTERRUPTED;
			continue;
		}
		if (editor->flags & FUNCEDF_LABEL)
		{
			Cfg_Instruction *ins = *label ? NewInstruction(NULL, INST_LABEL, label) : NULL;
			if (*label && !ins)
				return 0;
			if (old_label)
			{
				Remove((struct Node *)old_label);
				FreeInstruction(old_label);
			}
			if (ins)
				AddHead((struct List *)&function->instructions, (struct Node *)ins);
			function->function.flags2 |= FUNCF2_LABEL_FUNC;
		}
		if (!(editor->flags & FUNCEDF_NO_KEY))
		{
			function->function.code = ix.ix_Code;
			function->function.qual = QualValid(ix.ix_Qualifier);
			function->function.qual_mask = ix.ix_QualMask;
			function->function.qual_same = ix.ix_QualSame;
			function->function.flags2 |= FUNCF2_VALID_IX;
		}
		return 1;
	}
}

int config_function_action(IPCData *ipc, FunctionStartup *editor, int action, Cfg_Function *function)
{
	if (action == FUNCTION_PROPERTIES)
		return properties(ipc, editor, function);
	if (action == FUNCTION_EXPORT_TEXT || action == FUNCTION_EXPORT_COMMAND)
	{
		char path[256];
		BOOL text = action == FUNCTION_EXPORT_TEXT;
		int answer = config_native_file(ipc,
										editor,
										text ? "Export as Text" : "Export as Command",
										text ? "" : "DOpus5:Commands/",
										path,
										sizeof(path),
										DIALOG_TEXT_SAVE_FILE | (text ? DIALOG_TEXT_CONFIRM_IN_CALLER : 0));
		if (answer == 1 && path[0])
		{
			if (text)
			{
				BPTR existing = Lock(path, ACCESS_READ);
				if (existing)
				{
					UnLock(existing);
					const char *const buttons[] = {"_Cancel", "_Replace"};
					struct DialogForm confirm = {.title = "Replace Text Export?",
												 .message = path,
												 .buttons = buttons,
												 .button_count = 2,
												 .default_button = 0,
												 .cancel_button = 0};
					int choice = config_function_form(ipc, editor, &confirm, NULL, NULL);
					if (choice != 1)
						return choice == LINUX_DIALOG_INTERRUPTED ? choice : 0;
				}
				if (!function_export_text(path, NULL, function, FALSE, TRUE))
					return function_notice(ipc, editor, "Could not write the function.");
			}
			else if (!function_export_cmd(path, NULL, function))
				return function_notice(ipc, editor, "Could not write the function.");
		}
		return answer == LINUX_DIALOG_INTERRUPTED ? answer : 0;
	}
	if (action == FUNCTION_PASTE)
	{
		APTR iff = IFFOpen(NULL, IFF_CLIP_READ, ID_OPUS);
		Cfg_Function *pasted = iff && IFFNextChunk(iff, ID_FUNC) ? ReadFunction(iff, NULL, NULL, 0) : NULL;
		if (iff)
			IFFClose(iff);
		if (!pasted)
			return function_notice(ipc, editor, "The clipboard does not contain a DOpus function.");
		UWORD type = function->function.func_type;
		FreeInstructionList(function);
		function->function = pasted->function;
		function->function.func_type = type;
		struct Node *node;
		while ((node = RemHead((struct List *)&pasted->instructions)))
			AddTail((struct List *)&function->instructions, node);
		FreeFunction(pasted);
		return 1;
	}
	APTR iff = IFFOpen(NULL, IFF_CLIP_WRITE, ID_OPUS);
	BOOL copied = iff && SaveFunction(iff, function);
	if (iff)
		IFFClose(iff);
	if (!copied)
		return function_notice(ipc, editor, "Could not copy the function.");
	if (action == FUNCTION_CUT)
	{
		FreeInstructionList(function);
		function->function.flags = 0;
		function->function.code = 0xffff;
		function->function.qual = function->function.qual_mask = function->function.qual_same = 0;
		return 1;
	}
	return 0;
}
