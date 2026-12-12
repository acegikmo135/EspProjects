#include "apps.h"
#include "storage.h"
#include "appstore.h"
#include "net.h"
#include "settings.h"
#include "ota.h"
#include <algorithm>

namespace apps {
using ui::Item; using ui::ListScreen;
void otaFromSdFile(const String& path);

static bool endsWithI(String s, const char* ext) { s.toLowerCase(); return s.endsWith(ext); }

static void installAppFile(const String& path, std::function<void()> done = nullptr) {
  ui::confirm("Install app?", storage::baseName(path), [path, done] {
    ui::busyBegin("Installing app", false); ui::busyUpdate(storage::baseName(path));
    String err; bool ok = appstore::installFile(path, err); ui::busyEnd();
    if (ok) { rescan(); ui::toast("App installed"); if (done) done(); } else ui::alert("Install failed", err);
  }, "Install");
}

static void openFile(const String& path, std::function<void()> refresh) {
  String n = storage::baseName(path);
  if (endsWithI(n, ".app")) { installAppFile(path, refresh); return; }
  if (endsWithI(n, ".bin")) { otaFromSdFile(path); return; }
  static const char* txt[] = {".txt", ".md", ".log", ".json", ".csv", ".lua", ".ini", ".cfg", ".xml", ".html", ".js", ".py", ".c", ".h", ".cpp"};
  for (auto* e : txt) if (endsWithI(n, e)) {
    String s; if (!storage::readFile(path, s, 24 * 1024)) { ui::toast("Cannot read file"); return; }
    if (storage::fileSize(path) > 24 * 1024) s += "\n\n[truncated - file is larger than 24 KB]";
    ui::push(makeTextViewer(n, s)); return;
  }
  ui::alert(n, "No viewer for this file type.\nSize: " + storage::humanSize(storage::fileSize(path)));
}

class FilesList : public ListScreen {
 public:
  String path;
  explicit FilesList(const String& p) : ListScreen("Files"), path(p) {
    actionIcon = IC_PLUS;
    onAction = [this] {
      ui::menu("Create in " + path, {{"New folder", [this] { ui::textInput("Folder name", "", [this](const String& n) { if (n.length() && storage::mkdirs(storage::join(path, n))) refresh(); else ui::toast("Failed"); }); }},
                                     {"New text file", [this] { ui::textInput("File name", "note.txt", [this](const String& n) { if (!n.length()) return; String p2 = storage::join(path, n); ui::textInput("Content", "", [this, p2](const String& t) { storage::writeFile(p2, t); refresh(); }, false, true); }); }}});
    };
    rebuild = [this](ListScreen& s) {
      title = path == "/" ? "Files" : storage::baseName(path);
      if (!storage::ready()) { s.emptyText = storage::stateText(); return; }
      std::vector<storage::DirEntry> es;
      if (!storage::listDir(path, es)) { s.emptyText = "Cannot open folder"; return; }
      s.emptyText = "Empty folder";
      std::sort(es.begin(), es.end(), [](const storage::DirEntry& a, const storage::DirEntry& b) { if (a.isDir != b.isDir) return a.isDir; String x = a.name, y = b.name; x.toLowerCase(); y.toLowerCase(); return x < y; });
      for (auto& e : es) {
        Item it; it.title = e.name; String full = storage::join(path, e.name);
        if (e.isDir) { it.icon = IC_FOLDER; it.iconCol = RGB(255, 152, 0); it.kind = Item::NAV; it.onTap = [this, full] { path = full; sc.pos = 0; refresh(); }; }
        else { it.icon = endsWithI(e.name, ".app") ? IC_APP : endsWithI(e.name, ".bin") ? IC_UPDATE : IC_FILE; it.iconCol = RGB(96, 125, 139); it.sub = storage::humanSize(e.size); it.onTap = [this, full] { openFile(full, [this] { refresh(); }); }; }
        bool dir = e.isDir; String nm = e.name;
        it.onLong = [this, full, dir, nm] {
          ui::menu(nm, {{"Delete", [this, full, nm] { ui::confirm("Delete " + nm + "?", "This cannot be undone.", [this, full] { if (storage::removeRecursive(full)) refresh(); else ui::toast("Delete failed"); }, "Delete"); }},
                        {"Rename", [this, full, nm] { ui::textInput("Rename", nm, [this, full](const String& t) { if (t.length() && storage::rename(full, storage::join(storage::parentOf(full), t))) refresh(); else ui::toast("Rename failed"); }); }}});
        };
        s.items.push_back(it);
      }
    };
    backHook = [this] { if (path != "/" && path.length()) { path = storage::parentOf(path); sc.pos = 0; refresh(); return true; } return false; };
  }
};
ui::Screen* makeFiles(const String& p) { return new FilesList(p); }

// ------------------------------------------------------------------ notes
class NoteView : public ui::Screen {
  String path, title, text; std::vector<String> lines; ui::Scroller sc; std::function<void()> changed;
  void reflow() { lines.clear(); gfx::wrap(text.length() ? text : "(empty note - tap the pencil to edit)", 216, F_SMALL, lines); sc.maxPos = max(0, (int)lines.size() * 17 + 16 - ui::BODY_H); }
 public:
  NoteView(const String& p, std::function<void()> ch) : path(p), changed(ch) { title = storage::baseName(p); title.replace(".txt", ""); storage::readFile(p, text, 16 * 1024); reflow(); }
  void draw() override {
    for (size_t i = 0; i < lines.size(); i++) { int y = ui::BODY_Y + 14 + (int)(i * 17 - sc.pos); if (y > ui::BODY_Y - 10 && y < ui::CY + ui::CH + 10) gfx::text(12, y, lines[i], F_SMALL, text.length() ? col::TEXT : col::TEXT2, 0); }
    ui::appBar(title, IC_NOTES);
  }
  void onTouch(const TouchEvt& e) override {
    if (e.ph == TouchEvt::DOWN) sc.down(e.y); else if (e.ph == TouchEvt::MOVE) sc.move(e.y);
    else if (e.ph == TouchEvt::UP) { sc.up(); if (e.isTap() && ui::inActionBtn(e.x, e.y)) ui::textInput(title, text, [this](const String& t) { text = t; storage::writeFile(path, t); reflow(); if (changed) changed(); }, false, true); }
  }
  void onTick(uint32_t) override { if (sc.update()) ui::invalidate(); }
};

ui::Screen* makeNotes() {
  auto* l = new ListScreen("Notes");
  l->emptyText = storage::ready() ? "No notes yet - tap +" : storage::stateText();
  l->actionIcon = IC_PLUS;
  l->onAction = [l] {
    if (!storage::ready()) { ui::toast("SD card not mounted"); return; }
    ui::textInput("New note", "", [l](const String& t) {
      if (!t.length()) return; storage::mkdirs("/notes");
      String first = t.substring(0, min(24, (int)t.length())); first.replace('\n', ' '); for (size_t i = 0; i < first.length(); i++) if (!isalnum(first[i]) && first[i] != ' ') first.setCharAt(i, '_');
      first.trim(); if (!first.length()) first = "note";
      String p = "/notes/" + first + ".txt"; for (int n = 2; storage::exists(p); n++) p = "/notes/" + first + " " + String(n) + ".txt";
      storage::writeFile(p, t); l->refresh();
    }, false, true);
  };
  l->rebuild = [l](ListScreen& s) {
    std::vector<storage::DirEntry> es; if (!storage::listDir("/notes", es)) return;
    for (auto& e : es) {
      if (e.isDir || !endsWithI(e.name, ".txt")) continue;
      String p = "/notes/" + e.name, preview; storage::readFile(p, preview, 80); preview.replace('\n', ' ');
      Item it; it.title = e.name.substring(0, e.name.length() - 4); it.sub = preview; it.icon = IC_NOTES; it.iconCol = RGB(251, 192, 45); it.kind = Item::NAV;
      it.onTap = [p, l] { ui::push(new NoteView(p, [l] { l->refresh(); })); };
      String nm = it.title; it.onLong = [p, nm, l] { ui::confirm("Delete note?", nm, [p, l] { storage::remove(p); l->refresh(); }, "Delete"); };
      s.items.push_back(it);
    }
  };
  return l;
}
}  // namespace apps
