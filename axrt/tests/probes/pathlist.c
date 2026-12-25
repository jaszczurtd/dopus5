/* AxRuntime probe for GetDosPathList(). Copies of caller-owned lists and
   the local CLI keep lock ownership and order. A parallel shell has its
   own private path. Exercise ENV:dopus/paths in a temporary ENV: assign. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <libraries/dopus5.h>
#include <proto/dopus5.h>
#include <stdio.h>

#define DIRS 3

typedef struct
{
	BPTR next;
	BPTR lock;
} PathEntry;

struct Library *DOpusBase;
static const char *dir_names[DIRS] = {"DOpus5:", "DOpus5:Libs", "T:"};
static PathEntry entries[DIRS];
static struct Task *parent;
static int fails;

static void check(const char *what, int ok)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		fails++;
}

// check_copy: the copy has the directories of entries[] in order, each with
// a lock of its own
static void check_copy(const char *what, BPTR copy)
{
	PathEntry *path = BADDR(copy);
	char text[160];
	int num = 0, same = 1;

	for (; path && num < DIRS; path = BADDR(path->next), num++)
		if (path->lock == entries[num].lock || SameLock(path->lock, entries[num].lock) != LOCK_SAME)
			same = 0;
	snprintf(text, sizeof(text), "%s: %d directories in order, new locks", what, DIRS);
	check(text, same && num == DIRS && !path);
	FreeDosPathList(copy);
}

static void shell(void)
{
	Signal(parent, SIGBREAKF_CTRL_E);
	Wait(SIGBREAKF_CTRL_F);
	Signal(parent, SIGBREAKF_CTRL_E);
}

static void check_foreign_cli(struct CommandLineInterface *cli)
{
	struct Process *proc;
	struct CommandLineInterface *other;
	BPTR copy;

	// The new CLI inherits the test path. Keep it alive while we call DOS
	// with an empty local path and no explicit list.
	SetSignal(0, SIGBREAKF_CTRL_E);
	proc = CreateNewProcTags(NP_Entry, (IPTR)shell, NP_Name, (IPTR) "Shell Process", NP_Cli, TRUE, TAG_DONE);
	if (!proc)
	{
		check("start parallel shell", 0);
		return;
	}
	Wait(SIGBREAKF_CTRL_E);
	other = BADDR(proc->pr_CLI);
	check("parallel shell has its own path", other && other->cli_CommandDir);
	cli->cli_CommandDir = 0;
	copy = GetDosPathList(0);
	check("empty CLI does not borrow locks from a parallel shell", !copy);
	FreeDosPathList(copy);
	Signal(&proc->pr_Task, SIGBREAKF_CTRL_F);
	Wait(SIGBREAKF_CTRL_E);
}

static void check_env_paths(void)
{
	const char paths[] = "DOpus5:\nDOpus5:missing-path-probe-directory\nDOpus5:Libs\nT:\n";
	BPTR dir, file;

	if (!(dir = CreateDir("ENV:dopus")))
	{
		check("create private settings directory", 0);
		return;
	}
	UnLock(dir);
	if ((file = Open("ENV:dopus/paths", MODE_NEWFILE)))
	{
		check("write paths", Write(file, (APTR)paths, sizeof(paths) - 1) == sizeof(paths) - 1);
		Close(file);
		check_copy("ENV overrides the supplied list and skips missing directories",
				   GetDosPathList(MKBADDR(&entries[2])));
		DeleteFile("ENV:dopus/paths");
	}
	else
		check("open private paths file", 0);
	DeleteFile("ENV:dopus");
}

static void check_paths(struct CommandLineInterface *cli)
{
	char dir[80];
	BPTR env, temp, old_path;

	snprintf(dir, sizeof(dir), "T:pathlist-probe-%lx", (unsigned long)(IPTR)parent);
	if (!(env = Lock("ENV:", ACCESS_READ)))
	{
		check("save ENV assignment", 0);
		return;
	}
	if (!(temp = CreateDir(dir)) || !AssignLock("ENV", temp))
	{
		check("set private ENV assignment", 0);
		UnLock(env);
		if (temp)
		{
			UnLock(temp);
			DeleteFile(dir);
		}
		return;
	}
	check_copy("copy of a list", GetDosPathList(MKBADDR(&entries[0])));
	old_path = cli->cli_CommandDir;
	cli->cli_CommandDir = MKBADDR(&entries[0]);
	check_copy("copy of the CLI path", GetDosPathList(0));
	check_foreign_cli(cli);
	cli->cli_CommandDir = old_path;
	check_env_paths();
	check("restore ENV assignment", AssignLock("ENV", env) != 0);
	check("remove temporary directory", DeleteFile(dir) != 0);
}

int main(void)
{
	struct Process *proc = (struct Process *)FindTask(0);
	struct CommandLineInterface *cli = BADDR(proc->pr_CLI);
	BPTR lock;
	int num;

	setvbuf(stdout, NULL, _IOLBF, 0);
	parent = &proc->pr_Task;
	if (!(lock = Lock((STRPTR) "DOpus5", ACCESS_READ)) || !AssignLock("DOpus5", lock))
	{
		printf("result: FAIL (no DOpus5 directory here)\n");
		return 1;
	}
	if (!(DOpusBase = OpenLibrary("DOpus5:Libs/dopus5.library", 0)) || !cli)
	{
		printf("result: FAIL (%s)\n", cli ? "dopus5.library" : "no CLI");
		return 1;
	}
	for (num = 0; num < DIRS; num++)
	{
		if (!(entries[num].lock = Lock((STRPTR)dir_names[num], ACCESS_READ)))
		{
			printf("result: FAIL (no %s)\n", dir_names[num]);
			return 1;
		}
		entries[num].next = num + 1 < DIRS ? MKBADDR(&entries[num + 1]) : 0;
	}

	check_paths(cli);

	for (num = 0; num < DIRS; num++)
		UnLock(entries[num].lock);
	CloseLibrary(DOpusBase);
	AssignLock("DOpus5", 0);
	printf("result: %s\n", fails ? "FAIL" : "PASS");
	return fails != 0;
}
