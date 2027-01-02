/* pbx_fit.hpp - PB-X: language prompts on a screen narrower than 80 columns (pbx_fit.cpp).
   With 80 columns or more nothing here does anything. */
#pragma once
#include <string>
#include <vector>
#include <utility>
#include <initializer_list>

bool pbx_narrow();                                  /* the caller has fewer than 80 columns (and no Avatar) */
int  pbx_fit_width(int wide);                       /* the most characters on a line: wide, or what a narrow screen has */

/* fossilio::send() has one of these for each text: a language prompt is laid out for the screen's width */
struct PbxFitScope { bool mine; PbxFitScope(const char *text); PbxFitScope(); ~PbxFitScope(); };      /* no text: all that is sent is one prompt */
struct PbxFitPause { bool was; PbxFitPause(); ~PbxFitPause(); };       /* a prompt that shows a file, runs a program ... */
struct PbxFitFields { PbxFitFields(); ~PbxFitFields(); };              /* what is shown now is a prompt too (pbx_show_fields) */
bool pbx_fit_take(char c);                          /* true: kept, it goes out with the rest of the prompt */
void pbx_fit_emit();                                /* what was kept goes out now */
int  pbx_fit_col();                                 /* the column the next character gets */

extern int pbx_fit_lines;                           /* lines added since the call started */
int  pbx_fit_rows(std::initializer_list<const char *> prompts);        /* the lines that these prompts, one after the other, take on this screen */
int  pbx_fit_visible(const char *prompt);           /* the characters of a prompt without its codes and fields */
void pbx_fit_wipe(int lines_before);                /* wipes a prompt that may have taken more than one line */

void pbx_fit_line(const char *prompt);              /* shows a prompt that stands at a fixed place: each line of it stays one line */

/* A table: a heading and rows with fixed columns, 80 wide.  Whole columns are left out and the wide ones get
   narrower, the same in the heading, the rows and the lines, so that all of them fit and stay in step.
      row    the prompt with the row's fields (|$R30|&1 or %-20.20c)
      keep   the fields to keep, by number; tail: columns wanted for what follows the row
      widths of fields without one of their own */
struct PbxFitTable
{
   std::vector<std::pair<int, int>> keep;           /* columns [first, last), from 0 */
   PbxFitTable(const char *row, std::initializer_list<int> fields, int tail = 0, std::initializer_list<std::pair<int, int>> widths = {});
   PbxFitTable();                                   /* no columns out: a line is cut at the edge */
   bool squeeze = false;                            /* wide gaps go before anything is cut */
   struct Row { const PbxFitTable *was; int col; Row(const PbxFitTable& t); ~Row(); };      /* while a line of it is shown */
};
