/*

Directory Opus 5
AxRT (Linux) port: dialogs of the Linux desktop for simple requesters

This program is free software; you can redistribute it and/or
modify it under the terms of the AROS Public License version 1.1.

*/

#ifndef LINUX_DIALOG_H
#define LINUX_DIALOG_H

/* L_DoSimpleRequest() asks here first. With the frames on, a requester with
   buttons only shows as a dialog of the desktop; returns TRUE and the
   requester's result in *answer. FALSE: the requester of Intuition shows
   (frames off, a text field, check box or file button, no helper, or the
   dialog did not come up). */
BOOL linux_dialog_request(struct Window *parent, struct DOpusSimpleRequest *simple, short *answer);

#endif
