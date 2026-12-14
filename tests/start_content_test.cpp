#include "start_content.h"

#include <algorithm>
#include <cassert>

int main() {
    using namespace loom::shell;
    using K = StartKind;
    using P = loom::shell::StartPage;
    const std::vector<loom::sys::CatalogApp> apps{
        {L"Cámara", L"camera", L"camara"}, {L"Editor", L"editor", L"editor"}};
    const std::vector<loom::sys::RecentDocument> docs{{L"Exposición.pdf", L"C:\\test\\Exposición.pdf"}};
    const auto search = [&](const wchar_t* text) { return StartRows(P::Search, true, text, apps, docs); };
    assert(search(L"CAMARA").front().id == L"camera");
    assert(search(L"exposicion").front().kind == K::Document);
    assert(search(L"descargas").front().kind == K::Folder);
    assert(search(L"bluetooth").front().id == L"ms-settings:bluetooth");
    assert(search(L"audio").front().id == L"ms-settings:sound");
    assert(search(L"defender").front().id == L"windowsdefender:");
    assert(search(L"drivers").front().id == L"devmgmt.msc");
    assert(search(L"loom").front().kind == K::Loom);
    assert(search(L"unmatched.exe").front().kind == K::More);
    assert(StartRows(P::Apps, true, {}, apps, docs).size() == 4);
    assert(StartRows(P::System, false, {}, apps, {}).size() == 22);
    auto files = StartRows(P::Files, true, {}, apps, {});
    assert(files.front().text == L"Carpetas" && files.size() == 9);
    assert(StartRows(P::Files, false, {}, apps, docs)[1].id == docs.front().path);
    for (int i = 0; i < 1000; ++i) {
        const auto results = search(L"");
        assert(results.size() == 34 && results.back().kind == K::More);
    }
}
