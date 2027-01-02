/* langview.hpp - PB-X: shows a language prompt on a black screen, as a caller sees it, until a key is pressed.
   lf: the language's settings (where its screens are); all: every prompt of it.  Changes nothing. */
#pragma once

void view_prompt(const char *lang, const LanguageFile& lf, const _LanguageString& l, const _LanguageString *all, int num);
