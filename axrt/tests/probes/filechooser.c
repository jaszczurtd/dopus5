/* Check the AxRT bridge with one reusable ASL file requester. The GUI
 * tests drive the GTK helper with a real DOpus requester. */
#include <proto/asl.h>
#include <proto/dos.h>
#include <libraries/asl.h>
#include <dopus/linux_filechooser.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const names[] = {"one space", "two\nlines"};
static const char *drawer;
static int step, calls;

static int choose(const struct AxrtFileChooser *req)
{
	calls++;
	switch (step)
	{
	case 0:
		if (strcmp(req->title, "chooser probe") || strcmp(req->drawer, drawer) || !(req->flags1 & FRF_DOMULTISELECT) ||
			req->path_capacity != 256)
			return 0;
		return req->select(req->context, drawer, names, 2, "#?.txt");
	case 1:
		return 0;
	case 2:
		if (!(req->flags2 & FRF_DRAWERSONLY) || req->path_capacity != 4100)
			return 0;
		return req->select(req->context, drawer, NULL, 0, NULL);
	case 3:
		return req->accept_pattern && req->reject_pattern && MatchPatternNoCase(req->accept_pattern, "archive.txt") &&
			   MatchPatternNoCase(req->reject_pattern, "archive.info");
	}
	return 0;
}

static int selected(const struct FileRequester *req)
{
	return !strcmp(req->fr_Drawer, drawer) && !strcmp(req->fr_File, names[0]) && req->fr_NumArgs == 2 &&
		   req->fr_Pattern && !strcmp(req->fr_Pattern, "#?.txt") && req->fr_ArgList && req->fr_ArgList[0].wa_Lock &&
		   req->fr_ArgList[0].wa_Lock == req->fr_ArgList[1].wa_Lock && !strcmp(req->fr_ArgList[0].wa_Name, names[0]) &&
		   !strcmp(req->fr_ArgList[1].wa_Name, names[1]);
}

int main(void)
{
	struct FileRequester *req;
	char accept[32], reject[32];
	int passed = 0;

	drawer = getenv("META_DIR");
	if (!drawer)
		return 1;

	req = AllocAslRequestTags(ASL_FileRequest,
							  ASLFR_DoMultiSelect,
							  TRUE,
							  ASLFR_InitialDrawer,
							  (IPTR)drawer,
							  ASLFR_TitleText,
							  (IPTR) "chooser probe",
							  TAG_END);
	if (!req)
		return 1;
	if (!AslRequestTags(req, AXRT_ASL_FILE_CHOOSER, (IPTR)choose, TAG_END) || !selected(req))
		goto done;
	step++;
	if (AslRequestTags(req, AXRT_ASL_FILE_CHOOSER, (IPTR)choose, TAG_END) || !selected(req))
		goto done;
	step++;
	if (!AslRequestTags(
			req, AXRT_ASL_FILE_CHOOSER, (IPTR)choose, ASLFR_DrawersOnly, TRUE, AXRT_ASL_FILE_CAPACITY, 4100, TAG_END) ||
		strcmp(req->fr_Drawer, drawer) || req->fr_File[0] || req->fr_ArgList || req->fr_NumArgs || calls != 3)
		goto done;
	if (ParsePatternNoCase("#?.txt", accept, sizeof(accept)) < 0 ||
		ParsePatternNoCase("#?.info", reject, sizeof(reject)) < 0)
		goto done;
	step++;
	if (!AslRequestTags(req,
						AXRT_ASL_FILE_CHOOSER,
						(IPTR)choose,
						ASLFR_AcceptPattern,
						(IPTR)accept,
						ASLFR_RejectPattern,
						(IPTR)reject,
						TAG_END))
		goto done;
	memset(accept, 0, sizeof(accept));
	memset(reject, 0, sizeof(reject));
	if (!AslRequestTags(req, AXRT_ASL_FILE_CHOOSER, (IPTR)choose, TAG_END) || calls != 5)
		goto done;
	passed = 1;

done:
	FreeAslRequest(req);
	puts(passed ? "result: PASS ASL multi-select, cancellation and pattern reuse"
				: "result: FAIL ASL file chooser results");
	return !passed;
}
