#include "start_content.h"

#include <algorithm>
#include <cwctype>

namespace loom::shell {
namespace {
struct Link {
    const wchar_t* en;
    const wchar_t* es;
    const wchar_t* target;
    const wchar_t* icon;
    const wchar_t* keywords;
};

constexpr Link folders[] = {
    {L"Downloads", L"Descargas", L"shell:Downloads", L"download", L""},
    {L"Documents", L"Documentos", L"shell:Personal", L"description", L""},
    {L"Desktop", L"Escritorio", L"shell:Desktop", L"desktop_windows", L""},
    {L"Pictures", L"Imágenes", L"shell:My Pictures", L"image", L"fotos photos"},
    {L"Music", L"Música", L"shell:My Music", L"music_note", L""},
    {L"Videos", L"Vídeos", L"shell:My Video", L"movie", L""},
    {L"This PC", L"Este equipo", L"shell:MyComputerFolder", L"computer", L"discos drives"},
    {L"Recycle Bin", L"Papelera de reciclaje", L"shell:RecycleBinFolder", L"delete", L"trash"},
};
constexpr Link settings[] = {
    {L"Loom settings", L"Ajustes de Loom", L"", L"palette", L"personalizar tema configuracion"},
    {L"System and about", L"Sistema e información", L"ms-settings:about", L"info", L"acerca specs especificaciones pc"},
    {L"Display", L"Pantalla", L"ms-settings:display", L"monitor", L"resolucion brillo escala brightness"},
    {L"Sound", L"Sonido", L"ms-settings:sound", L"volume_up", L"audio volumen microfono microphone"},
    {L"Bluetooth and devices", L"Bluetooth y dispositivos", L"ms-settings:bluetooth", L"bluetooth", L"mouse teclado raton"},
    {L"Printers and scanners", L"Impresoras y escáneres", L"ms-settings:printers", L"print", L"impresora scanner"},
    {L"Network and internet", L"Red e Internet", L"ms-settings:network", L"wifi", L"wifi wi-fi ethernet vpn proxy"},
    {L"Personalization", L"Personalización", L"ms-settings:personalization", L"wallpaper", L"fondo temas colores tema"},
    {L"Installed apps", L"Aplicaciones instaladas", L"ms-settings:appsfeatures", L"apps", L"uninstall desinstalar programas"},
    {L"Startup apps", L"Aplicaciones de inicio", L"ms-settings:startupapps", L"rocket_launch", L"arranque boot inicio"},
    {L"Storage", L"Almacenamiento", L"ms-settings:storagesense", L"storage", L"espacio disco disk"},
    {L"Power and battery", L"Energía y batería", L"ms-settings:powersleep", L"battery_full", L"suspension sleep"},
    {L"Accounts", L"Cuentas", L"ms-settings:yourinfo", L"person", L"perfil usuario user"},
    {L"Time and date", L"Fecha y hora", L"ms-settings:dateandtime", L"schedule", L"reloj zona horaria timezone"},
    {L"Language and region", L"Idioma y región", L"ms-settings:regionlanguage", L"language", L"teclado keyboard"},
    {L"Accessibility", L"Accesibilidad", L"ms-settings:easeofaccess", L"accessibility_new", L""},
    {L"Privacy and security", L"Privacidad y seguridad", L"ms-settings:privacy", L"shield", L"permisos camara microfono"},
    {L"Windows Security", L"Seguridad de Windows", L"windowsdefender:", L"security", L"defender antivirus firewall"},
    {L"Windows Update", L"Windows Update", L"ms-settings:windowsupdate", L"update", L"actualizaciones"},
    {L"Task Manager", L"Administrador de tareas", L"taskmgr.exe", L"monitor_heart", L"procesos rendimiento cpu ram"},
    {L"Device Manager", L"Administrador de dispositivos", L"devmgmt.msc", L"memory", L"drivers controladores hardware"},
    {L"Control Panel", L"Panel de control", L"control.exe", L"settings", L""},
};
} // namespace

std::vector<StartRow> StartRows(StartPage page, bool es, const std::wstring& query,
                                const std::vector<sys::CatalogApp>& apps,
                                const std::vector<sys::RecentDocument>& recent) {
    using K = StartKind;
    std::vector<StartRow> out;
    if (page == StartPage::Apps) {
        wchar_t letter = 0;
        for (const auto& app : apps) {
            const wchar_t first = app.folded.empty() ? L'#' : app.folded[0];
            const wchar_t group = std::iswalpha(first) ? static_cast<wchar_t>(std::towupper(first)) : L'#';
            if (group != letter) {
                letter = group;
                out.push_back({K::Heading, std::wstring(1, group), {}});
            }
            out.push_back({K::App, app.name, app.id});
        }
        return out;
    }
    const bool search = page == StartPage::Search;
    const auto q = sys::FoldForSearch(query);
    std::vector<StartRow> partial;
    const auto add = [&](const std::wstring& match, K kind, const std::wstring& text,
                         const std::wstring& target, const wchar_t* icon) {
        const auto at = search ? match.find(q) : 0;
        if (at != std::wstring::npos) (at ? partial : out).push_back({kind, text, target, icon});
    };
    const auto links = [&](const auto& list, K kind) {
        for (const auto& l : list) {
            const std::wstring name = es ? l.es : l.en;
            add(sys::FoldForSearch(name + L" " + (es ? l.en : l.es) + L" " + l.keywords),
                *l.target ? kind : K::Loom, name, l.target, l.icon);
        }
    };
    if (search) {
        for (const auto& app : apps) add(app.folded, K::App, app.name, app.id, L"apps");
    }
    if (search || page == StartPage::Files) {
        if (!search && !recent.empty()) out.push_back({K::Heading, es ? L"Recientes" : L"Recent", {}});
        for (const auto& doc : recent) add(sys::FoldForSearch(doc.name), K::Document, doc.name, doc.path, L"draft");
        if (!search) out.push_back({K::Heading, es ? L"Carpetas" : L"Folders", {}});
        links(folders, K::Folder);
    }
    if (search || page == StartPage::System) links(settings, K::Setting);
    if (search) {
        out.insert(out.end(), partial.begin(), partial.end());
        out.push_back({K::More, es ? L"Continuar en el buscador de Loom" : L"Continue in Loom Search", query, L"search"});
    }
    return out;
}

} // namespace loom::shell
