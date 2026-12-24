// Host tool: renders sample screens by running the real launcher UI against a command recorder.
#include "rec.h"
#include "app.h"
using namespace lc;

static Installed inst(const char* id, const char* ru, const char* en, const char* ver, const char* dru, const char* den, uint32_t sz, bool sig = true, bool man = true) {
  Installed i; i.info.id = id; i.info.nameRu = ru; i.info.nameEn = en; i.info.version = ver; i.info.descRu = dru; i.info.descEn = den;
  i.hasBin = true; i.hasSig = sig; i.hasManifest = man; i.binSize = sz; i.info.size = sz; i.info.sha256 = std::string(64, 'a');
  return i;
}
static App make(int lang) {
  App a; a.lang = lang;
  std::vector<Installed> v;
  v.push_back(inst("coinflip", "Монетка и кубики", "Coin and dice", "1.0.0", "Монета, да/нет и кубики. Бросок по Enter или встряхиванием.", "Coin, yes/no and dice. Roll with Enter or by shaking.", 612000));
  v.push_back(inst("drums", "Драм-машина", "Drum machine", "0.9.2", "Шестнадцать шагов, восемь дорожек, темп и свинг.", "Sixteen steps, eight tracks, tempo and swing.", 702000));
  v.push_back(inst("study", "Учёба", "Study", "1.3.0", "Музыкальный слух, карточки слов, испанские глаголы.", "Music ear, word flashcards, Spanish verbs.", 1210000));
  v.push_back(inst("synth", "Синтезатор", "Synthesizer", "1.1.0", "Каждая буква - нота, аккорды и арпеджиатор.", "Every letter is a note, chords and arpeggiator.", 880000));
  v.push_back(inst("casino", "Казино", "Casino", "1.0.1", "Игровые автоматы, рулетка, блэкджек на игровые монеты.", "Slots, roulette, blackjack with play money.", 940000));
  v.push_back(inst("mystery", "Чужая прошивка", "Unknown firmware", "1.0.0", "", "", 400000, false));
  a.setApps(v);
  return a;
}
static std::vector<Net> nets() { return {{"HomeNet", -48, true}, {"Cafe Guest", -63, false}, {"Neighbour-5G", -74, true}, {"TP-Link_A1B2", -82, true}}; }
static std::string catalogJson() {
  std::string sha(64, 'a'), sg(128, 'b');
  auto e = [&](const char* id, const char* ru, const char* en, const char* ver, const char* dru, const char* den) {
    return std::string("{\"id\":\"") + id + "\",\"name\":{\"ru\":\"" + ru + "\",\"en\":\"" + en + "\"},\"desc\":{\"ru\":\"" + dru + "\",\"en\":\"" + den + "\"},\"version\":\"" + ver +
           "\",\"size\":654321,\"sha256\":\"" + sha + "\",\"sig\":\"" + sg + "\"}";
  };
  return "{\"schema\":1,\"apps\":[" + e("coinflip", "Монетка и кубики", "Coin and dice", "1.1.0", "Новая анимация броска и статистика серий.", "New toss animation and streak statistics.") + "," +
         e("drums", "Драм-машина", "Drum machine", "0.9.2", "Шестнадцать шагов, восемь дорожек.", "Sixteen steps, eight tracks.") + "," +
         e("pomodoro", "Помидор", "Pomodoro", "1.0.0", "Таймер работы и отдыха с будильником.", "Work and rest timer with an alarm.") + "," +
         e("tuner", "Тюнер", "Tuner", "1.2.0", "Хроматический тюнер по микрофону.", "Chromatic tuner using the microphone.") + "]}";
}

// a full catalog with categories (same data as tools/build-catalog.sh), sizes made up
static std::string fullCatalogJson() {
  static const char* M[][6] = {
    {"carve", "CARVE", "CARVE", "Сноуборд в ритм", "Snowboard on the beat", "games"},
    {"casino", "Казино", "Casino", "7 игр на игровые деньги", "7 games, play money", "luck"},
    {"cruise", "Круиз", "Cruise", "Гонка по трассе на время", "Time-trial road race", "games"},
    {"coinflip", "Монетка", "Coin flip", "Монета, да/нет, кубики", "Coin, yes/no, dice", "luck"},
    {"days", "Дни", "Days", "Сколько дней без / до", "Days without / until", "time"},
    {"dictaphone", "Диктофон", "Dictaphone", "Запись WAV на SD", "WAV recording to SD", "tools"},
    {"drift", "Дрифт", "Drift", "Дрифт на очки, вид сверху", "Top-down drift for points", "games"},
    {"dino", "Динозавр", "Dino", "Бесконечный бег", "Endless runner", "games"},
    {"dungeon", "Дандж-синт", "Dungeon synth", "Мрачный FM-синтезатор", "Dark FM synth", "music"},
    {"drone", "Дроны и шумы", "Drones & Noise", "Шумы, дрон, таймер сна", "Noise, drone, sleep timer", "music"},
    {"drums", "Барабаны", "Drums", "Драм-машина", "Drum machine", "music"},
    {"frogfarm", "Ферма лягушек", "Frog farm", "Сливай лягушек, копи монеты", "Merge frogs, earn coins", "games"},
    {"morse", "Морзе", "Morse", "Чат азбукой Морзе", "Morse chat", "tools"},
    {"onebutton", "Одна кнопка", "One button", "8 игр на одной кнопке", "8 games on one button", "games"},
    {"pager", "Пейджер", "Pager", "Оповещения с компьютера", "Alerts from your computer", "tools"},
    {"pomodoro", "Помидор", "Pomodoro", "Таймер работы и отдыха", "Work and rest timer", "time"},
    {"puzzles", "Головоломки", "Puzzles", "12 уровней головоломок", "12 puzzle levels", "learn"},
    {"rhythm", "Ритм", "Rhythm", "Ноты на 4 дорожках, A S D F", "Notes on 4 lanes, A S D F", "games"},
    {"signer", "Подпись", "Signer", "Подпись запросов кнопкой", "Signs requests with a button", "tools"},
    {"sleep-noise", "Ночной шум", "Sleep noise", "Журнал шума за ночь", "Night noise log", "tools"},
    {"skate", "Трюки на скейте", "Skate", "Трюки и грайнды на скейте", "Skateboard tricks and grinds", "games"},
    {"slots", "Слоты", "Slots", "Автомат, игровые деньги", "Slot machine, play money", "luck"},
    {"study", "Учёба", "Study", "Игры для учёбы", "Learning games", "learn"},
    {"synth", "Синтезатор", "Synth", "Каждая клавиша - нота", "Every key is a note", "music"},
    {"tapper", "Тапалка", "Tapper", "Кликер: тап любой клавишей", "Clicker: tap any key", "games"},
    {"card-critter", "Питомец", "Card Critter", "Растёт от мини-игр", "Raise it with mini-games", "games"},
    {"tuner", "Тюнер", "Tuner", "Тюнер и метроном", "Tuner and metronome", "music"},
    {"worldclock", "Мировое время", "World clock", "Время в 4-6 городах", "Time in 4-6 cities", "time"},
  };
  std::string sha(64, 'a'), sg(128, 'b'), o = "{\"schema\":1,\"categories\":[{\"id\":\"games\",\"name\":{\"ru\":\"Игры\",\"en\":\"Games\"}},"
    "{\"id\":\"luck\",\"name\":{\"ru\":\"Азарт и случай\",\"en\":\"Luck & chance\"}},{\"id\":\"learn\",\"name\":{\"ru\":\"Учёба и мозг\",\"en\":\"Learning\"}},"
    "{\"id\":\"music\",\"name\":{\"ru\":\"Музыка и звук\",\"en\":\"Music & sound\"}},{\"id\":\"time\",\"name\":{\"ru\":\"Время\",\"en\":\"Time\"}},"
    "{\"id\":\"tools\",\"name\":{\"ru\":\"Утилиты\",\"en\":\"Tools\"}}],\"apps\":[";
  int n = 0;
  for (auto& m : M) {
    if (n) o += ",";
    o += std::string("{\"id\":\"") + m[0] + "\",\"name\":{\"ru\":\"" + m[1] + "\",\"en\":\"" + m[2] + "\"},\"desc\":{\"ru\":\"" + m[3] + "\",\"en\":\"" + m[4] +
         "\"},\"version\":\"" + (std::string(m[0]) == "coinflip" || std::string(m[0]) == "drums" ? "1.1.0" : "1.0.0") + "\",\"size\":" + std::to_string(600000 + (n * 37) % 11 * 61000) +
         ",\"sha256\":\"" + sha + "\",\"sig\":\"" + sg + "\",\"cat\":\"" + m[5] + "\"}";
    n++;
  }
  return o + "]}";
}
// the same catalog with a newer launcher in it
static std::string withLauncher() {
  std::string c = fullCatalogJson(); c.pop_back();
  return c + ",\"launcher\":{\"version\":\"1.2.0\",\"size\":1236096,\"sha256\":\"" + std::string(64, 'a') + "\",\"sig\":\"" + std::string(128, 'b') + "\"}}";
}
static App lupd(int lang) { App a = make(lang); a.sdFree = 3328599654LL; a.runVersion = "1.1.0"; a.onCatalog(true, withLauncher(), ""); return a; }
// the card from make() + the catalog above, free space 3.1 GB
static App full(int lang) { App a = make(lang); a.sdFree = 3328599654LL; a.onCatalog(true, fullCatalogJson(), ""); return a; }

int main() {
  { Rec g; App a = make(0); a.draw(g); emit("list-ru", g); }
  { Rec g; App a = make(1); a.sel = 1; a.draw(g); emit("list-en", g); }
  { Rec g; App a = make(0); a.sel = 5; a.top = 1; a.draw(g); emit("list-unsigned", g); }
  { Rec g; App a = make(0); a.showMsg(true, "Запуск отклонён", verdictText(V_NO_SIG, 0), App::LIST); a.draw(g); emit("refused-ru", g); }
  { Rec g; App a = make(1); a.showMsg(true, "Launch refused", verdictText(V_BAD_SIG, 1), App::LIST); a.draw(g); emit("refused-en", g); }
  { Rec g; App a = make(0); a.busy("Запуск", "Монетка и кубики", 0); a.progress(62, "Запись в память..."); a.draw(g); emit("launching", g); }
  { Rec g; App a = make(0); a.onScan(nets()); a.draw(g); emit("wifi-list", g); }
  { Rec g; App a = make(1); a.onScan(nets()); a.ssid = "HomeNet"; a.scr = App::PASS; a.pass = "hunter22"; a.draw(g); emit("password-en", g); }
  { Rec g; App a = make(0); a.onCatalog(true, catalogJson(), ""); a.draw(g); emit("catalog-ru", g); }
  { Rec g; App a = make(1); a.onCatalog(true, catalogJson(), ""); a.catSel = 2; a.draw(g); emit("catalog-en", g); }
  { Rec g; App a = make(0); a.busy("Загрузка", "Монетка и кубики", 0); a.progress(37, "236 / 637 KB"); a.draw(g); emit("download", g); }
  { Rec g; App a = make(0); a.apps.clear(); a.draw(g); emit("empty", g); }
  { Rec g; App a = make(0); a.scr = App::SETTINGS; a.volLevel = 7; a.micLevel = 6; a.savedSsid = "HomeNet"; a.draw(g); emit("settings-ru", g); }
  { Rec g; App a = make(1); a.scr = App::SETTINGS; a.setSel = App::S_WIFI; a.volLevel = 8; a.micLevel = 2; a.draw(g); emit("settings-en", g); }
  { Rec g; App a = make(0); a.draw(g); emit("main-122", g); }
  { Rec g; App a = make(0); a.scr = App::SETTINGS; a.setSel = App::S_LAUNCHER; a.volLevel = 7; a.micLevel = 6; a.savedSsid = "HomeNet"; a.draw(g); emit("settings-122", g); }
  { Rec g; App a = make(1); a.scr = App::SETTINGS; a.setSel = App::S_LAUNCHER; a.volLevel = 8; a.micLevel = 2; a.savedSsid = "HomeNet"; a.draw(g); emit("settings-122-en", g); }
  // catalog by category, app card, install a category / everything, summary
  { Rec g; App a = full(0); a.draw(g); emit("cat-cats-ru", g); }
  { Rec g; App a = full(1); a.cSel = 3; a.draw(g); emit("cat-cats-en", g); }
  { Rec g; App a = full(0); a.openCategory(0); a.catSel = 2; a.draw(g); emit("cat-games-ru", g); }
  { Rec g; App a = full(1); a.openCategory(3); a.catSel = 1; a.draw(g); emit("cat-music-en", g); }
  { Rec g; App a = full(0); a.openCategory(3); a.catSel = 1; a.scr = App::CARD; a.draw(g); emit("cat-card-ru", g); }
  { Rec g; App a = full(1); a.openCategory(1); a.catSel = 0; a.scr = App::CARD; a.draw(g); emit("cat-card-en", g); }
  { Rec g; App a = full(0); a.update([] { Input i; i.text = "a"; return i; }()); a.draw(g); emit("cat-confirm-all-ru", g); }
  { Rec g; App a = full(1); a.sdFree = 5200000; a.openCategory(0); a.update([] { Input i; i.text = "c"; return i; }()); a.draw(g); emit("cat-confirm-nospace-en", g); }
  { Rec g; App a = full(0); a.update([] { Input i; i.text = "a"; return i; }()); a.startBatch();
    for (int k = 0; k < 11; k++) { a.act = A_NONE; a.onDownload(k != 4, k == 4 ? "HTTP 404" : ""); }
    a.progress(58, "372 / 641 KB"); a.draw(g); emit("cat-all-progress-ru", g); }
  { Rec g; App a = full(1); a.update([] { Input i; i.text = "a"; return i; }()); a.startBatch();
    for (int k = 0; k < 6; k++) { a.act = A_NONE; a.onDownload(true, ""); }
    a.batch.cancel = true; a.progress(21, "130 / 610 KB"); a.draw(g); emit("cat-all-progress-stop-en", g); }
  { Rec g; App a = full(0); a.update([] { Input i; i.text = "a"; return i; }()); a.startBatch(); int n = (int)a.queue.size() + 1;
    for (int k = 0; k < n; k++) { a.act = A_NONE; a.onDownload(k != 4 && k != 9, k == 4 ? "HTTP 404" : k == 9 ? "Подпись не подходит: файл изменён." : ""); }
    a.draw(g); emit("cat-summary-ru", g); }
  { Rec g; App a = full(1); a.openCategory(3); a.update([] { Input i; i.text = "c"; return i; }()); a.startBatch(); int n = (int)a.queue.size() + 1;
    for (int k = 0; k < n; k++) { a.act = A_NONE; a.onDownload(true, ""); }
    a.draw(g); emit("cat-summary-en", g); }
  // launcher self-update
  { Rec g; App a = lupd(0); a.draw(g); emit("lupd-cats-ru", g); }
  { Rec g; App a = lupd(1); a.draw(g); emit("lupd-cats-en", g); }
  { Rec g; App a = lupd(0); a.leaveUpdater(); a.act = A_NONE; a.scr = App::SETTINGS; a.setSel = App::S_LAUNCHER; a.savedSsid = "HomeNet"; a.draw(g); emit("lupd-settings-ru", g); }
  { Rec g; App a = lupd(0); a.update([] { Input i; i.ok = true; return i; }()); a.draw(g); emit("lupd-confirm-ru", g); }
  { Rec g; App a = lupd(1); a.update([] { Input i; i.ok = true; return i; }()); a.draw(g); emit("lupd-confirm-en", g); }
  { Rec g; App a = lupd(0); a.update([] { Input i; i.ok = true; return i; }()); a.update([] { Input i; i.ok = true; return i; }());
    a.progress(46, "Загрузка 46%"); a.draw(g); emit("lupd-download-ru", g); }
  { Rec g; App a = make(0); a.runVersion = "1.1.0"; LauncherInfo li; li.version = "1.2.0"; li.size = 1236096; a.onBootOffer(li); a.draw(g); emit("boot-offer-ru", g); }
  { Rec g; App a = make(1); a.runVersion = "1.1.0"; LauncherInfo li; li.version = "1.2.0"; li.size = 1236096; a.onBootOffer(li); a.draw(g); emit("boot-offer-en", g); }
  { Rec g; App a = make(0); a.busy("Лаунчер", "Проверка обновлений..."); a.draw(g); emit("boot-check-ru", g); }
  { Rec g; App a = make(0); a.copierScreen("1.2.0", 63, PW_WRITE); a.draw(g); emit("lupd-copier-ru", g); }
  { Rec g; App a = make(1); a.copierScreen("1.2.0", 63, PW_WRITE); a.draw(g); emit("lupd-copier-en", g); }
  { Rec g; App a = make(0); a.runVersion = "1.2.0"; a.bootNote(N_UPDATED, "1.2.0"); a.draw(g); emit("lupd-done-ru", g); }
  { Rec g; App a = lupd(0); a.update([] { Input i; i.ok = true; return i; }()); a.onLauncherUpdate(UE_NET); a.draw(g); emit("lupd-failed-ru", g); }
  printf("[%s]\n", scenes.c_str());
}
