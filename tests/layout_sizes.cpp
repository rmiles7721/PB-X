// Records the size of every PBLIB structure that is stored in a data
// file.  Each SZ() line makes the compiler emit an undefined reference
// to a function whose name contains sizeof(T), e.g. "pbx_sz_TpUser<1340>".
// tests/check_layouts.sh reads those names back with nm, for any target,
// including cross-compiled Windows objects that can't be run here.

#include "pblib.hpp"

template<int N> void pbx_size_of_QDate();
template<int N> void pbx_size_of_QTime();
template<int N> void pbx_size_of_TpAccessFlags();
template<int N> void pbx_size_of_TpCombinedType();
template<int N> void pbx_size_of_TpTimeFrame();
template<int N> void pbx_size_of_TpAccessRecord();
template<int N> void pbx_size_of__TpUserIdx();
template<int N> void pbx_size_of__TpUser();
template<int N> void pbx_size_of__TpConfig();
template<int N> void pbx_size_of_TpLanguageFile();
template<int N> void pbx_size_of__TpMenuFile();
template<int N> void pbx_size_of__TpMenuItem();
template<int N> void pbx_size_of__TpFilesIdx();
template<int N> void pbx_size_of__TpAreaGroup();
template<int N> void pbx_size_of__TpFileArea();
template<int N> void pbx_size_of__TpMsgArea();
template<int N> void pbx_size_of__TpProtocol();
template<int N> void pbx_size_of__TpPrivateFile();
template<int N> void pbx_size_of__TpLimit();

#define SZ(T) pbx_size_of_##T<(int)sizeof(T)>();

void pbx_layout_sizes()
{
    SZ(QDate) SZ(QTime)
    SZ(TpAccessFlags) SZ(TpCombinedType) SZ(TpTimeFrame) SZ(TpAccessRecord)
    SZ(_TpUserIdx) SZ(_TpUser) SZ(_TpConfig) SZ(TpLanguageFile)
    SZ(_TpMenuFile) SZ(_TpMenuItem) SZ(_TpFilesIdx) SZ(_TpAreaGroup)
    SZ(_TpFileArea) SZ(_TpMsgArea) SZ(_TpProtocol) SZ(_TpPrivateFile) SZ(_TpLimit)
}
