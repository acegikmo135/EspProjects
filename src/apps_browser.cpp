// Lightweight text browser: fetches a page over HTTP(S), turns the HTML into styled, wrapped text with tappable links.
// No JavaScript, CSS or images (alt text is shown instead).
#include "apps.h"
#include "net.h"
#include "settings.h"

namespace apps {
using ui::hit;

namespace {
enum RunKind : uint8_t { R_TEXT, R_PARA, R_BR, R_HR };
enum Style : uint8_t { S_NORM, S_BOLD, S_H1, S_H2, S_H3, S_PRE, S_MUTED, S_QUOTE };
struct Run { RunKind k; Style st; int16_t link; int8_t indent; String t; };
struct Seg { String t; int16_t x, w; uint8_t font; uint8_t st; int16_t link; };
struct Line { int y; uint8_t h; bool hr; std::vector<Seg> segs; };

static String decodeEntities(const String& in) {
  String o; o.reserve(in.length());
  for (size_t i = 0; i < in.length(); i++) {
    char c = in[i];
    if (c != '&') { o += c; continue; }
    int e = in.indexOf(';', i); if (e < 0 || e - (int)i > 9) { o += c; continue; }
    String n = in.substring(i + 1, e); i = e;
    if (n == "amp") o += '&'; else if (n == "lt") o += '<'; else if (n == "gt") o += '>'; else if (n == "quot") o += '"'; else if (n == "apos") o += '\'';
    else if (n == "nbsp") o += ' '; else if (n == "ndash" || n == "mdash") o += '-'; else if (n == "hellip") o += "...";
    else if (n == "lsquo" || n == "rsquo") o += '\''; else if (n == "ldquo" || n == "rdquo") o += '"'; else if (n == "bull" || n == "middot") o += '*';
    else if (n == "copy") o += "(c)"; else if (n == "deg") o += (char)0x7F; else if (n == "raquo") o += ">>"; else if (n == "laquo") o += "<<";
    else if (n.length() && n[0] == '#') {
      long v = (n.length() > 1 && (n[1] == 'x' || n[1] == 'X')) ? strtol(n.c_str() + 2, nullptr, 16) : strtol(n.c_str() + 1, nullptr, 10);
      if (v >= 32 && v < 127) o += (char)v;
      else if (v == 8211 || v == 8212 || v == 8722) o += '-'; else if (v == 8216 || v == 8217) o += '\''; else if (v == 8220 || v == 8221) o += '"';
      else if (v == 8230) o += "..."; else if (v == 8226 || v == 183) o += '*'; else if (v == 176) o += (char)0x7F; else if (v == 160) o += ' ';
      else o += '?';
    } else o += '?';
  }
  return o;
}

static String attr(const String& tag, const char* name) {      // attribute value from the inside of a tag
  String low = tag; low.toLowerCase(); String key = String(name) + "=";
  int p = 0;
  while ((p = low.indexOf(key, p)) >= 0) { if (p == 0 || low[p - 1] == ' ' || low[p - 1] == '\t' || low[p - 1] == '\n') break; p++; }
  if (p < 0) return "";
  p += key.length(); if (p >= (int)tag.length()) return "";
  char q = tag[p]; String v;
  if (q == '"' || q == '\'') { int e = tag.indexOf(q, p + 1); v = e < 0 ? tag.substring(p + 1) : tag.substring(p + 1, e); }
  else { int e = p; while (e < (int)tag.length() && tag[e] != ' ' && tag[e] != '>' && tag[e] != '\t' && tag[e] != '\n') e++; v = tag.substring(p, e); }
  return decodeEntities(v);
}

struct Page {
  String url, title; std::vector<Run> runs; std::vector<String> links; std::vector<Line> lines; int height = 0;
};

// ---- HTML -> runs
static void parseHtml(const String& html, Page& pg) {
  pg.runs.clear(); pg.links.clear(); pg.title = "";
  Style cur = S_NORM; int link = -1; int indent = 0; bool pre = false; int skip = 0, skipNav = 0; bool inTitle = false; bool bold = false;
  String buf;
  auto flush = [&]() {
    if (!buf.length()) return;
    String t = buf; buf = "";
    if (inTitle) { pg.title += t; return; }
    if (skip || skipNav) return;
    t = decodeEntities(t);
    if (!pre) { String o; o.reserve(t.length()); bool sp = false; for (size_t i = 0; i < t.length(); i++) { char c = t[i]; if (c == ' ' || c == '\n' || c == '\r' || c == '\t') { if (!sp) o += ' '; sp = true; } else { o += c; sp = false; } } t = o; }
    if (!t.length()) return;
    { int q = 0; for (size_t k = 0; k < t.length(); k++) if (t[k] == '?') q++; if (t.length() >= 3 && q * 2 > (int)t.length()) return; }   // mostly non-Latin text: font cannot show it
    Style st = cur; if (bold && st == S_NORM) st = S_BOLD;
    pg.runs.push_back({R_TEXT, st, (int16_t)link, (int8_t)indent, t});
  };
  auto para = [&]() { flush(); if (!pg.runs.empty() && pg.runs.back().k != R_PARA) pg.runs.push_back({R_PARA, S_NORM, -1, 0, ""}); };
  size_t n = html.length(), i = 0;
  while (i < n && pg.runs.size() < 6000) {
    char c = html[i];
    if (c != '<') { if ((!skip && !skipNav) || inTitle) buf += c; i++; continue; }
    if (html.startsWith("<!--", i)) { int e = html.indexOf("-->", i + 4); i = e < 0 ? n : e + 3; continue; }
    int e = html.indexOf('>', i); if (e < 0) break;
    String tag = html.substring(i + 1, e); i = e + 1;
    if (!tag.length()) continue;
    bool closing = tag[0] == '/'; if (closing) tag = tag.substring(1);
    if (tag.length() && tag[0] == '!') continue;
    int sp = 0; while (sp < (int)tag.length() && tag[sp] != ' ' && tag[sp] != '\n' && tag[sp] != '\t' && tag[sp] != '/') sp++;
    String name = tag.substring(0, sp); name.toLowerCase();
    if (name == "script" || name == "style" || name == "noscript" || name == "svg" || name == "template" || name == "select" || name == "iframe" || name == "head" || name == "button") {
      if (name == "head") { if (closing) skip = 0; else skip = 1; continue; }
      flush(); if (closing) { if (skip > 0) skip--; } else { skip++; if (tag.endsWith("/")) skip--; }
      continue;
    }
    if (name == "title") { flush(); inTitle = !closing; continue; }
    if (name == "body") { if (!closing) skip = 0; continue; }
    if (name == "nav" || name == "footer" || name == "aside" || name == "form") { flush(); if (closing) { if (skipNav > 0) skipNav--; } else if (!tag.endsWith("/")) skipNav++; continue; }
    if (skip || skipNav) continue;
    if (name == "br") { flush(); pg.runs.push_back({R_BR, S_NORM, -1, 0, ""}); continue; }
    if (name == "hr") { para(); pg.runs.push_back({R_HR, S_NORM, -1, 0, ""}); continue; }
    if (name == "img") { String alt = attr(tag, "alt"); alt.trim(); flush(); if (alt.length() > 1) pg.runs.push_back({R_TEXT, S_MUTED, (int16_t)link, (int8_t)indent, "[" + alt.substring(0, 60) + "]"}); continue; }
    if (name == "a") {
      flush();
      if (closing) link = -1;
      else { String h = attr(tag, "href"); h.trim(); if (h.length() && !h.startsWith("javascript:") && !h.startsWith("mailto:") && !h.startsWith("#") && !h.startsWith("tel:")) { link = pg.links.size(); pg.links.push_back(net::resolveUrl(pg.url, h)); } else link = -1; }
      continue;
    }
    if (name == "b" || name == "strong" || name == "th" || name == "em" || name == "i") { flush(); bold = !closing && name != "em" && name != "i"; if (name == "th") para(); continue; }
    if (name == "h1" || name == "h2" || name == "h3" || name == "h4" || name == "h5" || name == "h6") {
      para(); if (closing) cur = S_NORM; else cur = name == "h1" ? S_H1 : name == "h2" ? S_H2 : S_H3; continue;
    }
    if (name == "pre" || name == "code") { if (name == "pre") para(); pre = !closing && name == "pre" ? true : (name == "pre" ? false : pre); if (name == "pre") cur = closing ? S_NORM : S_PRE; continue; }
    if (name == "blockquote") { para(); indent = closing ? max(0, indent - 12) : indent + 12; cur = closing ? S_NORM : S_QUOTE; continue; }
    if (name == "li") { para(); if (!closing) { pg.runs.push_back({R_TEXT, S_MUTED, -1, (int8_t)indent, "-"}); } continue; }
    if (name == "ul" || name == "ol") { para(); indent = closing ? max(0, indent - 12) : indent + 12; continue; }
    if (name == "p" || name == "div" || name == "tr" || name == "table" || name == "section" || name == "article" || name == "header" ||
        name == "main" || name == "dd" || name == "dt" || name == "dl" || name == "figure" || name == "figcaption" || name == "caption") { para(); continue; }
    if (name == "td") { flush(); if (!closing) buf += ' '; continue; }
  }
  flush();
}

// ---- runs -> wrapped lines
static const int LX = 12, LW = 216;
static FontId fontFor(Style s) { switch (s) { case S_H1: return F_BIG; case S_H2: return F_MED; case S_H3: case S_BOLD: return F_SEMI; case S_PRE: case S_MUTED: return F_TINY; default: return F_SMALL; } }
static int lineH(FontId f) { return f == F_BIG ? 32 : f == F_MED ? 26 : f == F_TINY ? 16 : 20; }
static uint16_t colorFor(uint8_t st, bool link) {
  if (link) return col::ACCENT;
  switch (st) { case S_H1: return col::TEXT; case S_H2: return col::TEXT; case S_H3: return col::TEXT; case S_MUTED: return col::TEXT2; case S_QUOTE: return col::TEXT2; case S_PRE: return col::GOOD; default: return col::TEXT; }
}

static void layoutPage(Page& pg) {
  pg.lines.clear(); int y = 8; Line cur; cur.y = y; cur.h = 0; cur.hr = false; int cx = LX; int ind = 0; bool any = false;
  auto endLine = [&]() { if (!cur.segs.empty()) { y += cur.h; pg.lines.push_back(cur); } cur = Line(); cur.y = y; cur.h = 0; cur.hr = false; cx = LX + ind; any = false; };
  for (auto& r : pg.runs) {
    if (pg.lines.size() > 2500) break;
    if (r.k == R_PARA) { endLine(); if (!pg.lines.empty() && y > 8) y += 7; cur.y = y; continue; }
    if (r.k == R_BR) { endLine(); continue; }
    if (r.k == R_HR) { endLine(); Line h; h.y = y + 4; h.h = 10; h.hr = true; pg.lines.push_back(h); y += 12; cur.y = y; continue; }
    FontId f = fontFor(r.st); int h = lineH(f); ind = r.indent; if (cx < LX + ind && cur.segs.empty()) cx = LX + ind;
    if (r.st == S_H1 || r.st == S_H2) y += 0;
    int spw = gfx::textW(" ", f);
    String t = r.t; int p = 0;
    while (p < (int)t.length()) {
      int e = t.indexOf(' ', p); if (e < 0) e = t.length();
      String word = t.substring(p, e); bool lead = (p == 0 && t[0] == ' ');
      if (word.length() == 0) { p = e + 1; if (!cur.segs.empty()) cx += spw; continue; }
      int w = gfx::textW(word, f);
      bool pre = r.st == S_PRE;
      int need = w + (!cur.segs.empty() && cx > LX + ind && !(cur.segs.back().link != r.link && false) ? spw : 0);
      (void)lead;
      if (cx + need > LX + LW && !cur.segs.empty()) endLine(), cx = LX + ind;
      while (w > LX + LW - cx && word.length() > 1) {            // very long word: hard split
        int k = word.length(); while (k > 1 && gfx::textW(word.substring(0, k), f) > LX + LW - cx) k--;
        Seg s; s.t = word.substring(0, k); s.x = cx; s.w = gfx::textW(s.t, f); s.font = f; s.st = r.st; s.link = r.link; if (h > cur.h) cur.h = h; cur.segs.push_back(s);
        word = word.substring(k); w = gfx::textW(word, f); endLine(); cx = LX + ind;
      }
      bool merge = !cur.segs.empty() && cur.segs.back().font == f && cur.segs.back().st == r.st && cur.segs.back().link == r.link && cx > LX + ind && !pre;
      if (merge) { Seg& b = cur.segs.back(); b.t += " " + word; b.w = gfx::textW(b.t, f); cx = b.x + b.w; }
      else { if (!cur.segs.empty() && cx > LX + ind) cx += spw; Seg s; s.t = word; s.x = cx; s.w = w; s.font = f; s.st = r.st; s.link = r.link; cur.segs.push_back(s); cx += w; }
      if (h > cur.h) cur.h = h;
      any = true; p = e + 1;
    }
  }
  endLine(); pg.height = y + 20;
}

static const char* HOME_HTML =
  "<html><body><h1>Browser</h1><p>Tap the search button to type an address or search words.</p><hr>"
  "<h3>Quick links</h3><ul>"
  "<li><a href='https://html.duckduckgo.com/html/'>DuckDuckGo search</a></li>"
  "<li><a href='https://en.m.wikipedia.org/wiki/Special:Random'>Wikipedia - random article</a></li>"
  "<li><a href='https://news.ycombinator.com/'>Hacker News</a></li>"
  "<li><a href='https://text.npr.org/'>NPR (text)</a></li>"
  "<li><a href='https://lite.cnn.com/'>CNN Lite</a></li>"
  "<li><a href='http://example.com/'>example.com</a></li>"
  "<li><a href='https://wttr.in/?0'>Weather (wttr.in)</a></li>"
  "</ul><hr><p>Text only: pages are shown without images, scripts or styling.</p></body></html>";

static String urlEncode(const String& s) { String o; for (size_t i = 0; i < s.length(); i++) { char c = s[i]; if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '~') o += c; else if (c == ' ') o += '+'; else { char b[4]; snprintf(b, sizeof b, "%%%02X", (unsigned char)c); o += b; } } return o; }
static String host(const String& u) { int p = u.indexOf("://"); if (p < 0) return u; int e = u.indexOf('/', p + 3); String h = u.substring(p + 3, e < 0 ? u.length() : e); if (h.startsWith("www.")) h = h.substring(4); return h; }
}  // namespace

class Browser : public ui::Screen {
  Page pg; ui::Scroller sc; std::vector<String> hist; String startUrl; int pressedLink = -1; int downX = 0, downY = 0; bool loaded = false; String err;
  void showHome() { pg = Page(); pg.url = "about:home"; parseHtml(HOME_HTML, pg); pg.title = "Browser"; layoutPage(pg); sc.pos = 0; sc.maxPos = max(0, pg.height - ui::BODY_H); err = ""; }
  void go(const String& u0, bool push = true) {
    String u = u0; u.trim();
    if (!u.length() || u == "about:home") { if (push) hist.push_back("about:home"); showHome(); return; }
    if (!u.startsWith("http://") && !u.startsWith("https://")) {
      if (u.indexOf(' ') < 0 && u.indexOf('.') > 0) u = "https://" + u; else u = "https://html.duckduckgo.com/html/?q=" + urlEncode(u);
    }
    ui::busyBegin("Loading", true); ui::busyUpdate(host(u));
    String body, ctype; int code = 0;
    bool ok = net::httpPage(u, body, code, ctype, 150000, 15000);
    bool cancelled = !ui::busyUpdate(host(u));
    if (!cancelled && ok) {
      ui::busyUpdate("Rendering...");
      Page np; np.url = u;
      String low = ctype; low.toLowerCase();
      if (low.indexOf("html") >= 0 || low.length() == 0 || body.indexOf("<html") >= 0 || body.indexOf("<HTML") >= 0 || body.indexOf("<body") >= 0) parseHtml(body, np);
      else { np.runs.push_back({R_TEXT, S_PRE, -1, 0, body.substring(0, 20000)}); }
      if (!np.title.length()) np.title = host(u);
      np.title = decodeEntities(np.title); np.title.trim();
      layoutPage(np);
      pg = np; sc.pos = 0; sc.maxPos = max(0, pg.height - ui::BODY_H); err = "";
      if (push) hist.push_back(u);
      if (pg.lines.empty()) err = code >= 400 ? "HTTP " + String(code) : "Empty page";
    } else if (!cancelled) {
      err = net::lastError().length() ? net::lastError() : "Could not load the page";
      if (!hist.size()) showHome();
    }
    ui::busyEnd();
    if (!cancelled && !ok) ui::toast(err, 3000);
  }
  void openEntry() {
    String init = pg.url == "about:home" ? String("") : pg.url;
    ui::textInput("Address or search", init, [this](const String& t) { if (t.length()) go(t); });
  }
 public:
  Browser(const String& u) : startUrl(u) {}
  void onEnter() override { if (loaded) return; loaded = true; if (startUrl.length()) go(startUrl); else { hist.push_back("about:home"); showHome(); } }
  bool onBack() override { if (hist.size() > 1) { hist.pop_back(); String u = hist.back(); go(u, false); return true; } return false; }
  void draw() override {
    int top0 = ui::BODY_Y - (int)sc.pos;
    gfx::clip(ui::BODY_Y, ui::CY + ui::CH - 1);
    for (auto& ln : pg.lines) {
      int y = top0 + ln.y; if (y + ln.h < ui::BODY_Y || y > ui::CY + ui::CH) continue;
      if (ln.hr) { gfx::fill(LX, y + 5, LW, 1, col::SEP); continue; }
      for (auto& s : ln.segs) {
        bool lk = s.link >= 0; uint16_t c = colorFor(s.st, lk);
        gfx::text(s.x, y + ln.h / 2, s.t, (FontId)s.font, c, 0);
        if (lk) gfx::fill(s.x, y + ln.h / 2 + 9, s.w, 1, gfx::mix(c, col::BG, 0.5f));
        if (pressedLink >= 0 && s.link == pressedLink) gfx::squircle(s.x - 2, y + ln.h / 2 - 11, s.w + 4, 22, 5, col::ACCENT, 50);
      }
    }
    if (pg.lines.empty()) gfx::text(SCR_W / 2, ui::BODY_Y + 80, err.length() ? err : "No content", F_SMALL, col::TEXT2, 1);
    gfx::unclip();
    ui::appBar(pg.url == "about:home" ? String("Browser") : gfx::fit(pg.title.length() ? pg.title : host(pg.url), 130, F_MED), IC_SEARCH, true, sc.pos > 2);
  }
  int linkAt(int x, int y) {
    int yy = y - ui::BODY_Y + (int)sc.pos;
    for (auto& ln : pg.lines) if (yy >= ln.y - 2 && yy < ln.y + ln.h + 2) for (auto& s : ln.segs) if (s.link >= 0 && x >= s.x - 4 && x < s.x + s.w + 4) return s.link;
    return -1;
  }
  void onTouch(const TouchEvt& e) override {
    if (e.ph == TouchEvt::DOWN) {
      if (ui::inActionBtn(e.x, e.y)) { pressedLink = -2; return; }
      if (e.y >= ui::CY && e.y < ui::BODY_Y) { pressedLink = -3; return; }
      sc.down(e.y); downX = e.x; downY = e.y; pressedLink = e.y >= ui::BODY_Y ? linkAt(e.x, e.y) : -1;
    } else if (e.ph == TouchEvt::MOVE) {
      if (pressedLink < -1) return;
      if (e.moved) { pressedLink = -1; sc.move(e.y); }
    } else if (e.ph == TouchEvt::UP) {
      sc.up(); int p = pressedLink; pressedLink = -1;
      if (p == -2) { if (ui::inActionBtn(e.x, e.y)) openEntry(); return; }
      if (p == -3) { if (e.isTap() && e.x > 50 && e.x < 190) openEntry(); return; }
      if (e.isTap() && p >= 0 && p < (int)pg.links.size()) go(pg.links[p]);
    }
  }
  void onTick(uint32_t) override { if (sc.update()) ui::invalidate(); }
};
ui::Screen* makeBrowser(const String& url) { return new Browser(url); }
}  // namespace apps
