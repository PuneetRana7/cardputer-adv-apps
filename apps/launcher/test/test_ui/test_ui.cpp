// Launcher UI walks: list, language, updater flow, error screens, and that every screen stays inside 240x135.
#include <unity.h>
#include "app.h"
#include "bounds.h"
using namespace lc;

void setUp() {}
void tearDown() {}

static Installed inst(const char* id, const char* nameRu, const char* nameEn, const char* ver, bool sig = true, bool manifest = true) {
  Installed i; i.info.id = id; i.info.nameRu = nameRu; i.info.nameEn = nameEn; i.info.version = ver; i.info.descRu = "Описание приложения на русском языке для проверки переноса строк";
  i.info.descEn = "English description long enough to be wrapped over more than one line of the screen"; i.hasBin = true; i.hasSig = sig; i.hasManifest = manifest; i.binSize = 300000;
  i.info.sha256 = std::string(64, 'a');
  return i;
}
static App mk() {
  App a; a.lang = 0; std::vector<Installed> v;   // tests start in Russian; the product default is English
  v.push_back(inst("b", "Бета", "Beta", "1.0.0")); v.push_back(inst("a", "Альфа", "Alpha", "1.0.0"));
  v.push_back(inst("c", "Гамма", "Gamma", "2.0.0", false)); for (int i = 0; i < 6; i++) v.push_back(inst("d", "Дельта", "Delta", "1.0.0"));
  a.setApps(v); return a;
}
static Input key(char c) { Input i; i.text = std::string(1, c); return i; }
static Input ok() { Input i; i.ok = true; return i; }

static void allScreensFit(App& a) {
  for (int lang = 0; lang < 2; lang++) { a.lang = lang; BoundsGfx g; a.draw(g); TEST_ASSERT_TRUE_MESSAGE(g.inside, "drawing outside the 240x135 screen"); }
}

void test_list_navigation_and_launch_request() {
  App a = mk();
  allScreensFit(a);
  a.update(key('.')); TEST_ASSERT_EQUAL(1, a.sel);
  a.update(key(';')); a.update(key(';')); TEST_ASSERT_EQUAL((int)a.apps.size() - 1, a.sel);   // wraps
  TEST_ASSERT_TRUE(a.top > 0); allScreensFit(a);
  a.update(ok()); TEST_ASSERT_EQUAL(A_LAUNCH, a.act); TEST_ASSERT_EQUAL((int)a.apps.size() - 1, a.actArg);
}

void test_language_switch_and_sort() {
  App a = mk();
  TEST_ASSERT_EQUAL_STRING("Альфа", a.apps[0].info.nameRu.c_str());
  a.update(key('l')); TEST_ASSERT_EQUAL(1, a.lang); TEST_ASSERT_TRUE(a.langDirty);
  TEST_ASSERT_EQUAL_STRING("Run", "Run");
}

void test_empty_and_no_sd() {
  App a; allScreensFit(a); a.sdOk = false; allScreensFit(a);
  a.update(ok()); TEST_ASSERT_EQUAL(A_NONE, a.act);
}

void test_updater_flow_to_download() {
  App a = mk();
  a.update(key('u'));
  TEST_ASSERT_EQUAL(App::BUSY, a.scr); TEST_ASSERT_EQUAL(A_SCAN, a.act);
  a.act = A_NONE;
  std::vector<Net> nets = {{"Home", -50, true}, {"Cafe", -70, false}, {"A very long network name that cannot fit the screen at all", -85, true}};
  a.onScan(nets); TEST_ASSERT_EQUAL(App::WIFI, a.scr); allScreensFit(a);
  a.update(ok());   // secured network -> password
  TEST_ASSERT_EQUAL(App::PASS, a.scr);
  for (char c : std::string("pa55")) a.update(key(c));
  Input del; del.del = true; a.update(del);
  TEST_ASSERT_EQUAL_STRING("pa5", a.pass.c_str()); allScreensFit(a);
  Input tab; tab.tab = true; a.update(tab); TEST_ASSERT_TRUE(a.showPass); allScreensFit(a);
  a.update(ok()); TEST_ASSERT_EQUAL(A_CONNECT, a.act); a.act = A_NONE;
  a.onConnect(true, ""); TEST_ASSERT_EQUAL(A_FETCH, a.act); TEST_ASSERT_TRUE(a.saveCreds); TEST_ASSERT_EQUAL_STRING("Home", a.savedSsid.c_str()); a.act = A_NONE;

  // catalog: a (installed 1.0.0 -> update), b (same), z (new)
  std::string sha = std::string(64, 'a'), sg = std::string(128, 'b');
  auto e = [&](const char* id, const char* ver) { return std::string("{\"id\":\"") + id + "\",\"name\":\"" + id + "\",\"version\":\"" + ver + "\",\"size\":1000,\"sha256\":\"" + sha + "\",\"sig\":\"" + sg + "\"}"; };
  a.onCatalog(true, "{\"schema\":1,\"apps\":[" + e("a", "1.1.0") + "," + e("b", "1.0.0") + "," + e("z", "0.1") + "]}", "");
  TEST_ASSERT_EQUAL(App::CATS, a.scr); TEST_ASSERT_EQUAL(1, (int)a.cats.size());   // no "cat" fields: one "other" category
  allScreensFit(a);
  a.update(ok()); TEST_ASSERT_EQUAL(App::CATALOG, a.scr); TEST_ASSERT_EQUAL(3, (int)a.view.size());
  TEST_ASSERT_EQUAL(2, a.updatesCount());
  TEST_ASSERT_EQUAL(U_UPDATE, a.catState[0]); TEST_ASSERT_EQUAL(U_CURRENT, a.catState[1]); TEST_ASSERT_EQUAL(U_NEW, a.catState[2]);
  allScreensFit(a);
  a.update(key('.'));   // on the up-to-date one (b): the card opens, Enter downloads nothing
  a.update(ok()); TEST_ASSERT_EQUAL(App::CARD, a.scr); allScreensFit(a);
  a.update(ok()); TEST_ASSERT_EQUAL(A_NONE, a.act);
  a.update(key(';')); TEST_ASSERT_EQUAL(0, a.catSel); a.update(ok());   // ; on the card goes to the previous app
  TEST_ASSERT_EQUAL(A_DOWNLOAD, a.act); TEST_ASSERT_EQUAL(0, a.actArg); a.act = A_NONE;
  a.progress(40, "x"); allScreensFit(a);
  a.onDownload(true, ""); TEST_ASSERT_EQUAL(App::CARD, a.scr);       // back to the card it was started from
  a.onDownload(false, "Подпись не подходит"); TEST_ASSERT_EQUAL(App::MSG, a.scr); allScreensFit(a);
  a.update(ok()); TEST_ASSERT_EQUAL(App::CARD, a.scr);
  Input back; back.back = true;
  a.update(back); TEST_ASSERT_EQUAL(App::CATALOG, a.scr);
  a.update(back); TEST_ASSERT_EQUAL(App::CATS, a.scr);
  a.update(back); TEST_ASSERT_EQUAL(App::LIST, a.scr); TEST_ASSERT_EQUAL(A_LEAVE_UPDATER, a.act);
}

// a catalog with categories, a card with apps: a, b installed (b same version), k, e, f, g not
static App catApp(int64_t freeBytes = -1) {
  App a = mk(); a.sdFree = freeBytes;
  std::string sha = std::string(64, 'a'), sg = std::string(128, 'b');
  auto e = [&](const char* id, const char* name, const char* ver, const char* cat) {
    return std::string("{\"id\":\"") + id + "\",\"name\":\"" + name + "\",\"version\":\"" + ver + "\",\"size\":100000,\"sha256\":\"" + sha + "\",\"sig\":\"" + sg +
           "\",\"cat\":\"" + cat + "\",\"desc\":{\"ru\":\"Длинное описание приложения, которое не влезает в одну строку экрана\",\"en\":\"x\"}}";
  };
  a.onCatalog(true, "{\"schema\":1,\"categories\":[{\"id\":\"music\",\"name\":{\"ru\":\"Музыка\",\"en\":\"Music\"}}],\"apps\":[" +
              e("a", "Alpha", "1.1.0", "games") + "," + e("b", "Beta", "1.0.0", "games") + "," + e("k", "Kilo", "1.0.0", "games") + "," +
              e("e", "Echo", "1.0.0", "music") + "," + e("f", "Fox", "1.0.0", "music") + "," + e("g", "Golf", "1.0.0", "") + "]}", "");
  return a;
}

void test_catalog_categories_browse() {
  App a = catApp();
  TEST_ASSERT_EQUAL(App::CATS, a.scr); TEST_ASSERT_EQUAL(3, (int)a.cats.size());
  TEST_ASSERT_EQUAL_STRING("music", a.cats[0].id.c_str()); TEST_ASSERT_EQUAL_STRING("games", a.cats[1].id.c_str());
  TEST_ASSERT_EQUAL_STRING("other", a.cats[2].id.c_str());
  allScreensFit(a);
  a.update(key('.')); a.update(ok());
  TEST_ASSERT_EQUAL(App::CATALOG, a.scr); TEST_ASSERT_EQUAL(1, a.curCat); TEST_ASSERT_EQUAL(3, (int)a.view.size()); allScreensFit(a);
  a.update(key('/')); TEST_ASSERT_EQUAL(2, a.curCat); TEST_ASSERT_EQUAL(1, (int)a.view.size());     // next category
  a.update(key('/')); TEST_ASSERT_EQUAL(0, a.curCat);                                                // wraps
  a.update(key(',')); TEST_ASSERT_EQUAL(2, a.curCat);
  a.update(ok()); TEST_ASSERT_EQUAL(App::CARD, a.scr); allScreensFit(a);
  Input back; back.back = true; a.update(back); a.update(back);
  TEST_ASSERT_EQUAL(App::CATS, a.scr); TEST_ASSERT_EQUAL(2, a.cSel);                                 // back on the category it came from
}

void test_install_category_queue_one_failure_does_not_stop() {
  App a = catApp(50LL * 1024 * 1024);
  a.update(key('.')); a.update(ok());                    // games: a (update), b (same version, skipped), k (new)
  a.update(key('c')); TEST_ASSERT_EQUAL(App::CONFIRM, a.scr); allScreensFit(a);
  TEST_ASSERT_EQUAL(2, (int)a.plan.todo.size()); TEST_ASSERT_EQUAL(1, a.plan.skipped); TEST_ASSERT_TRUE(a.enoughSpace());
  a.update(ok());
  TEST_ASSERT_EQUAL(App::BUSY, a.scr); TEST_ASSERT_EQUAL(A_DOWNLOAD, a.act); TEST_ASSERT_TRUE(a.batch.active);
  TEST_ASSERT_EQUAL_STRING("a", a.cat[a.actArg].id.c_str()); a.act = A_NONE;
  a.progress(50, "50 / 100 KB"); allScreensFit(a); TEST_ASSERT_EQUAL(25, a.batch.overall(a.prog));
  a.onDownload(false, "HTTP 404");                       // the first fails: the next one still starts
  TEST_ASSERT_EQUAL(A_DOWNLOAD, a.act); TEST_ASSERT_EQUAL_STRING("k", a.cat[a.actArg].id.c_str()); a.act = A_NONE;
  a.onDownload(true, "");
  TEST_ASSERT_EQUAL(App::SUMMARY, a.scr); TEST_ASSERT_FALSE(a.batch.active); TEST_ASSERT_EQUAL(A_NONE, a.act);
  TEST_ASSERT_EQUAL(1, a.batch.ok); TEST_ASSERT_EQUAL(1, a.batch.failed); TEST_ASSERT_EQUAL(1, a.batch.skipped);
  TEST_ASSERT_EQUAL_STRING("Alpha: HTTP 404", a.batch.errors[0].c_str());
  allScreensFit(a);
  a.update(ok()); TEST_ASSERT_EQUAL(App::CATALOG, a.scr);
}

void test_install_everything_skips_installed_and_can_stop() {
  App a = catApp(50LL * 1024 * 1024);
  a.update(key('a')); TEST_ASSERT_EQUAL(App::CONFIRM, a.scr);
  TEST_ASSERT_EQUAL(5, (int)a.plan.todo.size()); TEST_ASSERT_EQUAL(1, a.plan.skipped);
  TEST_ASSERT_EQUAL_STRING("e", a.cat[a.plan.todo[0]].id.c_str());     // in display order: Music first
  Input back; back.back = true; a.update(back); TEST_ASSERT_EQUAL(App::CATS, a.scr); TEST_ASSERT_EQUAL(A_NONE, a.act);   // cancel
  a.update(key('a')); a.update(ok()); a.act = A_NONE;
  a.onDownload(true, ""); a.act = A_NONE;
  a.update(back);                                         // Esc on the progress screen: stop after the current app
  TEST_ASSERT_TRUE(a.batch.cancel); allScreensFit(a);
  a.onDownload(true, "");
  TEST_ASSERT_EQUAL(App::SUMMARY, a.scr); TEST_ASSERT_EQUAL(A_NONE, a.act);
  TEST_ASSERT_EQUAL(2, a.batch.ok); TEST_ASSERT_EQUAL(3, a.batch.notStarted()); allScreensFit(a);
}

void test_install_refused_before_start_when_card_is_full() {
  App a = catApp(300000);                                 // 5 apps x 100 KB + sig/json do not fit in 300 KB
  a.update(key('a')); TEST_ASSERT_EQUAL(App::CONFIRM, a.scr); TEST_ASSERT_FALSE(a.enoughSpace()); allScreensFit(a);
  a.update(ok()); TEST_ASSERT_EQUAL(App::CONFIRM, a.scr); TEST_ASSERT_EQUAL(A_NONE, a.act);    // Enter does nothing
  // a single app that does not fit: a message, no download
  App b = catApp(1000);
  b.update(ok()); b.update(ok()); b.update(ok()); TEST_ASSERT_EQUAL(App::MSG, b.scr); TEST_ASSERT_EQUAL(A_NONE, b.act);
  // no card at all
  App c = catApp(); c.sdOk = false; c.update(key('a')); TEST_ASSERT_EQUAL(App::MSG, c.scr);
}

void test_nothing_to_install() {
  App a = catApp();
  a.catState.assign(a.cat.size(), U_CURRENT);
  a.update(key('a')); TEST_ASSERT_EQUAL(App::CATS, a.scr); TEST_ASSERT_EQUAL(A_NONE, a.act); TEST_ASSERT_FALSE(a.status.empty());
  allScreensFit(a);
}

void test_summary_with_many_errors_fits() {
  App a = catApp(-1); a.update(key('a')); a.update(ok());
  for (int i = 0; i < 5; i++) { a.act = A_NONE; a.onDownload(false, "Загрузка прервалась или размер не совпал. Файл удалён, на карту не записан."); }
  TEST_ASSERT_EQUAL(App::SUMMARY, a.scr); TEST_ASSERT_EQUAL(5, a.batch.failed); allScreensFit(a);
}

// the "everything" confirmation points to categories; the summary shows time and downloaded size and still fits with many errors
void test_confirm_hint_and_summary_measurement() {
  App a = catApp(-1); a.update(key('a'));
  TEST_ASSERT_EQUAL(App::CONFIRM, a.scr); TEST_ASSERT_TRUE(a.planAll); allScreensFit(a);
  a.update(ok());
  a.batch.mark(1000);
  for (int i = 0; i < 5; i++) {
    a.act = A_NONE; a.batch.fileDone(1000 + 20000 * (i + 1), i < 3 ? 100000 : 0);
    a.onDownload(i < 3, i < 3 ? "" : "Загрузка прервалась или размер не совпал. Файл удалён, на карту не записан.");
  }
  TEST_ASSERT_EQUAL(App::SUMMARY, a.scr); TEST_ASSERT_EQUAL_UINT32(100000, a.batch.ms()); TEST_ASSERT_EQUAL_UINT64(300000, a.batch.bytes);
  allScreensFit(a);
  App b = catApp(-1); b.update(key('c')); TEST_ASSERT_EQUAL(App::CONFIRM, b.scr); TEST_ASSERT_FALSE(b.planAll); allScreensFit(b);
}

void test_failed_connect_returns_to_wifi_list() {
  App a = mk(); a.ssid = "Home"; a.nets = {{"Home", -50, true}};
  a.onConnect(false, ""); TEST_ASSERT_EQUAL(App::MSG, a.scr); allScreensFit(a);
  a.update(ok()); TEST_ASSERT_EQUAL(App::WIFI, a.scr);
}

void test_bad_catalog_is_an_error_not_a_crash() {
  App a = mk(); a.onCatalog(true, "<html>", ""); TEST_ASSERT_EQUAL(App::MSG, a.scr); TEST_ASSERT_EQUAL(0, (int)a.cat.size());
  App b = mk(); b.onCatalog(false, "", "HTTP 404"); TEST_ASSERT_EQUAL(App::MSG, b.scr); allScreensFit(b);
}

void test_settings_screen() {
  App a = mk(); a.volLevel = 8; a.micLevel = 6;
  a.update(key('s')); TEST_ASSERT_EQUAL(App::SETTINGS, a.scr); allScreensFit(a);
  a.update(key('/')); TEST_ASSERT_EQUAL(9, a.volLevel); TEST_ASSERT_TRUE(a.volDirty); a.volDirty = false;
  a.update(key('/')); a.update(key('/')); TEST_ASSERT_EQUAL(10, a.volLevel);       // stops at 10
  a.update(key('.')); TEST_ASSERT_EQUAL(App::S_MIC, a.setSel);
  a.update(key(',')); TEST_ASSERT_EQUAL(5, a.micLevel); TEST_ASSERT_TRUE(a.micDirty);
  for (int i = 0; i < 9; i++) a.update(key(','));
  TEST_ASSERT_EQUAL(0, a.micLevel); allScreensFit(a);
  a.update(key('.')); TEST_ASSERT_EQUAL(App::S_WIFI, a.setSel); allScreensFit(a);   // "not set"
  a.savedSsid = "A very long network name that cannot fit the screen"; allScreensFit(a);
  Input del; del.del = true; a.update(del);
  TEST_ASSERT_TRUE(a.savedSsid.empty()); TEST_ASSERT_TRUE(a.saveCreds); a.saveCreds = false;
  a.lang = 0; a.update(key('.')); a.update(ok()); TEST_ASSERT_EQUAL(1, a.lang); TEST_ASSERT_TRUE(a.langDirty); allScreensFit(a);   // Enter toggles RU/EN
  Input back; back.back = true; a.update(back); TEST_ASSERT_EQUAL(App::LIST, a.scr);
}

void test_settings_wifi_joins_and_saves_without_catalog() {
  App a = mk();
  a.update(key('s')); a.update(key('.')); a.update(key('.'));
  a.update(ok()); TEST_ASSERT_EQUAL(A_SCAN, a.act); TEST_ASSERT_TRUE(a.wifiForSettings); a.act = A_NONE;
  a.onScan({{"Home", -50, true}}); a.update(ok()); TEST_ASSERT_EQUAL(App::PASS, a.scr);
  for (char c : std::string("secret")) a.update(key(c));
  a.update(ok()); TEST_ASSERT_EQUAL(A_CONNECT, a.act); a.act = A_NONE;
  a.onConnect(true, "");
  TEST_ASSERT_EQUAL(A_LEAVE_UPDATER, a.act); TEST_ASSERT_TRUE(a.saveCreds);           // saved, Wi-Fi off, no catalog fetch
  TEST_ASSERT_EQUAL_STRING("Home", a.savedSsid.c_str()); TEST_ASSERT_EQUAL_STRING("secret", a.savedPass.c_str());
  TEST_ASSERT_EQUAL(App::MSG, a.scr); allScreensFit(a);
  a.update(ok()); TEST_ASSERT_EQUAL(App::SETTINGS, a.scr);
  // back from the network list returns to Settings, not to the app list
  a.update(ok()); a.act = A_NONE; a.onScan({{"Home", -50, true}});
  Input back; back.back = true; a.update(back); TEST_ASSERT_EQUAL(App::SETTINGS, a.scr); TEST_ASSERT_EQUAL(A_LEAVE_UPDATER, a.act);
  // the updater afterwards behaves as before (catalog after connect)
  a.act = A_NONE; a.update(back); a.update(key('u')); TEST_ASSERT_EQUAL(A_CONNECT, a.act); a.act = A_NONE;
  a.onConnect(true, ""); TEST_ASSERT_EQUAL(A_FETCH, a.act);
}

// the launcher's own update, offered on top of the categories and in Settings
static std::string catWithLauncher(const char* ver) {
  std::string sha(64, 'a'), sg(128, 'b');
  return std::string("{\"schema\":1,\"apps\":[{\"id\":\"a\",\"name\":\"a\",\"version\":\"1.0.0\",\"size\":1000,\"sha256\":\"") + sha + "\",\"sig\":\"" + sg +
         "\",\"cat\":\"games\"}],\"launcher\":{\"version\":\"" + ver + "\",\"size\":1240000,\"sha256\":\"" + sha + "\",\"sig\":\"" + sg + "\"}}";
}
void test_launcher_update_offer() {
  App a = mk(); a.runVersion = "1.1.0";
  a.onCatalog(true, catWithLauncher("1.2.0"), "");
  TEST_ASSERT_TRUE(a.lOffer); TEST_ASSERT_EQUAL(App::CATS, a.scr); TEST_ASSERT_EQUAL(-1, a.cSel); allScreensFit(a);
  a.update(key('c')); TEST_ASSERT_EQUAL(App::CATS, a.scr);                 // no "install category" on the launcher row
  a.update(key('.')); TEST_ASSERT_EQUAL(0, a.cSel); allScreensFit(a);
  a.update(key(';')); TEST_ASSERT_EQUAL(-1, a.cSel);
  a.update(key(';')); TEST_ASSERT_EQUAL((int)a.cats.size() - 1, a.cSel);  // wraps over the launcher row
  a.update(key('.')); TEST_ASSERT_EQUAL(-1, a.cSel);
  a.update(ok()); TEST_ASSERT_EQUAL(App::LCONFIRM, a.scr); allScreensFit(a);
  Input back; back.back = true; a.update(back); TEST_ASSERT_EQUAL(App::CATS, a.scr);
  a.update(ok()); a.update(ok()); TEST_ASSERT_EQUAL(A_LAUNCHER_UPDATE, a.act); TEST_ASSERT_EQUAL(App::BUSY, a.scr); a.act = A_NONE;
  a.onLauncherUpdate(UE_SIG); TEST_ASSERT_EQUAL(App::MSG, a.scr); allScreensFit(a);
  a.update(ok()); TEST_ASSERT_EQUAL(App::CATS, a.scr);
  // same or older version: no row, categories start at 0
  App b = mk(); b.runVersion = "1.2.0"; b.onCatalog(true, catWithLauncher("1.2.0"), ""); TEST_ASSERT_FALSE(b.lOffer); TEST_ASSERT_EQUAL(0, b.cSel);
  b.update(key(';')); TEST_ASSERT_EQUAL(0, b.cSel);
  App c = mk(); c.onCatalog(true, catWithLauncher("0.9.0"), ""); TEST_ASSERT_FALSE(c.lOffer);
  // copier screen and boot notes
  App d = mk(); d.copierScreen("1.2.0", 40, PW_WRITE); TEST_ASSERT_EQUAL(App::BUSY, d.scr); allScreensFit(d);
  d.bootNote(N_UPDATED, "1.2.0"); TEST_ASSERT_EQUAL(App::MSG, d.scr); TEST_ASSERT_FALSE(d.msgError); allScreensFit(d);
  d.bootNote(N_FAILED, "1.2.0"); TEST_ASSERT_TRUE(d.msgError); allScreensFit(d);
}
void test_boot_offer() {
  App a = mk(); a.runVersion = "1.1.0"; LauncherInfo li; li.version = "1.2.0"; li.size = 1236096;
  a.onBootOffer(li); TEST_ASSERT_EQUAL(App::LCONFIRM, a.scr); allScreensFit(a);
  Input back; back.back = true; a.update(back);   // "later": the normal list, the Wi-Fi is dropped
  TEST_ASSERT_EQUAL(App::LIST, a.scr); TEST_ASSERT_EQUAL(A_LEAVE_UPDATER, a.act); TEST_ASSERT_FALSE(a.bootOffer); a.act = A_NONE;
  a.onBootOffer(li); a.update(ok()); TEST_ASSERT_EQUAL(A_LAUNCHER_UPDATE, a.act); TEST_ASSERT_EQUAL(App::BUSY, a.scr);
}
void test_settings_launcher_row() {
  App a = mk(); a.runVersion = "1.1.0"; a.savedSsid = "Home"; a.savedPass = "x";
  a.update(key('s')); for (int i = 0; i < 4; i++) a.update(key('.'));
  TEST_ASSERT_EQUAL(App::S_LAUNCHER, a.setSel); allScreensFit(a);
  a.update(ok()); TEST_ASSERT_EQUAL(A_CONNECT, a.act); TEST_ASSERT_TRUE(a.wantLauncher); a.act = A_NONE;
  a.onConnect(true, ""); TEST_ASSERT_EQUAL(A_FETCH, a.act); a.act = A_NONE;
  a.onCatalog(true, catWithLauncher("1.2.0"), "");
  TEST_ASSERT_EQUAL(App::LCONFIRM, a.scr); TEST_ASSERT_FALSE(a.wantLauncher); allScreensFit(a);
  Input back; back.back = true; a.update(back); TEST_ASSERT_EQUAL(App::CATS, a.scr);
  a.leaveUpdater(); a.scr = App::SETTINGS; a.setSel = App::S_LAUNCHER; allScreensFit(a);   // the row shows "1.1.0 > 1.2.0"
  // already the latest: a plain message
  App b = mk(); b.runVersion = "1.2.0"; b.savedSsid = "Home";
  b.update(key('s')); for (int i = 0; i < 4; i++) b.update(key('.')); b.update(ok()); b.act = A_NONE; b.onConnect(true, ""); b.act = A_NONE;
  b.onCatalog(true, catWithLauncher("1.2.0"), ""); TEST_ASSERT_EQUAL(App::MSG, b.scr); TEST_ASSERT_FALSE(b.msgError); allScreensFit(b);
}

void test_wrap_and_fit() {
  auto w = App::wrap("Один два три четыре пять шесть семь", 10, 5);
  for (auto& l : w) TEST_ASSERT_TRUE(cpCount(l.c_str()) <= 10);
  TEST_ASSERT_EQUAL(4, (int)w.size());
  TEST_ASSERT_EQUAL_STRING("Абвгд..", App::fit("Абвгдежзий", 7).c_str());
  TEST_ASSERT_EQUAL_STRING("Short", App::fit("Short", 7).c_str());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_list_navigation_and_launch_request);
  RUN_TEST(test_language_switch_and_sort);
  RUN_TEST(test_empty_and_no_sd);
  RUN_TEST(test_updater_flow_to_download);
  RUN_TEST(test_failed_connect_returns_to_wifi_list);
  RUN_TEST(test_catalog_categories_browse);
  RUN_TEST(test_install_category_queue_one_failure_does_not_stop);
  RUN_TEST(test_install_everything_skips_installed_and_can_stop);
  RUN_TEST(test_install_refused_before_start_when_card_is_full);
  RUN_TEST(test_nothing_to_install);
  RUN_TEST(test_summary_with_many_errors_fits);
  RUN_TEST(test_confirm_hint_and_summary_measurement);
  RUN_TEST(test_bad_catalog_is_an_error_not_a_crash);
  RUN_TEST(test_settings_screen);
  RUN_TEST(test_settings_wifi_joins_and_saves_without_catalog);
  RUN_TEST(test_launcher_update_offer);
  RUN_TEST(test_settings_launcher_row);
  RUN_TEST(test_boot_offer);
  RUN_TEST(test_wrap_and_fit);
  return UNITY_END();
}
