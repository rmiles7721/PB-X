/* PB-X: matrix login (pbx_matrix.cpp, docs/MATRIX.md) */
#pragma once
#include <string>
extern bool pbx_matrix_on, pbx_matrix_done;
std::string pbx_matrix_menu();
void pbx_matrix_login();
void pbx_matrix_apply(char *);     /* functions 95, 96, 97 */
void pbx_matrix_check(char *);
void pbx_matrix_enter(char *data);
bool pbx_rlogin_session();
