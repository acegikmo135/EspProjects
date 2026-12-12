#include "storage.h"
#include "gfx.h"
#include "config.h"
#include "part_finder.h"
#include <time.h>

namespace storage {
std::function<void()> onMount;

// ---- block device that is clamped to ONE partition: nothing outside it can ever be read or written
class PartDev : public FsBlockDeviceInterface {
 public:
  FsBlockDeviceInterface* d = nullptr; uint32_t off = 0, cnt = 0;
  bool isBusy() override { return d->isBusy(); }
  bool readSector(uint32_t s, uint8_t* dst) override { return s < cnt && d->readSector(off + s, dst); }
  bool readSectors(uint32_t s, uint8_t* dst, size_t n) override { return (uint64_t)s + n <= cnt && d->readSectors(off + s, dst, n); }
  uint32_t sectorCount() override { return cnt; }
  bool syncDevice() override { return d->syncDevice(); }
  bool writeSector(uint32_t s, const uint8_t* src) override { return s < cnt && d->writeSector(off + s, src); }
  bool writeSectors(uint32_t s, const uint8_t* src, size_t n) override { return (uint64_t)s + n <= cnt && d->writeSectors(off + s, src, n); }
};

// SPI driver for SdFat on its OWN SPI bus (FSPI, separate pins from the display/touch bus on HSPI), so SD traffic can never
// disturb the display or touch. end() does nothing so error paths cannot tear the bus down.
static SPIClass sdSpi(FSPI);
class SharedBusDriver : public SdSpiBaseClass {
 public:
  SPIClass* spi = nullptr; bool up = false; SPISettings st{250000, MSBFIRST, SPI_MODE0};
  void activate() override { spi->beginTransaction(st); }
  void begin(SdSpiConfig) override { if (!up) { spi->begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, -1); up = true; } }
  void deactivate() override { spi->endTransaction(); }
  void end() override {}
  uint8_t receive() override { return spi->transfer(0xFF); }
  uint8_t receive(uint8_t* buf, size_t n) override { spi->transferBytes(nullptr, buf, n); return 0; }
  void send(uint8_t d) override { spi->transfer(d); }
  void send(const uint8_t* buf, size_t n) override { spi->transferBytes(buf, nullptr, n); }
  void setSckSpeed(uint32_t m) override { st = SPISettings(m, MSBFIRST, SPI_MODE0); }
};
static SharedBusDriver busDrv;

struct CardReader : SectorReader {
  SdSpiCard* c; bool read(uint32_t lba, uint8_t* b) override { return c->readSector(lba, b); }
};

static SdSpiCard card;
static PartDev   pdev;
static FsVolume  vol;
static State     st = S_NO_CARD;
static uint32_t  cardSectors = 0, partSectors = 0;
static char      howBuf[24] = "";
static int64_t   freeCache = -1;

static void dateTimeCb(uint16_t* date, uint16_t* tm, uint8_t* ms10) {
  time_t t = time(nullptr); struct tm lt; localtime_r(&t, &lt);
  if (lt.tm_year < 120) { *date = FS_DATE(2025, 1, 1); *tm = FS_TIME(0, 0, 0); } else {
    *date = FS_DATE(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday); *tm = FS_TIME(lt.tm_hour, lt.tm_min, lt.tm_sec);
  }
  *ms10 = 0;
}

bool begin() {
  end();
  FsDateTime::setCallback(dateTimeCb);
  busDrv.spi = &sdSpi;                                 // dedicated bus on GPIO10-13, independent of the display bus
  pinMode(PIN_SD_CS, OUTPUT); digitalWrite(PIN_SD_CS, HIGH);
  bool ok = card.begin(SdSpiConfig(PIN_SD_CS, SHARED_SPI, SD_SCK_MHZ(SD_SPI_MHZ), &busDrv));   // init always runs at 250 kHz first
  if (!ok) { st = S_NO_CARD; return false; }
  cardSectors = card.sectorCount();
  CardReader rd; rd.c = &card;
  uint32_t start = 0, cnt = 0;
  if (!pf::find(rd, SD_PART_LABEL, cardSectors, start, cnt, howBuf)) { st = S_NO_PART; card.end(); return false; }
  pdev.d = &card; pdev.off = start; pdev.cnt = cnt; partSectors = cnt;
  if (!vol.begin(&pdev, true, 0, 0)) { st = S_MOUNT_FAIL; card.end(); return false; }
  freeCache = -1; st = S_READY;
  if (onMount) onMount();
  return true;
}
void end() { if (st == S_READY) { vol.end(); } if (st != S_NO_CARD) card.end(); st = S_NO_CARD; }
bool ready() { return st == S_READY; }
State state() { return st; }
String stateText() {
  switch (st) {
    case S_READY: return String("Mounted ") + SD_PART_LABEL;
    case S_NO_PART: return String("No partition named ") + SD_PART_LABEL;
    case S_MOUNT_FAIL: return String(SD_PART_LABEL) + " is not FAT32/exFAT";
    default: return "No SD card";
  }
}
uint32_t cardMB() { return (uint32_t)((uint64_t)cardSectors * 512 / (1024 * 1024)); }
uint32_t partMB() { return (uint32_t)((uint64_t)partSectors * 512 / (1024 * 1024)); }
String fsType() { if (!ready()) return "-"; switch (vol.fatType()) { case FAT_TYPE_EXFAT: return "exFAT"; case 32: return "FAT32"; case 16: return "FAT16"; default: return "FAT"; } }
String how() { return howBuf; }
void invalidateFree() { freeCache = -1; }
uint64_t totalBytes() { return ready() ? (uint64_t)vol.clusterCount() * vol.bytesPerCluster() : 0; }
uint64_t freeBytes() {
  if (!ready()) return 0;
  if (freeCache < 0) { int32_t f = vol.freeClusterCount(); freeCache = f < 0 ? 0 : (int64_t)f * vol.bytesPerCluster(); }
  return (uint64_t)freeCache;
}

String baseName(const String& p) { int i = p.lastIndexOf('/'); return i < 0 ? p : p.substring(i + 1); }
String parentOf(const String& p) { int i = p.lastIndexOf('/'); return i <= 0 ? String("/") : p.substring(0, i); }
String join(const String& a, const String& b) { return a.endsWith("/") ? a + b : a + "/" + b; }
String humanSize(uint64_t b) {
  char t[24];
  if (b < 1024) snprintf(t, sizeof t, "%u B", (unsigned)b);
  else if (b < 1024 * 1024) snprintf(t, sizeof t, "%.1f KB", b / 1024.0);
  else if (b < 1024ull * 1024 * 1024) snprintf(t, sizeof t, "%.1f MB", b / 1048576.0);
  else snprintf(t, sizeof t, "%.2f GB", b / 1073741824.0);
  return t;
}

bool exists(const String& p) { return ready() && vol.exists(p.c_str()); }
bool isDir(const String& p) { if (!ready()) return false; FsFile f = vol.open(p.c_str(), O_RDONLY); bool d = f && f.isDir(); f.close(); return d; }
bool mkdirs(const String& p) { return ready() && (vol.exists(p.c_str()) || vol.mkdir(p.c_str(), true)); }
bool remove(const String& p) { invalidateFree(); return ready() && vol.remove(p.c_str()); }
bool rename(const String& a, const String& b) { return ready() && vol.rename(a.c_str(), b.c_str()); }
FsFile open(const String& p, oflag_t fl) { return ready() ? vol.open(p.c_str(), fl) : FsFile(); }

bool listDir(const String& path, std::vector<DirEntry>& out) {
  out.clear();
  if (!ready()) return false;
  FsFile d = vol.open(path.c_str(), O_RDONLY);
  if (!d || !d.isDir()) return false;
  FsFile f; char nm[128];
  while (f.openNext(&d, O_RDONLY)) {
    if (!f.isHidden()) {
      f.getName(nm, sizeof nm);
      if (nm[0] && nm[0] != '.') out.push_back({String(nm), f.isDir(), (uint32_t)f.fileSize()});
    }
    f.close();
  }
  d.close();
  return true;
}

bool removeRecursive(const String& path) {
  if (!ready() || path == "/" || path.length() == 0) return false;
  if (!isDir(path)) return remove(path);
  std::vector<DirEntry> es; listDir(path, es);
  for (auto& e : es) { String p = join(path, e.name); if (!(e.isDir ? removeRecursive(p) : remove(p))) return false; }
  invalidateFree();
  return vol.rmdir(path.c_str());
}

uint32_t fileSize(const String& p) { FsFile f = open(p); uint32_t s = f ? (uint32_t)f.fileSize() : 0; f.close(); return s; }

bool readFile(const String& p, String& out, size_t maxBytes) {
  FsFile f = open(p); if (!f || f.isDir()) return false;
  size_t n = f.fileSize(); if (n > maxBytes) n = maxBytes;
  out = ""; out.reserve(n);
  uint8_t buf[512]; size_t left = n;
  while (left) { int r = f.read(buf, min(left, sizeof buf)); if (r <= 0) break; out.concat((const char*)buf, r); left -= r; }
  f.close(); return true;
}
bool writeFile(const String& p, const uint8_t* d, size_t n) {
  if (!ready()) return false;
  FsFile f = vol.open(p.c_str(), O_WRONLY | O_CREAT | O_TRUNC); if (!f) return false;
  size_t w = f.write(d, n); f.close(); invalidateFree(); return w == n;
}
bool writeFile(const String& p, const String& s) { return writeFile(p, (const uint8_t*)s.c_str(), s.length()); }
bool appendFile(const String& p, const String& s) {
  if (!ready()) return false;
  FsFile f = vol.open(p.c_str(), O_WRONLY | O_CREAT | O_APPEND); if (!f) return false;
  size_t w = f.write((const uint8_t*)s.c_str(), s.length()); f.close(); return w == s.length();
}
}  // namespace storage
