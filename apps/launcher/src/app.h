// Launcher UI: app list, updater (Wi-Fi, password, catalog by category, app card, download one / a category / everything with a
// summary), launcher self-update, settings, messages. Generic over gx::Gfx, so the same code runs
// on the device, in the host tests and in the screenshot tool. All I/O (SD, Wi-Fi, HTTP, flash) is done by main.cpp:
// the app only sets `act`, main performs it and reports back through the on*() methods.
#pragma once
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include <algorithm>
#include "text.h"
#include "catalog.h"
#include "install.h"
#include "sign.h"
#include "settings_core.h"
#include "selfupdate.h"
#include "launcher_version.h"

namespace lc {
using namespace gx;

struct Input {
  bool ok = false;      // Enter
  bool btn = false;     // BtnA (G0), short press
  bool back = false;    // the "`" / Esc key
  bool up = false, down = false, del = false, tab = false;
  std::string text;     // printable characters typed in this poll (shifted as typed)
};

struct Installed {
  AppInfo info;                 // from the manifest; id is also set for apps without a manifest
  bool hasManifest = false, hasBin = false, hasSig = false;
  uint32_t binSize = 0;
};

struct Net { std::string ssid; int rssi = 0; bool secure = true; };

enum Act : uint8_t { A_NONE, A_LAUNCH, A_SCAN, A_CONNECT, A_FETCH, A_DOWNLOAD, A_LEAVE_UPDATER, A_LAUNCHER_UPDATE };

struct App {
  // CATS = catalog categories, CATALOG = the apps of one category, CARD = one app, CONFIRM = before a queue, SUMMARY = after it
  // LCONFIRM = before the launcher self-update
  enum Screen : uint8_t { LIST, MSG, BUSY, WIFI, PASS, CATALOG, SETTINGS, CATS, CARD, CONFIRM, SUMMARY, LCONFIRM };
  Screen scr = LIST, msgNext = LIST;
  int lang = 1;                     // 0 RU, 1 EN (saved by main in NVS namespace "launcher")
  bool langDirty = false;
  bool sdOk = true;

  // installed apps (from the card)
  std::vector<Installed> apps;
  int sel = 0, top = 0;

  // pending I/O request for main.cpp
  Act act = A_NONE; int actArg = 0;

  // message / busy screens
  bool msgError = true; std::string msgTitle, msgText;
  std::string busyTitle, busyText; int prog = -1;   // 0..100, -1 = no bar

  // updater
  std::vector<Net> nets; int netSel = 0;
  std::string ssid, pass, savedSsid, savedPass; bool showPass = false, saveCreds = false;
  std::vector<AppInfo> cat; std::vector<UpdateState> catState; int catSel = 0, catTop = 0, catSkipped = 0;
  std::vector<int> queue;
  std::string status;               // one line under the catalog
  // categories
  std::vector<Category> catDecl, cats;   // declared by the catalog / the non-empty ones in display order
  std::vector<int> view;                 // catalog indices of the open category; catSel/catTop index into it
  int curCat = 0, cSel = 0, cTop = 0;
  int64_t sdFree = -1;                   // free bytes on the card, -1 = unknown (main.cpp fills it in the updater)
  InstallPlan plan; std::string planTitle; bool planAll = false; Screen planBack = CATS;
  Batch batch; int dlIdx = -1; Screen afterDl = CATALOG;
  // launcher self-update: the catalog's "launcher" entry; offered as row -1 of the categories and in Settings
  std::string runVersion = LAUNCHER_VERSION;
  LauncherInfo lnew; bool lOffer = false, wantLauncher = false; Screen lBack = CATS;

  // settings (key "s"): shared by every app through NVS; main.cpp loads them, writes them when *Dirty is set
  enum SetRow : uint8_t { S_VOL, S_MIC, S_WIFI, S_LANG, S_LAUNCHER, S_N };
  int setSel = 0;
  int volLevel = 8, micLevel = settings::MIC_DEF;   // 0..10 each (vol: lib/shared_volume, mic: lib/shared_settings)
  bool volDirty = false, micDirty = false;
  bool wifiForSettings = false;     // the Wi-Fi screens were opened from Settings (join and save only, no catalog)

  const char* T(const char* ru, const char* en) const { return lang == 0 ? ru : en; }

  // ---- lookups ----
  const Installed* find(const std::string& id) const { for (auto& a : apps) if (a.info.id == id) return &a; return nullptr; }
  int updatesCount() const { int n = 0; for (auto s : catState) if (s != U_CURRENT) n++; return n; }
  void recomputeStates() {
    catState.clear();
    for (auto& c : cat) { const Installed* i = find(c.id); catState.push_back(updateState(c, i && i->hasManifest ? &i->info : nullptr)); }
  }
  void setApps(std::vector<Installed> v) {
    std::sort(v.begin(), v.end(), [&](const Installed& a, const Installed& b) { return a.info.name(lang) < b.info.name(lang); });
    apps = v; if (sel >= (int)apps.size()) sel = apps.empty() ? 0 : (int)apps.size() - 1;
    recomputeStates();
  }

  // ---- screens ----
  void showMsg(bool error, const std::string& title, const std::string& text, Screen next) {
    msgError = error; msgTitle = title; msgText = text; msgNext = next; scr = MSG;
  }
  void busy(const std::string& title, const std::string& text, int p = -1) { quietBusy = false; busyTitle = title; busyText = text; prog = p; scr = BUSY; }
  void progress(int p, const std::string& text) { prog = p; busyText = text; }

  void openUpdater() {
    wifiForSettings = false; status.clear(); queue.clear(); lOffer = false; wantLauncher = false;
    if (!savedSsid.empty()) { ssid = savedSsid; pass = savedPass; busy(T("Обновление", "Updates"), T("Подключение: ", "Connecting: ") + ssid); act = A_CONNECT; }
    else startScan();
  }
  void startScan() { busy(T("Wi-Fi", "Wi-Fi"), T("Поиск сетей...", "Scanning...")); act = A_SCAN; }
  void leaveUpdater() { act = A_LEAVE_UPDATER; scr = wifiForSettings ? SETTINGS : LIST; }
  void openSettings() { scr = SETTINGS; wifiForSettings = false; }
  void forgetWifi() { savedSsid.clear(); savedPass.clear(); saveCreds = true; }

  // ---- results reported by main.cpp ----
  void onScan(const std::vector<Net>& v) { nets = v; netSel = 0; scr = WIFI; }
  void onConnect(bool ok, const std::string& err) {
    if (ok && wifiForSettings) {
      saveCreds = true; savedSsid = ssid; savedPass = pass; act = A_LEAVE_UPDATER;
      showMsg(false, "Wi-Fi", std::string(T("Сеть сохранена: ", "Network saved: ")) + ssid + T(". Приложения подключаются к ней сами.", ". Apps join it on their own."), SETTINGS);
    }
    else if (ok) { saveCreds = true; savedSsid = ssid; savedPass = pass; busy(T("Обновление", "Updates"), T("Загрузка каталога...", "Loading catalog...")); act = A_FETCH; }
    else {
      savedSsid.clear(); savedPass.clear();   // wrong stored password: ask again next time
      showMsg(true, T("Нет связи", "No connection"), err.empty() ? T("Не удалось подключиться к сети. Проверьте пароль.", "Could not join the network. Check the password.") : err, WIFI);
      if (nets.empty()) msgNext = wifiForSettings ? SETTINGS : LIST;
    }
  }
  void onCatalog(bool ok, const std::string& text, const std::string& err) {
    if (!ok) { showMsg(true, T("Каталог", "Catalog"), err.empty() ? T("Не удалось загрузить каталог.", "Could not load the catalog.") : err, LIST); act = A_LEAVE_UPDATER; return; }
    json::Val root;
    if (!json::parse(text, root) || !parseCatalog(root, cat, &catSkipped, &catDecl)) {
      cat.clear(); catState.clear(); cats.clear(); view.clear();
      showMsg(true, T("Каталог", "Catalog"), T("Каталог повреждён или неизвестной версии.", "The catalog is broken or of an unknown version."), LIST);
      act = A_LEAVE_UPDATER; return;
    }
    recomputeStates(); cats = groupCategories(cat, catDecl); cSel = 0; cTop = 0; catSel = 0; catTop = 0; view.clear(); scr = CATS;
    status.clear();   // the header counts what is to install; the free line shows the c / a legend
    lOffer = parseLauncher(root, lnew) && shouldOfferLauncher(&lnew, runVersion);
    if (lOffer) { cSel = -1; cTop = -1; }   // the launcher row on top, selected
    if (wantLauncher) {                     // opened from Settings: straight to the launcher
      wantLauncher = false;
      if (lOffer) { lBack = CATS; scr = LCONFIRM; }
      else showMsg(false, T("Лаунчер", "Launcher"), std::string(T("Установлена последняя версия ", "This is the latest version, ")) + runVersion + ".", CATS);
    }
  }
  // ---- launcher self-update ----
  bool bootOffer = false;   // the offer came from the power-on check: "later" also drops the Wi-Fi it left up
  void onBootOffer(const LauncherInfo& li) { quietBusy = false; lnew = li; lOffer = true; lBack = LIST; bootOffer = true; scr = LCONFIRM; }
  void askLauncher(Screen back) { if (lOffer) { lBack = back; scr = LCONFIRM; } }
  void startLauncherUpdate() {
    busy(std::string(T("Лаунчер ", "Launcher ")) + lnew.version, T("Подготовка памяти...", "Preparing flash..."), 0); act = A_LAUNCHER_UPDATE;
  }
  const char* updErrText(UpdErr e) const {
    switch (e) {
      case UE_NET:   return T("Загрузка прервалась.", "The download was interrupted.");
      case UE_SIZE:  return T("Запись в каталоге повреждена.", "The catalog entry is broken.");
      case UE_SHA:   return T("Контрольная сумма SHA-256 не совпала.", "SHA-256 mismatch.");
      case UE_SIG:   return T("Подпись не подходит: файл изменён или подписан чужим ключом.", "Signature is wrong: the file was changed or signed with another key.");
      case UE_FLASH: return T("Ошибка записи во флеш.", "Flash write error.");
      case UE_IMAGE: return T("Это не образ прошивки ESP32.", "Not a valid ESP32 image.");
      default:       return "";
    }
  }
  // main.cpp reports a failed download / check (on success it restarts into the copier and never returns)
  void onLauncherUpdate(UpdErr e) {
    showMsg(true, T("Лаунчер не обновлён", "Launcher not updated"), std::string(updErrText(e)) + T(" Работает прежняя версия ", " Still running ") + runVersion + ".", lBack);
  }
  // the copier (new image started from ota_0) rewrites factory: one screen for the whole step
  void copierScreen(const std::string& ver, int pct, int what) {
    const char* w = what == PW_ERASE ? T("Стираю старый лаунчер...", "Erasing the old launcher...") :
                    what == PW_WRITE ? T("Записываю новый лаунчер...", "Writing the new launcher...") :
                    what == PW_VERIFY ? T("Сверяю записанное...", "Verifying what was written...") : T("Проверяю образ и подпись...", "Checking image and signature...");
    busy(std::string(T("Обновление лаунчера ", "Updating launcher ")) + ver, w, pct); copier = true; copierVer = ver;
  }
  bool quietBusy = false;   // drawBusy: no "do not switch off" hint (the quiet power-on check)
  bool copier = false; std::string copierVer;   // drawBusy: the copier's own hint
  // shown once after a boot (main.cpp: onBoot() note)
  void bootNote(int note, const std::string& ver) {
    if (note == N_UPDATED) showMsg(false, T("Лаунчер", "Launcher"), std::string(T("Лаунчер обновлён до версии ", "The launcher was updated to ")) + ver +
                                   T(". Приложения и настройки на месте.", ". Apps and settings are kept."), LIST);
    else if (note == N_FAILED) showMsg(true, T("Лаунчер", "Launcher"), std::string(T("Обновление до ", "The update to ")) + ver +
                                   T(" не удалось. Работает прежняя версия ", " failed. Still running ") + runVersion + ".", LIST);
  }
  // main.cpp has downloaded cat[dlIdx] (and rescanned the card). In a queue one failure does not stop the rest.
  void onDownload(bool ok, const std::string& err) {
    recomputeStates();
    if (batch.active) {
      batch.result(ok, dlIdx >= 0 && dlIdx < (int)cat.size() ? cat[dlIdx].name(lang) : std::string("?"), err);
      if (nextDownload()) return;
      batch.active = false; queue.clear(); scr = SUMMARY; return;
    }
    queue.clear();
    if (!ok) { showMsg(true, T("Не установлено", "Not installed"), err, afterDl); return; }
    scr = afterDl; status = T("Готово, подпись проверена", "Done, signature verified");
  }
  void startDownload(int idx) {
    const AppInfo& c = cat[idx];
    busy(batch.active ? T("Установка", "Installing") : T("Загрузка", "Download"), c.name(lang), 0); act = A_DOWNLOAD; actArg = idx; dlIdx = idx;
  }
  // next app of the queue; one that became current meanwhile is counted as skipped. False when the queue is done or stopped.
  bool nextDownload() {
    while (!queue.empty() && !batch.cancel) {
      int i = queue.front(); queue.erase(queue.begin());
      if (i < 0 || i >= (int)cat.size()) continue;
      if (batch.active && catState[i] == U_CURRENT) { batch.total--; batch.skipped++; continue; }
      startDownload(i); return true;
    }
    return false;
  }

  // ---- categories and install queues ----
  void openCategory(int k) {
    if (k < 0 || k >= (int)cats.size()) return;
    curCat = k; view = appsInCategory(cat, cats[k].id, lang); catSel = 0; catTop = 0; scr = CATALOG; status.clear();
  }
  std::vector<int> scopeOf(int k) const { return k < 0 ? allIdx() : appsInCategory(cat, cats[k].id, lang); }
  // everything, in the order it is shown: category by category, by name inside each
  std::vector<int> allIdx() const {
    std::vector<int> v;
    for (auto& c : cats) for (int i : appsInCategory(cat, c.id, lang)) v.push_back(i);
    return v;
  }
  void counts(const std::vector<int>& idx, int& nNew, int& nUpd, int& nCur) const {
    nNew = nUpd = nCur = 0;
    for (int i : idx) { if (catState[i] == U_NEW) nNew++; else if (catState[i] == U_UPDATE) nUpd++; else nCur++; }
  }
  std::vector<uint32_t> oldSizes() const {
    std::vector<uint32_t> v;
    for (auto& c : cat) { const Installed* i = find(c.id); v.push_back(i && i->hasBin ? i->binSize : 0); }
    return v;
  }
  bool enoughSpace() const { return sdFree < 0 || plan.need <= (uint64_t)sdFree; }
  // k = category index, -1 = the whole catalog: shows the confirmation (with the space check) or says there is nothing to do
  void askInstall(int k) {
    if (cat.empty()) return;
    if (!sdOk) { showMsg(true, T("Нет SD-карты", "No SD card"), T("Вставьте карту и перезагрузите устройство.", "Insert a card and restart the device."), scr); return; }
    plan = planInstall(cat, catState, scopeOf(k), oldSizes());
    if (plan.todo.empty()) { status = k < 0 ? T("Всё уже установлено", "Everything is installed") : T("Вся категория уже стоит", "The whole category is installed"); return; }
    planTitle = k < 0 ? std::string(T("Всё", "Everything")) : cats[k].name(lang);
    planAll = k < 0; planBack = scr; scr = CONFIRM;
  }
  void startBatch() {
    batch.begin(planTitle, (int)plan.todo.size(), plan.skipped);
    queue = plan.todo;
    if (!nextDownload()) { batch.active = false; scr = SUMMARY; }
  }

  // ---- input ----
  void update(const Input& in) {
    switch (scr) {
      case LIST: updList(in); break;
      case MSG: if (in.ok || in.btn || in.back) scr = msgNext; break;
      case BUSY: if ((in.back || in.btn) && batch.active) batch.cancel = true; break;   // main.cpp also polls Esc during a download
      case WIFI: updWifi(in); break;
      case PASS: updPass(in); break;
      case CATALOG: updCatalog(in); break;
      case SETTINGS: updSettings(in); break;
      case CATS: updCats(in); break;
      case CARD: updCard(in); break;
      case CONFIRM: updConfirm(in); break;
      case SUMMARY: if (in.ok || in.btn || in.back) { scr = planBack; summaryStatus(); } break;
      case LCONFIRM: if (in.back || in.btn) { scr = lBack; if (bootOffer) { bootOffer = false; act = A_LEAVE_UPDATER; } } else if (in.ok) startLauncherUpdate(); break;
    }
  }
  void move(int& s, int& tp, int n, int rows, int d) {
    if (n == 0) return;
    s = (s + d + n) % n;
    if (s < tp) tp = s;
    if (s >= tp + rows) tp = s - rows + 1;
    if (tp < 0) tp = 0;
  }
  static const int kRows = 5;
  void updList(const Input& in) {
    if (in.up) move(sel, top, (int)apps.size(), kRows, -1);
    if (in.down) move(sel, top, (int)apps.size(), kRows, 1);
    if ((in.ok || in.btn) && !apps.empty()) { act = A_LAUNCH; actArg = sel; }
    for (char c : in.text) {
      if (c == ';') move(sel, top, (int)apps.size(), kRows, -1);
      else if (c == '.') move(sel, top, (int)apps.size(), kRows, 1);
      else if (c == 'u' || c == 'U') openUpdater();
      else if (c == 's' || c == 'S') openSettings();
      else if (c == 'l' || c == 'L') { lang ^= 1; langDirty = true; }
    }
  }
  void updWifi(const Input& in) {
    if (in.back || in.btn) { leaveUpdater(); return; }
    if (in.up) move(netSel, netSel, (int)nets.size(), 99, -1);
    if (in.down) move(netSel, netSel, (int)nets.size(), 99, 1);
    for (char c : in.text) {
      if (c == ';') move(netSel, netSel, (int)nets.size(), 99, -1);
      else if (c == '.') move(netSel, netSel, (int)nets.size(), 99, 1);
      else if (c == 'r' || c == 'R') startScan();
    }
    if (in.ok && !nets.empty()) {
      ssid = nets[netSel].ssid; pass.clear();
      if (nets[netSel].secure) { scr = PASS; showPass = false; }
      else { busy(T("Wi-Fi", "Wi-Fi"), T("Подключение: ", "Connecting: ") + ssid); act = A_CONNECT; }
    }
  }
  void updPass(const Input& in) {
    if (in.btn) { scr = WIFI; return; }
    if (in.tab) showPass = !showPass;
    if (in.del && !pass.empty()) pass.pop_back();
    for (char c : in.text) if (pass.size() < 63 && c >= 32 && c < 127) pass += c;
    if (in.ok) { busy(T("Wi-Fi", "Wi-Fi"), T("Подключение: ", "Connecting: ") + ssid); act = A_CONNECT; }
  }
  // categories: ; . move, Enter open, c install the selected category, a install everything, w forget the network, ` leave
  // with a launcher update the list starts at row -1 (the launcher); cSel/cTop then run from -1
  void moveCats(int d) {
    int lo = lOffer ? -1 : 0, n = (int)cats.size() - lo;
    if (n <= 0) return;
    int s = cSel - lo, tp = cTop - lo;
    move(s, tp, n, kRows, d);
    cSel = s + lo; cTop = tp + lo;
  }
  void updCats(const Input& in) {
    if (in.back || in.btn) { leaveUpdater(); return; }
    int n = (int)cats.size();
    if (in.up) moveCats(-1);
    if (in.down) moveCats(1);
    if (in.ok && cSel < 0) { askLauncher(CATS); return; }
    if (in.ok && n) { openCategory(cSel); return; }
    for (char c : in.text) {
      if (c == ';') moveCats(-1);
      else if (c == '.') moveCats(1);
      else if ((c == 'c' || c == 'C') && n && cSel >= 0) { askInstall(cSel); return; }
      else if (c == 'a' || c == 'A') { askInstall(-1); return; }
      else if (c == 'w' || c == 'W') { savedSsid.clear(); savedPass.clear(); saveCreds = true; startScan(); return; }
    }
  }
  // apps of a category: ; . move, , / previous / next category, Enter card, c install this category, a everything, ` categories
  void updCatalog(const Input& in) {
    if (in.back || in.btn) { scr = CATS; cSel = curCat; if (cSel < cTop) cTop = cSel; if (cSel >= cTop + kRows) cTop = cSel - kRows + 1; status.clear(); return; }
    int n = (int)view.size();
    if (in.up) move(catSel, catTop, n, kRows, -1);
    if (in.down) move(catSel, catTop, n, kRows, 1);
    if (in.ok && n) { scr = CARD; return; }
    for (char c : in.text) {
      if (c == ';') move(catSel, catTop, n, kRows, -1);
      else if (c == '.') move(catSel, catTop, n, kRows, 1);
      else if (c == ',' && !cats.empty()) { openCategory((curCat + (int)cats.size() - 1) % (int)cats.size()); return; }
      else if (c == '/' && !cats.empty()) { openCategory((curCat + 1) % (int)cats.size()); return; }
      else if (c == 'c' || c == 'C') { askInstall(curCat); return; }
      else if (c == 'a' || c == 'A') { askInstall(-1); return; }
    }
  }
  // one app: Enter install / update, ; . previous / next app of the category, ` back to the list
  void updCard(const Input& in) {
    if (in.back || in.btn) { scr = CATALOG; return; }
    int n = (int)view.size();
    if (!n) { scr = CATALOG; return; }
    for (char c : in.text) {
      if (c == ';') move(catSel, catTop, n, kRows, -1);
      else if (c == '.') move(catSel, catTop, n, kRows, 1);
    }
    if (in.up) move(catSel, catTop, n, kRows, -1);
    if (in.down) move(catSel, catTop, n, kRows, 1);
    if (in.ok) tryInstall(view[catSel]);
  }
  void updConfirm(const Input& in) {
    if (in.back || in.btn) { scr = planBack; return; }
    if (in.ok && enoughSpace()) startBatch();
  }
  void summaryStatus() {
    status = std::string(T("Поставлено ", "Installed ")) + std::to_string(batch.ok) + T(", ошибок ", ", errors ") + std::to_string(batch.failed);
  }
  void updSettings(const Input& in) {
    if (in.back || in.btn) { scr = LIST; return; }
    int d = 0;
    if (in.up) move(setSel, setSel, S_N, 99, -1);
    if (in.down) move(setSel, setSel, S_N, 99, 1);
    for (char c : in.text) {
      if (c == ';') move(setSel, setSel, S_N, 99, -1);
      else if (c == '.') move(setSel, setSel, S_N, 99, 1);
      else if (c == ',' || c == '-') d = -1;
      else if (c == '/' || c == '=') d = 1;
      else if ((c == 'f' || c == 'F') && setSel == S_WIFI) forgetWifi();
    }
    if (in.del && setSel == S_WIFI) forgetWifi();
    if (in.ok && setSel == S_WIFI) { wifiForSettings = true; startScan(); return; }
    if (in.ok && setSel == S_LAUNCHER) { openUpdater(); wantLauncher = true; return; }
    if (in.ok && setSel == S_LANG) d = 1;
    if (!d) return;
    switch (setSel) {
      case S_VOL: { int n = volLevel + d; if (n >= 0 && n <= 10) { volLevel = n; volDirty = true; } break; }
      case S_MIC: { int n = micLevel + d; if (n >= 0 && n <= settings::MIC_MAXL) { micLevel = n; micDirty = true; } break; }
      case S_LANG: lang ^= 1; langDirty = true; break;
      default: break;
    }
  }
  void tryInstall(int i) {
    if (catState[i] == U_CURRENT) { status = T("Уже последняя версия", "Already the latest version"); return; }
    if (!sdOk) { showMsg(true, T("Нет SD-карты", "No SD card"), T("Вставьте карту и перезагрузите устройство.", "Insert a card and restart the device."), scr); return; }
    plan = planInstall(cat, catState, std::vector<int>{i}, oldSizes());
    if (!enoughSpace()) {
      showMsg(true, T("Мало места", "Card is full"), std::string(T("Нужно ", "Needs ")) + bytesStr(plan.need) + T(", свободно ", ", free ") + bytesStr((uint64_t)sdFree) +
              T(". Удалите лишнее из /apps на компьютере.", ". Delete something from /apps on a computer."), scr);
      return;
    }
    queue.clear(); batch = Batch(); afterDl = scr; startDownload(i);
  }

  // ---- drawing ----
  static std::string fit(const std::string& s, int maxCp) {
    const char* p = s.c_str(); int n = 0;
    while (n < maxCp && nextCp(p)) n++;
    if (!*p) return s;
    // cut at the code point boundary just before maxCp-1 and add ".."
    const char* q = s.c_str(); n = 0; const char* last = q;
    while (n < maxCp - 2 && nextCp(q)) { last = q; n++; }
    return std::string(s.c_str(), last) + "..";
  }
  static std::vector<std::string> wrap(const std::string& s, int width, int maxLines) {
    std::vector<std::string> out; std::string cur; int curN = 0;
    size_t i = 0;
    while (i <= s.size() && (int)out.size() < maxLines) {
      size_t j = s.find(' ', i); if (j == std::string::npos) j = s.size();
      std::string w = s.substr(i, j - i); int wn = cpCount(w.c_str());
      if (curN && curN + 1 + wn > width) { out.push_back(cur); cur.clear(); curN = 0; if ((int)out.size() >= maxLines) break; }
      while (wn > width) { std::string part = fit(w, width + 2); /* hard split */ out.push_back(part); w = ""; wn = 0; if ((int)out.size() >= maxLines) break; }
      if (!w.empty()) { if (curN) { cur += ' '; curN++; } cur += w; curN += wn; }
      i = j + 1;
    }
    if (!cur.empty() && (int)out.size() < maxLines) out.push_back(cur);
    return out;
  }
  static std::string sizeStr(uint32_t b) {
    char t[24];
    if (b >= 1024 * 1024) snprintf(t, sizeof t, "%.1f MB", b / 1048576.0); else snprintf(t, sizeof t, "%u KB", (unsigned)((b + 1023) / 1024));
    return t;
  }

  void plate(Gfx& g, const char* left, const std::string& right, uint16_t col = kFG) const {
    g.fillRect(0, 0, W, 14, col);
    dt(g, 4, 3, 1, kBG, col, left);
    rt(g, W - 4, 3, 1, kBG, col, right.c_str());
  }
  void hint(Gfx& g, const char* s) const { g.fillRect(0, 125, W, 10, kBG); ct(g, 120, 126, 1, kDIM, kBG, s); }
  void scrollbar(Gfx& g, int n, int tp, int y0, int h) const {
    if (n <= kRows) return;
    g.fillRect(W - 3, y0, 1, h, kDK);
    int bh = h * kRows / n; if (bh < 4) bh = 4;
    g.fillRect(W - 3, y0 + (h - bh) * tp / (n - kRows), 1, bh, kDIM);
  }

  void draw(Gfx& g) const {
    g.clear(kBG);
    switch (scr) {
      case LIST: drawList(g); break;
      case MSG: drawMsg(g); break;
      case BUSY: drawBusy(g); break;
      case WIFI: drawWifi(g); break;
      case PASS: drawPass(g); break;
      case CATALOG: drawCatalog(g); break;
      case SETTINGS: drawSettings(g); break;
      case CATS: drawCats(g); break;
      case CARD: drawCard(g); break;
      case CONFIRM: drawConfirm(g); break;
      case SUMMARY: drawSummary(g); break;
      case LCONFIRM: drawLConfirm(g); break;
    }
  }

  void drawList(Gfx& g) const {
    plate(g, "LAUNCHER", std::string(T("прилож. ", "apps ")) + std::to_string(apps.size()));
    std::string ver = std::string("v") + runVersion;   // yellow badge so a fresh self-update is visible at once
    g.fillRect(56, 2, (int)ver.size() * 6 + 6, 10, kYEL);
    dt(g, 59, 3, 1, kBG, kYEL, ver.c_str());
    if (!sdOk) {
      ct(g, 120, 44, 1, kRED, kBG, T("Нет SD-карты", "No SD card"));
      ct(g, 120, 60, 1, kFG, kBG, T("Вставьте карту с папкой /apps", "Insert a card with an /apps folder"));
      ct(g, 120, 72, 1, kDIM, kBG, T("и перезагрузите устройство", "and restart the device"));
      hint(g, T("s настройки  l язык", "s settings  l language")); return;
    }
    if (apps.empty()) {
      ct(g, 120, 40, 1, kFG, kBG, T("На карте нет приложений", "No apps on the card"));
      ct(g, 120, 56, 1, kDIM, kBG, T("Положите файлы в /apps", "Put files in /apps"));
      ct(g, 120, 68, 1, kDIM, kBG, T("или скачайте их из каталога:", "or get them from the catalog:"));
      ct(g, 120, 84, 1, kOR, kBG, T("нажмите u (нужен Wi-Fi)", "press u (needs Wi-Fi)"));
      hint(g, T("u обновление  s настройки", "u updates  s settings")); return;
    }
    for (int r = 0; r < kRows; r++) {
      int i = top + r; if (i >= (int)apps.size()) break;
      const Installed& a = apps[i];
      int y = 17 + r * 12; bool on = i == sel;
      if (on) g.fillRect(2, y - 1, W - 8, 12, kOR);
      uint16_t fg = on ? kBG : kFG, bg = on ? kOR : kBG;
      bool bad = !a.hasSig || !a.hasManifest || !a.hasBin;
      dt(g, 6, y + 1, 1, bad && !on ? kRED : fg, bg, bad ? "!" : " ");
      dt(g, 14, y + 1, 1, fg, bg, fit(a.info.name(lang), 26).c_str());
      if (a.hasManifest) rt(g, W - 10, y + 1, 1, on ? kBG : kDIM, bg, a.info.version.c_str());
    }
    scrollbar(g, (int)apps.size(), top, 16, kRows * 12);
    g.hline(4, 79, W - 8, kDK);
    const Installed& a = apps[sel];
    auto lines = wrap(a.info.desc(lang), 38, 3);
    if (lines.empty() && !a.hasManifest) lines.push_back(T("Нет манифеста (.json)", "No manifest (.json)"));
    for (size_t i = 0; i < lines.size(); i++) dt(g, 4, 83 + (int)i * 10, 1, kFG, kBG, lines[i].c_str());
    std::string st; uint16_t sc = kGRN;
    if (!a.hasBin) { st = T("нет файла .bin", "no .bin file"); sc = kRED; }
    else if (!a.hasSig) { st = T("без подписи: запуск отклонён", "unsigned: will be refused"); sc = kRED; }
    else if (!a.hasManifest) { st = T("нет манифеста: запуск отклонён", "no manifest: will be refused"); sc = kRED; }
    else st = std::string(T("подписано · ", "signed · ")) + sizeStr(a.binSize);
    dt(g, 4, 114, 1, sc, kBG, fit(st, 38).c_str());
    hint(g, T("; . выбор  Enter пуск  u обн  s настр", "; . move  Enter run  u update  s setup"));
  }

  void drawMsg(Gfx& g) const {
    plate(g, msgTitle.c_str(), msgError ? T("ошибка", "error") : T("готово", "done"), msgError ? kRED : kGRN);
    auto lines = wrap(msgText, 38, 8);
    for (size_t i = 0; i < lines.size(); i++) dt(g, 4, 22 + (int)i * 11, 1, kFG, kBG, lines[i].c_str());
    hint(g, T("Enter - назад", "Enter - back"));
  }

  void bar(Gfx& g, int x, int y, int w, int h, int p) const {
    g.drawRect(x, y, w, h, kFG);
    int f = (w - 4) * (p < 0 ? 0 : p > 100 ? 100 : p) / 100;
    g.fillRect(x + 2, y + 2, f, h - 4, kOR);
  }
  void drawBusy(Gfx& g) const {
    if (batch.active) { drawBatch(g); return; }
    plate(g, busyTitle.c_str(), prog >= 0 ? std::to_string(prog) + "%" : std::string("..."));
    auto lines = wrap(busyText, 36, 3);
    for (size_t i = 0; i < lines.size(); i++) ct(g, 120, 40 + (int)i * 12, 1, kFG, kBG, lines[i].c_str());
    if (prog >= 0) bar(g, 20, 84, 200, 14, prog);
    if (copier) hint(g, T("Выключение не страшно: начну заново", "Power loss is safe: it starts over"));
    else if (!quietBusy) hint(g, T("Не выключайте устройство", "Do not switch the device off"));
  }

  void drawWifi(Gfx& g) const {
    plate(g, T("Wi-Fi: сети", "Wi-Fi: networks"), std::to_string(nets.size()));
    if (nets.empty()) {
      ct(g, 120, 50, 1, kFG, kBG, T("Сети не найдены", "No networks found"));
      hint(g, T("r поиск  ` назад", "r rescan  ` back")); return;
    }
    int top = netSel >= 8 ? netSel - 7 : 0;
    for (int r = 0; r < 8; r++) {
      int i = top + r; if (i >= (int)nets.size()) break;
      int y = 17 + r * 13; bool on = i == netSel;
      if (on) g.fillRect(2, y - 1, W - 4, 12, kOR);
      uint16_t fg = on ? kBG : kFG, bg = on ? kOR : kBG;
      dt(g, 6, y + 1, 1, fg, bg, fit(nets[i].ssid.empty() ? "(hidden)" : nets[i].ssid, 26).c_str());
      int bars = nets[i].rssi > -55 ? 4 : nets[i].rssi > -67 ? 3 : nets[i].rssi > -78 ? 2 : 1;
      for (int b = 0; b < 4; b++) g.fillRect(W - 22 + b * 4, y + 9 - b * 2 - 1, 3, b * 2 + 2, b < bars ? (on ? kBG : kGRN) : (on ? kDIM : kDK));
      if (nets[i].secure) dt(g, W - 32, y + 1, 1, on ? kBG : kDIM, bg, "*");
    }
    hint(g, T("; . выбор  Enter ок  r поиск  ` назад", "; . move  Enter ok  r rescan  ` back"));
  }

  void drawPass(Gfx& g) const {
    plate(g, T("Пароль Wi-Fi", "Wi-Fi password"), "");
    dt(g, 6, 24, 1, kDIM, kBG, T("Сеть:", "Network:"));
    dt(g, 6, 36, 1, kFG, kBG, fit(ssid, 38).c_str());
    g.drawRect(4, 56, W - 8, 16, kFG);
    std::string shown = showPass ? pass : std::string(pass.size(), '*');
    if (shown.size() > 36) shown = shown.substr(shown.size() - 36);
    dt(g, 8, 61, 1, kYEL, kBG, (shown + "_").c_str());
    dt(g, 6, 80, 1, kDIM, kBG, std::to_string(pass.size()).c_str());
    hint(g, T("Enter ок  Del стер.  Tab вид  G0 отмена", "Enter ok  Del erase  Tab show  G0 cancel"));
  }

  void segs(Gfx& g, int x, int y, int n, int max, bool on) const {
    for (int i = 0; i < max; i++) g.fillRect(x + i * 7, y, 5, 8, i < n ? (on ? kBG : kOR) : (on ? rgb(170, 95, 0) : kDK));
  }
  void drawSettings(Gfx& g) const {
    plate(g, T("Настройки", "Settings"), T("для всех прилож.", "for all apps"));
    const char* names[S_N] = {T("Громкость", "Volume"), T("Микрофон", "Microphone"), "Wi-Fi", T("Язык", "Language"), T("Лаунчер", "Launcher")};
    for (int r = 0; r < S_N; r++) {
      int y = 18 + r * 13; bool on = r == setSel;
      if (on) g.fillRect(2, y - 2, W - 4, 12, kOR);
      uint16_t fg = on ? kBG : kFG, bg = on ? kOR : kBG;
      dt(g, 6, y + 1, 1, fg, bg, names[r]);
      char v[24];
      switch (r) {
        case S_VOL:
          segs(g, 88, y, volLevel, 10, on);
          snprintf(v, sizeof v, "%d", volLevel); rt(g, W - 8, y + 1, 1, fg, bg, v); break;
        case S_MIC: {
          segs(g, 88, y, micLevel, settings::MIC_MAXL, on);
          int pc = settings::micPercent(micLevel);
          snprintf(v, sizeof v, "x%d.%d", pc / 100, (pc % 100) / 10); rt(g, W - 8, y + 1, 1, fg, bg, v); break;
        }
        case S_WIFI:
          if (savedSsid.empty()) rt(g, W - 8, y + 1, 1, on ? kBG : kYEL, bg, T("не задан", "not set"));
          else rt(g, W - 8, y + 1, 1, fg, bg, fit(savedSsid, 22).c_str());
          break;
        case S_LANG: rt(g, W - 8, y + 1, 1, fg, bg, lang ? "English" : "Русский"); break;
        case S_LAUNCHER:
          if (lOffer) rt(g, W - 8, y + 1, 1, on ? kBG : kYEL, bg, (runVersion + " > " + lnew.version).c_str());
          else rt(g, W - 8, y + 1, 1, fg, bg, runVersion.c_str());
          break;
      }
    }
    g.hline(4, 83, W - 8, kDK);
    const char* about = "";
    switch (setSel) {
      case S_VOL: about = T("Общая громкость. То же самое: Fn + - и Fn + = в любом приложении.", "Shared volume. Same as Fn + - and Fn + = in any app."); break;
      case S_MIC: about = T("Усиление записи: диктофон, тюнер, сон. 2 = как было раньше.", "Recording gain: dictaphone, tuner, sleep. 2 = the old level."); break;
      case S_WIFI: about = T("Сеть для каталога и приложений (часы, дни, пейджер...). Enter - выбрать, Del - забыть.", "Network for the catalog and apps (clocks, days, pager...). Enter - pick, Del - forget."); break;
      case S_LANG: about = T("Язык лаунчера.", "Launcher language."); break;
      case S_LAUNCHER: about = lOffer ? T("Есть новая версия. Enter - обновить по Wi-Fi. Приложения и настройки останутся.", "A new version is out. Enter - update over Wi-Fi. Apps and settings are kept.")
                                      : T("Enter - проверить обновление лаунчера по Wi-Fi.", "Enter - check for a launcher update over Wi-Fi."); break;
    }
    auto lines = wrap(about, 38, 3);
    for (size_t i = 0; i < lines.size(); i++) dt(g, 4, 87 + (int)i * 10, 1, kFG, kBG, lines[i].c_str());
    ct(g, 120, 116, 1, kCYN, kBG, T("1.2.2: обновлено с устройства по Wi-Fi", "1.2.2: updated on-device over Wi-Fi"));   // what's new, 38 chars max
    hint(g, T("; . выбор  , / изменить  ` назад", "; . move  , / change  ` back"));
  }

  // ---- catalog ----
  const char* stateTag(UpdateState st) const {
    switch (st) { case U_NEW: return T("новое", "NEW"); case U_UPDATE: return T("обновление", "UPDATE"); default: return T("установлено", "installed"); }
  }
  uint16_t stateCol(UpdateState st) const { return st == U_NEW ? kGRN : st == U_UPDATE ? kYEL : kDIM; }
  void legend(Gfx& g) const {
    if (!status.empty()) ct(g, 120, 114, 1, kCYN, kBG, fit(status, 38).c_str());
    else ct(g, 120, 114, 1, kDIM, kBG, T("c - поставить категорию, a - всё", "c - install category, a - everything"));
  }

  void drawCats(Gfx& g) const {
    int u = updatesCount();
    plate(g, T("Каталог", "Catalog"), u ? std::string(T("к установке ", "to install ")) + std::to_string(u) : std::string(T("всё стоит", "all installed")));
    for (int r = 0; r < kRows; r++) {
      int k = cTop + r; if (k >= (int)cats.size()) break;
      int y = 17 + r * 12; bool on = k == cSel;
      if (on) g.fillRect(2, y - 1, W - 8, 12, kOR);
      uint16_t fg = on ? kBG : kFG, bg = on ? kOR : kBG;
      if (k < 0) {   // launcher update row
        dt(g, 6, y + 1, 1, on ? kBG : kYEL, bg, T("Обновить лаунчер", "Update launcher"));
        rt(g, W - 10, y + 1, 1, on ? kBG : kYEL, bg, (runVersion + " > " + lnew.version).c_str());
        continue;
      }
      std::vector<int> idx = appsInCategory(cat, cats[k].id, lang);
      int nn, nu, nc; counts(idx, nn, nu, nc);
      dt(g, 6, y + 1, 1, fg, bg, fit(cats[k].name(lang), 17).c_str());
      if (nn) dt(g, 112, y + 1, 1, on ? kBG : kGRN, bg, (std::to_string(nn) + T(" нов", " new")).c_str());
      if (nu) dt(g, 154, y + 1, 1, on ? kBG : kYEL, bg, (std::to_string(nu) + T(" обн", " upd")).c_str());
      rt(g, W - 10, y + 1, 1, on ? kBG : kDIM, bg, std::to_string(idx.size()).c_str());
    }
    scrollbar(g, (int)cats.size() + (lOffer ? 1 : 0), cTop + (lOffer ? 1 : 0), 16, kRows * 12);
    g.hline(4, 79, W - 8, kDK);
    if (cSel < 0) {
      auto lines = wrap(T("Новая версия лаунчера. Приложения и настройки останутся. Enter - подробнее.",
                          "A new launcher version. Apps and settings are kept. Enter - details."), 38, 2);
      for (size_t i = 0; i < lines.size(); i++) dt(g, 4, 83 + (int)i * 10, 1, kFG, kBG, lines[i].c_str());
      dt(g, 4, 103, 1, kDIM, kBG, (std::string(T("скачать ", "download ")) + bytesStr(lnew.size)).c_str());
    } else if (!cats.empty()) {
      std::vector<int> idx = appsInCategory(cat, cats[cSel].id, lang);
      int nn, nu, nc; counts(idx, nn, nu, nc);
      std::string s = std::to_string(idx.size()) + T(" прилож.: новых ", " apps: new ") + std::to_string(nn) + T(", обновлений ", ", updates ") +
                      std::to_string(nu) + T(", стоит ", ", installed ") + std::to_string(nc);
      auto lines = wrap(s, 38, 2);
      for (size_t i = 0; i < lines.size(); i++) dt(g, 4, 83 + (int)i * 10, 1, kFG, kBG, lines[i].c_str());
      InstallPlan p = planInstall(cat, catState, idx, oldSizes());
      std::string sp = p.todo.empty() ? std::string(T("всё уже на карте", "all on the card")) : std::string(T("скачать ", "download ")) + bytesStr(p.download);
      if (sdFree >= 0) sp += std::string(T("  свободно ", "  free ")) + bytesStr((uint64_t)sdFree);
      dt(g, 4, 103, 1, kDIM, kBG, fit(sp, 38).c_str());
    }
    legend(g);
    hint(g, T("Enter открыть  c катег.  a всё  ` назад", "Enter open  c category  a all  ` back"));
  }

  void drawCatalog(Gfx& g) const {
    std::string title = cats.empty() ? std::string(T("Каталог", "Catalog")) : cats[curCat].name(lang);
    plate(g, fit(title, 24).c_str(), std::to_string(curCat + 1) + "/" + std::to_string(cats.size()));
    for (int r = 0; r < kRows; r++) {
      int k = catTop + r; if (k >= (int)view.size()) break;
      int i = view[k];
      int y = 17 + r * 12; bool on = k == catSel;
      if (on) g.fillRect(2, y - 1, W - 8, 12, kOR);
      uint16_t fg = on ? kBG : kFG, bg = on ? kOR : kBG;
      dt(g, 6, y + 1, 1, fg, bg, fit(cat[i].name(lang), 18).c_str());
      dt(g, 118, y + 1, 1, on ? kBG : kDIM, bg, fit(cat[i].version, 7).c_str());
      rt(g, W - 10, y + 1, 1, on ? kBG : stateCol(catState[i]), bg, stateTag(catState[i]));
    }
    scrollbar(g, (int)view.size(), catTop, 16, kRows * 12);
    g.hline(4, 79, W - 8, kDK);
    if (!view.empty()) {
      const AppInfo& c = cat[view[catSel]];
      auto lines = wrap(c.desc(lang), 38, 2);
      for (size_t i = 0; i < lines.size(); i++) dt(g, 4, 83 + (int)i * 10, 1, kFG, kBG, lines[i].c_str());
      std::string inst; const Installed* ins = find(c.id);
      if (ins && ins->hasManifest) inst = std::string(T("на карте: ", "on card: ")) + ins->info.version + "  ";
      dt(g, 4, 103, 1, kDIM, kBG, fit(inst + sizeStr(c.size), 38).c_str());
    }
    legend(g);
    hint(g, T("Enter инфо  c катег.  a всё  ` назад", "Enter info  c category  a all  ` back"));
  }

  void drawCard(Gfx& g) const {
    if (view.empty()) return;
    const AppInfo& c = cat[view[catSel]];
    UpdateState st = catState[view[catSel]];
    plate(g, fit(c.name(lang), 26).c_str(), c.version);
    auto lines = wrap(c.desc(lang), 38, 3);
    for (size_t i = 0; i < lines.size(); i++) dt(g, 4, 20 + (int)i * 10, 1, kFG, kBG, lines[i].c_str());
    dt(g, 4, 54, 1, kDIM, kBG, T("Категория:", "Category:"));
    dt(g, 82, 54, 1, kFG, kBG, fit(namedCategory(catOf(c), catDecl).name(lang), 26).c_str());
    dt(g, 4, 66, 1, kDIM, kBG, T("Размер:", "Size:"));
    dt(g, 82, 66, 1, kFG, kBG, sizeStr(c.size).c_str());
    dt(g, 4, 78, 1, kDIM, kBG, T("Статус:", "Status:"));
    const Installed* ins = find(c.id);
    std::string s = stateTag(st);
    if (st == U_UPDATE && ins) s += std::string(" ") + ins->info.version + " > " + c.version;
    else if (st == U_CURRENT && ins) s += std::string(", ") + ins->info.version;
    dt(g, 82, 78, 1, stateCol(st) == kDIM ? kFG : stateCol(st), kBG, fit(s, 26).c_str());
    dt(g, 4, 94, 1, kDIM, kBG, T("SHA-256 и подпись - до записи на карту", "SHA-256 and signature before saving"));
    rt(g, W - 6, 104, 1, kDIM, kBG, (std::to_string(catSel + 1) + " / " + std::to_string(view.size())).c_str());
    if (!status.empty()) ct(g, 120, 114, 1, kCYN, kBG, fit(status, 38).c_str());
    if (st == U_CURRENT) hint(g, T("; . листать  ` назад", "; . browse  ` back"));
    else if (st == U_UPDATE) hint(g, T("Enter обновить  ; . листать  ` назад", "Enter update  ; . browse  ` back"));
    else hint(g, T("Enter поставить  ; . листать  ` назад", "Enter install  ; . browse  ` back"));
  }

  void drawConfirm(Gfx& g) const {
    bool ok = enoughSpace();
    plate(g, fit(std::string(T("Поставить: ", "Install: ")) + planTitle, 36).c_str(), "", ok ? kFG : kRED);
    struct Row { const char* k; std::string v; };
    Row rows[] = {
      {T("Поставить", "To install"), std::to_string(plan.todo.size()) + T(" (новых ", " (new ") + std::to_string(plan.nNew) + T(", обн. ", ", upd ") + std::to_string(plan.nUpd) + ")"},
      {T("Уже стоят", "Installed"), std::to_string(plan.skipped) + T(", пропущу", ", skipped")},
      {T("Всего скачать", "Total download"), bytesStr(plan.download)},
      {T("Нужно места", "Space needed"), bytesStr(plan.need)},
      {T("Свободно", "Free"), sdFree < 0 ? std::string(T("неизвестно", "unknown")) : bytesStr((uint64_t)sdFree)},
    };
    for (int r = 0; r < 5; r++) {
      dt(g, 6, 20 + r * 12, 1, kDIM, kBG, rows[r].k);
      dt(g, 90, 20 + r * 12, 1, r == 4 && !ok ? kRED : kFG, kBG, fit(rows[r].v, 24).c_str());
    }
    g.hline(4, 82, W - 8, kDK);
    if (ok) {
      dt(g, 4, 87, 1, kGRN, kBG, T("Каждое: SHA-256 + подпись, по очереди.", "Each one: SHA-256 + signature, in turn."));
      if (planAll) {   // the whole catalog is the slowest choice: say that a category or a single app is quicker
        auto hl = wrap(T("Это долго. Быстрее по категории или по одному: ` назад, c - категория.", "This takes long. Quicker by category or one by one: ` back, c = category."), 38, 2);
        for (size_t i = 0; i < hl.size(); i++) dt(g, 4, 98 + (int)i * 10, 1, kYEL, kBG, hl[i].c_str());
      } else dt(g, 4, 98, 1, kDIM, kBG, T("Ошибка одного не мешает остальным.", "One failure does not stop the rest."));
      hint(g, T("Enter начать  ` отмена", "Enter start  ` cancel"));
    } else {
      std::string m = std::string(T("Не хватает места: нужно ещё ", "Not enough space: needs ")) + bytesStr(plan.need - (uint64_t)sdFree) +
                      T(". Удалите лишнее из /apps на компьютере.", " more. Delete something from /apps on a computer.");
      auto lines = wrap(m, 38, 3);
      for (size_t i = 0; i < lines.size(); i++) dt(g, 4, 87 + (int)i * 10, 1, kRED, kBG, lines[i].c_str());
      hint(g, T("` назад", "` back"));
    }
  }

  void drawLConfirm(Gfx& g) const {
    plate(g, T("Обновить лаунчер", "Update launcher"), runVersion + " > " + lnew.version, kYEL);
    dt(g, 6, 20, 1, kDIM, kBG, T("Сейчас", "Now")); dt(g, 90, 20, 1, kFG, kBG, runVersion.c_str());
    dt(g, 6, 32, 1, kDIM, kBG, T("Новая", "New")); dt(g, 90, 32, 1, kGRN, kBG, lnew.version.c_str());
    dt(g, 6, 44, 1, kDIM, kBG, T("Скачать", "Download")); dt(g, 90, 44, 1, kFG, kBG, bytesStr(lnew.size).c_str());
    g.hline(4, 56, W - 8, kDK);
    auto lines = wrap(T("Скачаю, проверю SHA-256 и подпись, перезапущусь и перепишу лаунчер, около минуты. Обрыв Wi-Fi или питания "
                        "не страшен: останется старый лаунчер или запись начнётся заново.",
                        "Download, check SHA-256 and the signature, restart and rewrite the launcher, about a minute. Losing Wi-Fi or "
                        "power is safe: the old launcher stays or the copy starts over."), 38, 6);
    for (size_t i = 0; i < lines.size(); i++) dt(g, 4, 60 + (int)i * 10, 1, kFG, kBG, lines[i].c_str());
    hint(g, T("Enter обновить  ` отмена", "Enter update  ` cancel"));
  }

  void drawBatch(Gfx& g) const {
    int cur = batch.done + 1 > batch.total ? batch.total : batch.done + 1;
    plate(g, busyTitle.c_str(), std::to_string(cur) + " / " + std::to_string(batch.total));
    ct(g, 120, 20, 1, kFG, kBG, fit(busyName(), 36).c_str());
    ct(g, 120, 32, 1, kDIM, kBG, fit(busyText, 36).c_str());
    bar(g, 20, 43, 200, 10, prog);
    std::string tot = std::string(T("Всего: ", "Total: ")) + std::to_string(cur) + T(" из ", " of ") + std::to_string(batch.total) + "  " +
                      std::to_string(batch.overall(prog)) + "%";
    ct(g, 120, 60, 1, kFG, kBG, tot.c_str());
    bar(g, 20, 71, 200, 12, batch.overall(prog));
    std::string cnt = std::string(T("готово ", "done ")) + std::to_string(batch.ok) + T("  ошибок ", "  errors ") + std::to_string(batch.failed) +
                      T("  пропуск ", "  skipped ") + std::to_string(batch.skipped);
    ct(g, 120, 90, 1, batch.failed ? kYEL : kDIM, kBG, cnt.c_str());
    if (batch.cancel) ct(g, 120, 104, 1, kYEL, kBG, T("Остановлюсь после этого приложения", "Stopping after this app"));
    hint(g, T("` стоп  -  не выключайте устройство", "` stop  -  do not switch the device off"));
  }
  std::string busyName() const { return dlIdx >= 0 && dlIdx < (int)cat.size() ? cat[dlIdx].name(lang) : std::string(); }

  void drawSummary(Gfx& g) const {
    bool stopped = batch.notStarted() > 0;
    plate(g, fit(std::string(T("Итог: ", "Result: ")) + batch.title, 22).c_str(),
          stopped ? T("остановлено", "stopped") : batch.failed ? T("есть ошибки", "with errors") : T("без ошибок", "no errors"),
          batch.failed || stopped ? kYEL : kGRN);
    int y = 20;
    dt(g, 6, y, 1, kGRN, kBG, (std::string(T("Поставлено: ", "Installed: ")) + std::to_string(batch.ok)).c_str()); y += 11;
    dt(g, 6, y, 1, kDIM, kBG, (std::string(T("Пропущено (уже стоят): ", "Skipped (already there): ")) + std::to_string(batch.skipped)).c_str()); y += 11;
    dt(g, 6, y, 1, batch.failed ? kRED : kDIM, kBG, (std::string(T("Ошибки: ", "Errors: ")) + std::to_string(batch.failed)).c_str()); y += 11;
    if (stopped) { dt(g, 6, y, 1, kYEL, kBG, (std::string(T("Не начато (стоп): ", "Not started (stop): ")) + std::to_string(batch.notStarted())).c_str()); y += 11; }
    if (batch.timed && batch.ms()) {   // measurement: how long the queue took and how much came over the air
      dt(g, 6, y, 1, kFG, kBG, (std::string(T("Время: ", "Time: ")) + durationStr(batch.ms(), lang)).c_str()); y += 11;
      dt(g, 6, y, 1, kFG, kBG, fit(std::string(T("Скачано: ", "Downloaded: ")) + bytesStr(batch.bytes) + " (" + std::to_string(batch.kbPerSec()) + " KB/" + T("с", "s") + ")", 38).c_str()); y += 11;
    }
    if (!batch.errors.empty()) {
      g.hline(4, y + 1, W - 8, kDK); y += 5;
      // each error on up to 2 lines; the last free line says how many more there are
      for (size_t i = 0; i < batch.errors.size(); i++) {
        auto ls = wrap(batch.errors[i], 38, 2);
        bool last = i + 1 == batch.errors.size();
        if (y + 10 * (int)ls.size() + (last ? 0 : 10) > 123) {
          dt(g, 4, y, 1, kDIM, kBG, (std::string(T("и ещё ", "and ")) + std::to_string(batch.errors.size() - i) + T("", " more")).c_str()); break;
        }
        for (auto& l : ls) { dt(g, 4, y, 1, kFG, kBG, l.c_str()); y += 10; }
      }
    }
    hint(g, T("Enter - в каталог", "Enter - back to the catalog"));
  }
};

}  // namespace lc
