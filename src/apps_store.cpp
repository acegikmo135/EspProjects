#include <memory>
#include "apps.h"
#include "appstore.h"
#include "storage.h"
#include "net.h"
#include "settings.h"

namespace apps {
using ui::Item; using ui::ListScreen;

static void installEntry(const appstore::StoreEntry& e, std::function<void()> done) {
  ui::busyBegin("Installing " + e.name);
  String err;
  bool ok = appstore::installFromStore(e, [&](size_t d, size_t t) { char b[32]; snprintf(b, sizeof b, "%u KB", (unsigned)(d / 1024)); return ui::busyUpdate(b, t ? (int)(d * 100 / t) : -1); }, err);
  ui::busyEnd();
  if (ok) { rescan(); ui::toast(e.name + " installed"); if (done) done(); } else ui::alert("Install failed", err);
}

ui::Screen* makeStore(int) {
  auto* l = new ListScreen("App Store");
  auto online = std::make_shared<std::vector<appstore::StoreEntry>>();
  auto loaded = std::make_shared<bool>(false);
  auto errMsg = std::make_shared<String>();
  l->actionIcon = IC_SYNC;
  auto load = [l, online, loaded, errMsg] {
    if (!net::connected()) { *errMsg = "Not connected to Wi-Fi"; *loaded = false; l->refresh(); return; }
    ui::busyBegin("Loading store", false); ui::busyUpdate(cfg.storeUrl);
    String err; *loaded = appstore::fetchIndex(*online, err); *errMsg = err; ui::busyEnd(); l->refresh();
  };
  l->onAction = load;
  l->rebuild = [l, online, loaded, errMsg](ListScreen& s) {
    // installed
    auto inst = appstore::installed();
    Item h1; h1.kind = Item::HEADER; h1.title = "Installed (" + String(inst.size()) + ")"; s.items.push_back(h1);
    if (!storage::ready()) { Item i; i.title = storage::stateText(); i.sub = "Apps are stored on the " SD_PART_LABEL " partition"; s.items.push_back(i); }
    for (auto& m : inst) {
      Item it; it.title = m.name; it.sub = "v" + m.version + (m.author.length() ? "  by " + m.author : ""); it.kind = Item::NAV; it.icon = IC_NONE; it.glyph = m.glyph.length() ? m.glyph : m.name.substring(0, 1); it.iconCol = m.color;
      it.onTap = [m] { launch(m.id); };
      it.onLong = [m, l] { ui::confirm("Uninstall " + m.name + "?", "The app and its data will be deleted.", [m, l] { appstore::uninstall(m.id); rescan(); l->refresh(); }, "Uninstall"); };
      s.items.push_back(it);
    }
    // sd card
    Item h2; h2.kind = Item::HEADER; h2.title = "On SD card (/install)"; s.items.push_back(h2);
    std::vector<storage::DirEntry> es; bool any = false;
    if (storage::listDir("/install", es)) for (auto& e : es) {
      String n = e.name; n.toLowerCase(); if (e.isDir || !n.endsWith(".app") || e.name.startsWith(".")) continue;
      any = true; Item it; it.title = e.name; it.sub = storage::humanSize(e.size); it.icon = IC_DOWNLOAD; it.iconCol = col::ACCENT2; it.kind = Item::NAV;
      String p = "/install/" + e.name;
      it.onTap = [p, l] { ui::confirm("Install app?", storage::baseName(p), [p, l] {
        ui::busyBegin("Installing", false); ui::busyUpdate(storage::baseName(p)); String err; bool ok = appstore::installFile(p, err); ui::busyEnd();
        if (ok) { rescan(); ui::toast("Installed"); l->refresh(); } else ui::alert("Install failed", err); }, "Install"); };
      s.items.push_back(it);
    }
    if (!any) { Item i; i.title = "Drop .app files into /install"; i.sub = "Copy them from a PC or upload via the web file manager"; s.items.push_back(i); }
    // online
    Item h3; h3.kind = Item::HEADER; h3.title = "Online store"; s.items.push_back(h3);
    if (!*loaded) {
      Item i; i.kind = Item::BUTTON; i.title = errMsg->length() ? *errMsg : "Tap to browse the online store"; i.sub = errMsg->length() ? "Tap to retry" : cfg.storeUrl; i.icon = IC_STORE; i.iconCol = RGB(30, 136, 229);
      i.onTap = [l] { l->onAction(); }; s.items.push_back(i);
    }
    for (auto& e : *online) {
      String have; bool isIn = appstore::isInstalled(e.id, &have);
      bool upd = isIn && appstore::compareVersions(have, e.version) < 0;
      Item it; it.title = e.name; it.sub = e.desc; it.value = isIn ? (upd ? "Update" : "Installed") : "Get"; it.kind = Item::NAV; it.icon = IC_NONE; it.glyph = e.name.substring(0, 1); { static const uint16_t pal[6] = {RGB(10, 132, 255), RGB(48, 209, 88), RGB(255, 159, 10), RGB(191, 90, 242), RGB(255, 55, 95), RGB(100, 210, 255)}; uint32_t hsh = 0; for (size_t q = 0; q < e.id.length(); q++) hsh = hsh * 31 + e.id[q]; it.iconCol = pal[hsh % 6]; }
      appstore::StoreEntry en = e;
      it.onTap = [en, isIn, upd, l] {
        String body = en.desc + "\n\nVersion " + en.version + (en.author.length() ? "\nBy " + en.author : "") + (en.size ? "\nSize " + storage::humanSize(en.size) : "");
        if (isIn && !upd) { ui::alert(en.name, body + "\n\nAlready installed."); return; }
        ui::confirm(en.name, body, [en, l] { installEntry(en, [l] { l->refresh(); }); }, upd ? "Update" : "Install");
      };
      s.items.push_back(it);
    }
  };
  l->rowH = 52;
  // auto-load the online list on first open when Wi-Fi is up
  auto tried = std::make_shared<bool>(false);
  l->ticker = [load, loaded, tried](uint32_t) { if (!*tried && !*loaded && net::connected() && storage::ready()) { *tried = true; load(); } };
  return l;
}
}  // namespace apps
