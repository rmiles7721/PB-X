#ifndef _ANSI_ESC_H_
#define _ANSI_ESC_H_ 1

#include <stdio.h>
#include <stdbool.h>
struct edit_buffer;

enum { ANS_ASCII, ANS_ANSI, ANS_PIPE };        /* pipe: |00-|31 colour codes */
struct ans_options {
	bool clear;                             /* starts with a clear screen */
	int  type;
	bool crlf;                              /* ends with a new line */
	int  line;                              /* ANSI: no line longer than this; 0 = no limit */
};

void ans_read(FILE * input, struct edit_buffer * buffer);
void ans_read_as(FILE * input, struct edit_buffer * buffer, struct ans_options * found);
void ans_write(FILE * output, struct edit_buffer * buffer);
void ans_write_as(FILE * output, struct edit_buffer * buffer, const struct ans_options * how);

#endif
