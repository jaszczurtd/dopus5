/* The progress of an FTP transfer (Modules/ftp/ftp_lister_xfer.c) with a
   clock of the test: the bar follows the first and the last block and at
   most four blocks a second between them, as each update waits for DOpus.
   The text lines change once a second, with the right percentage for files
   over 42 MB, and an abort is seen with every block. The module's source is
   compiled into the probe; the functions of the module that a transfer does
   not reach stay unresolved. */
#include "../../../source/Modules/ftp/ftp.h"
#include "../../../source/Modules/ftp/ftp_lister.h"
#include <stdio.h>
#include <string.h>

// The library bases of the module
struct Library *DOpusBase;
struct RxsLib *RexxSysBase;

static ULONG clock_secs, clock_micros;
static int bars, lines, shown, failures;
static char bytes_line[256], times_line[256];

static void test_clock(APTR unused, struct timeval *now)
{
	(void)unused;
	now->tv_secs = clock_secs;
	now->tv_micro = clock_micros;
}

#undef GetTimerBase
#undef GetSysTime
#undef GetString
#define GetTimerBase() NULL
#define GetSysTime(time) test_clock(TimerBase, time)
#define GetString(locale, number) ((number) == MSG_TRANSFER_DISPLAY_TIMES ? "Times:" : "Bytes:")
#include "../../../source/Modules/ftp/ftp_lister_xfer.c"

void lister_prog_bytes(struct ftp_node *node, int total, int count)
{
	bars++;
	shown = count;
}

void lister_prog_info2(struct ftp_node *node, char *info)
{
	lines++;
	strcpy(bytes_line, info);
}

void lister_prog_info3(struct ftp_node *node, char *info)
{
	strcpy(times_line, info);
}

void cat_bytes(char *text, unsigned long bytes)
{
	sprintf(text + strlen(text), "%lu", bytes);
}

static void check(int ok, const char *what)
{
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
	failures += !ok;
}

static void later(ULONG micros)
{
	clock_micros += micros;
	clock_secs += clock_micros / 1000000;
	clock_micros %= 1000000;
}

static struct ftp_node node;
static struct update_info ui;

// A transfer that starts now, up to its first update
static void start(unsigned int total)
{
	memset(&ui, 0, sizeof(ui));
	ui.ui_ftpnode = &node;
	ui.ui_total_bytes = total;
	init_xfer_time(&ui);
	bars = lines = 0;
	xfer_update(&ui, total, 0);
}

// The first line of a transfer with that many bytes done after a second
static const char *line_at(unsigned int total, unsigned int done)
{
	start(total);
	later(1000000);
	xfer_update(&ui, total, done);
	return bytes_line;
}

int main(void)
{
	const unsigned int block = 8 * 1024, total = 60 * 1024 * 1024;
	int i;

	clock_secs = 1000;
	start(total);
	check(bars == 1, "the bar shows the start of a file");
	for (i = 0; i < 3000; i++)
	{
		later(1000);
		xfer_update(&ui, total, block);
	}
	printf("3000 blocks in 3 s: %d updates of the bar, %d of the text\n", bars - 1, lines);
	check(bars == 1 + 12, "the bar moves four times a second");
	check(lines == 3, "the text changes once a second");
	check(shown == 3000 * block, "the bar shows all bytes so far");
	bars = 0;
	xfer_update(&ui, total, 0);
	check(bars == 1 && shown == total, "the end of a file shows at once");

	start(total);
	later(100000);
	xfer_update(&ui, total, block);
	check(bars == 1, "no update a tenth of a second after the last one");
	clock_secs -= 3600;
	xfer_update(&ui, total, block);
	check(bars == 2, "a clock set back does not stop the bar");
	node.fn_flags |= LST_ABORT;
	check(xfer_update(&ui, total, block) && bars == 2, "an abort counts between two updates");
	node.fn_flags = 0;

	check(strstr(line_at(1000, 250), " 25%") != 0, "the percentage of a small file");
	check(strstr(line_at(total, total / 5 * 4), " 80%") != 0, "the percentage of a file over 42 MB");
	puts(bytes_line);
	check(strstr(line_at(4000000000u, 3999999999u), " 99%") != 0, "the percentage of a file of 4 GB");
	check(strstr(line_at(0xffffffff, 1000), "/???") && !strchr(bytes_line, '%'), "no percentage without a size");

	start(100000);
	later(1000000);
	for (i = 0; i < 3725; i++)
	{
		later(1000000);
		xfer_update(&ui, 100000, 2);
	}
	puts(times_line);
	check(strstr(times_line, " 1:02:06") != 0, "hours, minutes and seconds");
	printf("result: %s\n", failures ? "FAIL" : "PASS");
	return failures != 0;
}
