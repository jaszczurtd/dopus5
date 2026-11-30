#ifndef DOPUS_PROGRAM_LINUX_FILECHOOSER_H
#define DOPUS_PROGRAM_LINUX_FILECHOOSER_H

struct AxrtFileChooser;
int session_filechooser(const struct AxrtFileChooser *request);
BOOL session_asl_quitting(void);

#endif
