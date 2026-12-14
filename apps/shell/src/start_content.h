#pragma once

#include "loom/sys/app_catalog.h"

namespace loom::shell {

enum class StartPage { Pinned, Apps, Files, System, Search };
enum class StartKind { Heading, App, Folder, Document, Setting, Loom, More };

struct StartRow {
    StartKind kind;
    std::wstring text;
    std::wstring id;
    const wchar_t* icon = L"apps";
    bool Heading() const { return kind == StartKind::Heading; }
};

std::vector<StartRow> StartRows(StartPage page, bool spanish, const std::wstring& query,
                                const std::vector<sys::CatalogApp>& apps,
                                const std::vector<sys::RecentDocument>& recent);

} // namespace loom::shell
