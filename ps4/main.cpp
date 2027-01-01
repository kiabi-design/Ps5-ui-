#include <sstream>
#include <xmmintrin.h>
#include <emmintrin.h>
#include <orbis/Sysmodule.h>
#include <orbis/SystemService.h>
#include <orbis/Pad.h>
#include "graphics.h"
#include "menu.h"
#include "extra.h"
#include "details.h"
#include "battery.h"
#include "dash.h"
#include "sfx.h"
#include "theme.h"
#include "folders.h"
#include "import.h"
#include "newgames.h"
#include "library.h"
#define HOME_LIMIT "/user/data/ifps5_limit" // present: the home row is limited
#define HOME_TILES 12                       // the library tile is not counted
#include "patches.h"
#include "hen.h"
#include "clock.h"
#include "update.h"
#include "notes.h"
#include "downloads.h"
#include "sysnotes.h"
#include "applist.h"
static void listedTitles(std::vector<std::pair<std::string, std::string>> &out) {
    pthread_mutex_lock(&trophyLock); // SQLite is used by one thread at a time
    applist::read(out);
    pthread_mutex_unlock(&trophyLock);
}
#include "updatepage.h"
#include "favorites.h"
#include "pads.h"
#include "autorun.h"
#include "playtime.h"
#include "iconpage.h"

std::stringstream debugLogStream; // used by the SDK graphics code

static void die(const char *msg) {
    sceKernelDebugOutText(0, msg);
    for (;;) sceKernelUsleep(1000000);
}

// what the app has done since it started, for FTP: /data/orbita/app.log
static void step(const char *what) {
    static uint64_t from = sceKernelGetProcessTime();
    mkdir("/user/data/orbita", 0777);
    FILE *f = fopen("/user/data/orbita/app.log", "a");
    if (!f) return;
    if (ftell(f) > 20000) f = freopen("/user/data/orbita/app.log", "w", f);
    if (!f) return;
    fprintf(f, "%lld +%llus %s\n", (long long)::time(0), (unsigned long long)((sceKernelGetProcessTime() - from) / 1000000), what);
    fflush(f), fsync(fileno(f)), fclose(f);
}

// pinning sleeps, remounts and copies, so it runs beside the screen
struct PinJob {
    std::atomic<int> state{0}; // 0 idle, 1 working, 2 done
    static void *work(void *arg) {
        ensurePin();
        ((PinJob *)arg)->state = 2;
        return 0;
    }
    void start() {
        if (state == 1) return;
        state = 1;
        if (!spawn(work, this)) work(this);
    }
};

// menu actions
enum Act { CANCEL, CLOSE_APP, INFO, RENAME, DELETE, DELETE_YES, NEW_FOLDER, PICK, RENAME_FOLDER, DELETE_FOLDER, DELETE_FOLDER_YES,
           TAKE_OUT, FAVORITE, UNFAVORITE, PATCHES, REDIRECT, PS4_SETTINGS, REST, OFF, RESTART, OFF_YES, RESTART_YES, SOUND, THEMES, AUTOSTART, IMPORT_FOLDERS, APP_SETTINGS, LIMIT, ICONS, UPDATE };
typedef std::vector<std::pair<std::string, Act>> Menu;

static bool isFolder(const std::string &id) { return !id.compare(0, 2, "F:"); }
static std::string cleanName(std::string s) { // names are stored one per line, tab separated
    for (auto &c : s)
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

int main() {
    initLanguage();
    if (sceSysmoduleLoadModule(ORBIS_SYSMODULE_FREETYPE_OL) < 0) die("freetype\n");
    Scene2D *scene = new Scene2D(1920, 1080, 4);
    if (!scene->Init(0x4000000, 2)) die("video\n");
    FT_Face face;
    if (!scene->InitFont(&face, "/app0/assets/fonts/default.ttf", 32)) die("font\n");
    sceUserServiceInitialize(0);
    int user = 0;
    sceUserServiceGetInitialUser(&user);
    scePadInit();
    static Pads pads; // every signed-in user's controller
    pads.refresh(user);
    pads.active = user;

    sceSysmoduleLoadModule(ORBIS_SYSMODULE_IME_DIALOG);
    std::vector<ui::Game> all, games; // everything installed / the tiles on screen
    std::set<std::string> apps;       // ids in "all" that are apps, not games
    std::vector<Folder> folders;     // read after the jailbreak: /user is closed until then
    Favorites favorites;     // shown on the arc (focus 12)
    static IconPage icons;
    std::vector<int> counts;          // per tile: -1, or the number of items in a folder
    bool firstCheck = true;           // no list of open titles has been compared yet
    int tab = 0, opened = -1;         // index of the open folder
    bool limited = false;             // the home row shows HOME_TILES at most
    sceCommonDialogInitialize();
    webtheme::preload("/app0/assets/");
    batt::load("/app0/assets/battery/");
    art::load("/app0/assets/trophies/"); // before the jailbreak changes what /app0 means
    notes::cup = art::draw;
    sfx::start("/app0/assets/sounds/");
    bool root = jailbreak();
    if (root) consoleLanguage(); // before titles and menus are read
    if (root) sfx::loadSetting();
    if (root) icons.load();
    if (root) step("start: access ok");
    std::set<std::string> running, found; // open apps; "found" is the check in progress
    std::map<std::string, int> open;
    size_t checking = 0;
    bool scanning = false;
    uint64_t checked = 0;
    if (root) lncReady();
    if (root) {
        moreTitles = listedTitles;
        all = loadGames(apps);
        folders = loadFolders();
        limited = access(HOME_LIMIT, F_OK) == 0;
        favorites = loadFavorites();
        applyNames(all);
        notes::load();
        sysnotes::refresh(user); // no other thread uses SQLite yet
        if (!applist::problem.empty())
            notes::add(notes::OTHER, tr("Disc and external games may be missing", "Игры с диска и внешнего диска могут не показаться"), applist::problem);
        std::vector<std::string> added;
        noteNew(all, externalPresent(), &added);
        for (auto &name : sysnotes::works ? std::vector<std::string>() : added) notes::add(notes::INSTALLED, name, tr("Installed, ready to play", "Установлено, можно играть"));
        sortRecent(all);
    }
    const char *hen = activeHen();
    ui::logo = henLogo(hen);
    bool redirect = root && access(FLAG, F_OK) == 0;
    std::string status = !root ? tr("Jailbreak failed: enable GoldHEN and restart the app",
                                    "Нет доступа: включите GoldHEN и перезапустите приложение")
                               : "";
    int page = 0; // 0 home, 1 information, 2 trophies, 3 all games, 4 one game from that list, 5 theme, 6 library, 7 update, 8 icons
    int libRow = 0, libTop = 0;
    Details libDetails;
    ui::Game libGame = {"", "", "", 0};
    bool menuAtDots = false, connected = false;
    int padCount = 0;
    static TotalsLoader totalsLoader;
    Totals totals;
    bool totalsReady = false;
    float dash = 0; // widgets: 0 hidden, 1 in place; focus 11
    int back = 9;   // where "up" returns from the widgets
    float favUp = 0, favPos = 0, favSpeed = 0; // arc: 0 hidden, 1 in place; what is in the middle
    int favSel = 0, favBack = 0;               // favSel only grows or shrinks: the row is a wheel
    std::map<std::string, Details> cache;
    static DetailsLoader loader;
    static UpdateCheck update;
    std::string updateInfo; // line in the settings menu
    uint64_t updateAt = 0;  // when to ask GitHub next
    static UpdateDownload download;
    UpdateView release;
    int notesScroll = 0, downloadWas = 0, percentWas = 0;
    std::string offered; // the version the pop-up was already shown for, once per start
    bool offer = false;  // the pop-up waits for, or is on, the home screen
    int offerScroll = 0;
    bool patching = false; // GoldHEN patch menu
    std::vector<Patch> patches;
    int patchRow = 0;
    ui::Game patchGame = {"", "", "", 0};
    std::string patchVersion, patchError;
    std::string shownId;
    int fade = 0;
    int scroll = 0;
    const Details noDetails;
    std::string detailsId;   // the title on the information or trophy page
    int detailsFrom = 0;     // the page to return to from it: home or the library
    std::string cardId;      // whose card texts are in card1 and card2
    std::string card1, card2;
    int percent = -1;
    static PinJob pin;
    static InstallScan installs;
    static ThemeJob themeJob;
    static iconfiles::Job iconJob;
    uint64_t touched = 0;    // last time a button was held
    int focus = 0, item = -1; // item >= 0: menu is open
    Menu rows;
    bool powerMenu = false;
    std::string target;       // id of the tile the menu was opened for
    bool picking = false;     // folder contents screen
    std::set<std::string> chosen;
    int pickFolder = -1, pickRow = 0, pickTop = 0;
    if (root) step("games loaded; PS button next");
    if (root) pin.start(); // on by default; the daemon does not survive a reboot
    if (root) step("PS button done");
    redirect = root && access(FLAG, F_OK) == 0;
    bool autostart = root && access(AUTOSTART_OFF, F_OK) != 0; // open Orbita when the HEN has loaded
    auto setUpAutostart = [&] {
        bool fresh = false;
        if (!installAutostart(fresh))
            status = tr("Autostart could not be set up", "Не удалось настроить автозапуск");
        else if (fresh)
            notify(tr("Autostart added. Keep AutoRun switched on in the HEN settings",
                      "Автозапуск добавлен. Включите AutoRun в настройках HEN"));
    };
    if (root) { // the payload needs these before it can open anything
        char place[240], line[280];
        bool saved = saveLncPlace(place, sizeof(place));
        snprintf(line, sizeof(line), "LncUtil %s: %s", saved ? "saved" : "NOT saved", place);
        step(line);
        if (!saved) unlink(LNC_FILE);
    }
    if (root) setUpAutostart(); // also brings the pin back after a reboot
    if (root) step("autostart set up; screen next");
    uint64_t started = sceKernelGetProcessTime();
    int alive = 0; // marks written so far
    time_t clockSeen = ::time(0), pinAt = 0; // to notice rest mode
    unlink(GO_HOME);                         // left over from before
    alignas(16) static uint32_t fb[ui::W * ui::H];
    static uint32_t base[ui::W * ui::H];
    static Wallpaper wall;
    std::string loaded; // id of the wallpaper on screen
    static Gallery gallery;
    if (root) useTheme(THEME_FILE), webtheme::restore();
    ui::compose(base, 0);
    int sel = 0, frame = 0, dirty = 2;
    float pos = 0, speed = 0;
    static Library lib;
    std::vector<uint32_t *> folderIcons;
    // rebuild the row of tiles, keeping "keep" selected when it is still there
    auto rebuild = [&](const std::string &keep) {
        lib.changed(), cardId.clear();
        for (auto *p : folderIcons) free(p);
        folderIcons.clear(), games.clear(), counts.clear();
        std::set<std::string> installed;
        for (auto &g : all) installed.insert(g.id);
        std::vector<bool> placed(folders.size(), false);
        auto addFolder = [&](int i) {
            int n = 0;
            for (auto &id : folders[i].ids) n += installed.count(id);
            folderIcons.push_back(folderIcon(folders[i], all));
            games.push_back({"F:" + std::to_string(i), folders[i].name, "", folderIcons.back()});
            counts.push_back(n);
            placed[i] = true;
        };
        for (auto &g : all) { // "all" is newest first: a folder stands where its newest item would
            if (opened >= 0) {
                if (folders[opened].ids.count(g.id)) games.push_back(g), counts.push_back(-1);
                continue;
            }
            int in = folderOf(folders, g.id);
            if (in >= 0) {
                if (!placed[in]) addFolder(in); // on both tabs
            } else if ((apps.count(g.id) != 0) == (tab == 1)) games.push_back(g), counts.push_back(-1);
        }
        if (opened < 0) // empty folders go to the end
            for (int i = 0; i < (int)folders.size(); i++)
                if (!placed[i]) addFolder(i);
        if (opened < 0 && limited) { // every folder stays, the newest titles fill the rest
            int room = HOME_TILES;
            for (int c : counts) room -= c >= 0;
            int kept = 0;
            for (int i = 0; i < (int)games.size(); i++)
                if (counts[i] >= 0 || room-- > 0) games[kept] = games[i], counts[kept] = counts[i], kept++;
            games.resize(kept), counts.resize(kept);
        }
        if (opened < 0) // the library is always last
            games.push_back({LIB_ID, tr("Library", "Библиотека"), "", libraryIcon()}), counts.push_back(all.size());
        sel = 0;
        for (int i = 0; i < (int)games.size(); i++)
            if (games[i].id == keep) sel = i;
        pos = sel, speed = 0, loaded = "", shownId = "", fade = 0, dirty = 2;
        if (games.empty()) ui::compose(base, 0);
        if (games.empty() && focus != 12 && (focus == 1 || focus >= 8)) focus = 0;
        if (!games.empty() && counts[sel] >= 0 && (focus == 9 || focus == 10)) focus = 0;
    };
    auto present = [&] { scene->SubmitFlip(frame); scene->FrameWait(frame); scene->FrameBufferSwap(); frame++; };
    auto save = [&] { if (!saveFolders(folders)) status = tr("Could not save folders", "Не удалось сохранить папки"); };
    auto saveFav = [&] { if (!saveFavorites(favorites)) status = tr("Could not save favourites", "Не удалось сохранить избранное"); };
    // what stands in the middle of the arc, or NULL
    auto favorite = [&]() -> const ui::Game * {
        int middle;
        auto row = favoriteRow(favorites, all, middle);
        return row.empty() ? 0 : row[favoriteAt(favSel, row.size())];
    };
    auto favoriteMiddle = [&] { // the first one added goes to the middle
        int middle;
        favoriteRow(favorites, all, middle);
        favSel = middle, favPos = middle, favSpeed = 0;
    };
    // starts or resumes a title; false when another game is open or the system refuses
    auto start = [&](const std::string &id, bool fromLibrary = false) {
        std::string other_game; // only one game can be open at a time
        if (!apps.count(id))
            for (auto &g : all)
                if (g.id != id && !apps.count(g.id) && running.count(g.id)) other_game = g.name;
        const std::string before = lastRecent();
        // written first: the system may close this app before launch() returns
        if (other_game.empty()) remember(id);
        int r = other_game.empty() ? launch(id.c_str()) : 0;
        if (!other_game.empty())
            status = tr("First close ", "Сначала закройте ") + other_game +
                     tr(" (Options > Close app)", " (Options > Закрыть приложение)");
        else if (r < 0 && (unsigned)r != 0x8094000c) {
            if (!before.empty()) remember(before); // nothing was started
            notify(tr("Launch error", "Ошибка запуска"), r),
                status = tr("Could not start: see the pop-up code", "Не удалось запустить: код во всплывающем окне");
        } else { // move it to the front of the home row
            const std::string keep = games.empty() ? "" : games[sel].id;
            sortRecent(all);
            // "all" has a new order, so a check in progress would skip titles
            scanning = false, checked = 0, running.insert(id), status = "";
            if (fromLibrary) { // open the home screen on its section, with it first
                tab = apps.count(id) ? 1 : 0, page = 0, focus = 0, opened = -1;
                ui::compose(base, 0);
                rebuild(id);
            } else {
                rebuild(id);
                if (!games.empty() && games[sel].id != id) rebuild(keep); // it is on another tab or in a folder
            }
            return true;
        }
        return false;
    };
    auto startPicker = [&](int folder) {
        picking = true, pickFolder = folder, chosen = folders[folder].ids, pickRow = pickTop = 0, dirty = 2;
    };
    rebuild("");
    unsigned prev = 0;
    sceSystemServiceHideSplashScreen();
    // spring animation, independent of the frame rate
    uint64_t last = sceKernelGetProcessTime(), moved = last;
    for (;;) {
        uint64_t time = sceKernelGetProcessTime();
        float dt = (time - last) / 1000000.f;
        if (root && alive < 3 && time - started > (alive == 0 ? 1000000u : alive == 1 ? 10000000u : 30000000u))
            step(alive == 0 ? "screen is running" : alive == 1 ? "running 10 s" : "running 30 s"), alive++;
        last = time;
        if (dt > 0.05f) dt = 0.05f;
        if (readClock(ui::clockTime, ui::clockDate)) dirty = 2;
        time_t seconds = ::time(0);
        if (seconds - clockSeen > 5) { // just woke up or came back from a game
            pinAt = seconds + 8, pads.reset(); // give the daemon time to recover
            trophyGen++, cache.clear(), cardId.clear(), dirty = 2;
        }
        clockSeen = seconds;
        if (pinAt && seconds >= pinAt) {
            pinAt = 0;
            if (root) pin.start();
        }
        if (pin.state == 2) {
            pin.state = 0, redirect = access(FLAG, F_OK) == 0, dirty = 2;
        }
        if (root && access(GO_HOME, F_OK) == 0) { // PS pressed here: back to the first title
            unlink(GO_HOME);
            if (page == 5) gallery.close();
            if (notes::open) notes::close();
            page = 0, item = -1, picking = patching = false, status = "";
            if (opened >= 0) opened = -1, rebuild("");
            focus = 0, sel = 0, dirty = 2; // the newest tile, folder or not
        }
        if (root) playFront(); // the daemon does not count play time meanwhile
        pads.refresh(user); // a second controller can sign in at any moment
        {
            OrbisPadData d = pads.read();
            if (pads.count != padCount) padCount = pads.count, dirty = 2;
            batt::pads = padCount;
            for (int i = 0; i < 2; i++) batt::users[i] = i < padCount ? pads.who[i] : -1;
            {   // start reading once there is access; redraw only on a change or a blink
                static bool reading = false;
                static unsigned seen = 0;
                static int phase = 0;
                if (root && !reading) reading = true, batt::listener = downloads::feed, batt::start(), downloads::start();
                const unsigned now = batt::changes;
                const int flash = batt::blink(sceKernelGetProcessTime());
                if (now != seen || flash != phase) seen = now, phase = flash, dirty = 2;
            }
            // left stick works like the d-pad (dominant direction only)
            int sx = d.leftStick.x - 128, sy = d.leftStick.y - 128;
            if (d.connected && abs(sx) > 70 && abs(sx) >= abs(sy))
                d.buttons |= sx < 0 ? ORBIS_PAD_BUTTON_LEFT : ORBIS_PAD_BUTTON_RIGHT;
            else if (d.connected && abs(sy) > 70)
                d.buttons |= sy < 0 ? ORBIS_PAD_BUTTON_UP : ORBIS_PAD_BUTTON_DOWN;
            if ((bool)d.connected != connected) connected = d.connected, dirty = 2;
            unsigned down = d.buttons & ~prev;
            if (d.buttons) touched = time;
            prev = d.buttons;
            // holding left/right keeps scrolling until the end of the row
            static uint64_t repeat = 0;
            unsigned arrows = picking || patching || page ? ORBIS_PAD_BUTTON_UP | ORBIS_PAD_BUTTON_DOWN : ORBIS_PAD_BUTTON_LEFT | ORBIS_PAD_BUTTON_RIGHT;
            if (page == 5 || page == 6 || page == 8) arrows = ORBIS_PAD_BUTTON_UP | ORBIS_PAD_BUTTON_DOWN | ORBIS_PAD_BUTTON_LEFT | ORBIS_PAD_BUTTON_RIGHT;
            if (offer && !page && item < 0 && !picking && !patching) arrows = ORBIS_PAD_BUTTON_UP | ORBIS_PAD_BUTTON_DOWN;
            if (notes::open) arrows = ORBIS_PAD_BUTTON_UP | ORBIS_PAD_BUTTON_DOWN;
            unsigned held = d.buttons & arrows;
            if (down & held) repeat = sceKernelGetProcessTime() + 350000;
            else if (held && sceKernelGetProcessTime() >= repeat) down |= held, repeat = sceKernelGetProcessTime() + 100000;
            const unsigned pressed = down;
            if (iconJob.state != 0) down = 0; // icon files are being written
            auto where = [&] { return std::vector<int>{focus, sel, favSel, tab, scroll, pickRow, patchRow, libRow, gallery.row, lib.cell, lib.section, lib.zone, lib.row,
                                                         icons.cursor, icons.zone, icons.row, icons.preview}; };
            const std::vector<int> wasAt = where();
            const int wasItem = item, wasFocus = focus, wasFolder = opened, wasIconMenu = icons.menu;
            const int wasScreen = picking || patching ? 1 : page == 4 ? 2 : page ? 1 : 0; // depth
            if (notes::open) { // the panel owns the pad
                if (down) dirty = 2;
                if (!notes::doomed.empty()) { // "delete?": up and down choose, X answers
                    if (down & (ORBIS_PAD_BUTTON_UP | ORBIS_PAD_BUTTON_DOWN)) notes::yes = !notes::yes;
                    if (down & ORBIS_PAD_BUTTON_CROSS) notes::answer(notes::yes);
                    else if (down & ORBIS_PAD_BUTTON_CIRCLE) notes::answer(false);
                } else if (notes::menu >= 0) {
                    if (down & ORBIS_PAD_BUTTON_UP) notes::moveMenu(-1);
                    if (down & ORBIS_PAD_BUTTON_DOWN) notes::moveMenu(1);
                    if (down & ORBIS_PAD_BUTTON_CROSS) notes::choose();
                    else if (down & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_OPTIONS)) notes::menu = -1;
                } else {
                    if (down & ORBIS_PAD_BUTTON_UP) notes::move(-1);
                    if (down & ORBIS_PAD_BUTTON_DOWN) notes::move(1);
                    if (down & ORBIS_PAD_BUTTON_CROSS) notes::pick();
                    if (down & ORBIS_PAD_BUTTON_SQUARE) notes::removeChosen();
                    if (down & ORBIS_PAD_BUTTON_TRIANGLE) notes::removeAll();
                    if (down & ORBIS_PAD_BUTTON_OPTIONS) notes::openMenu();
                    if (down & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_TOUCH_PAD)) notes::close();
                }
                down = 0;
            } else if ((down & ORBIS_PAD_BUTTON_TOUCH_PAD) && !page && item < 0 && !picking && !patching && !offer) {
                if (root && !pthread_mutex_trylock(&trophyLock)) sysnotes::refresh(user), pthread_mutex_unlock(&trophyLock);
                notes::show(), dirty = 2, down = 0;
            }
            if (offer && !page && item < 0 && !picking && !patching) { // the pop-up owns the pad
                if (down & ORBIS_PAD_BUTTON_CROSS) {
                    offer = false, page = 7, notesScroll = 0, dirty = 2;
                    if (download.state != 1 && download.state != 2) download.start(release.url, release.sha, release.latest);
                } else if (down & ORBIS_PAD_BUTTON_CIRCLE) offer = false, dirty = 2;
                if ((down & ORBIS_PAD_BUTTON_UP) && offerScroll > 0) offerScroll--, dirty = 2;
                if (down & ORBIS_PAD_BUTTON_DOWN) offerScroll++, dirty = 2; // limited when drawing
                down = 0;
            }
            if (picking) { // choosing what goes into a folder
                int n = all.size();
                if ((down & ORBIS_PAD_BUTTON_UP) && pickRow > 0) pickRow--, dirty = 2;
                if ((down & ORBIS_PAD_BUTTON_DOWN) && pickRow + 1 < n) pickRow++, dirty = 2;
                if (pickRow < pickTop) pickTop = pickRow;
                if (pickRow >= pickTop + 8) pickTop = pickRow - 7;
                if ((down & ORBIS_PAD_BUTTON_CROSS) && n) {
                    if (!chosen.erase(all[pickRow].id)) chosen.insert(all[pickRow].id);
                    dirty = 2;
                }
                if (down & ORBIS_PAD_BUTTON_OPTIONS) {
                    for (int i = 0; i < (int)folders.size(); i++)
                        if (i != pickFolder)
                            for (auto &id : chosen) folders[i].ids.erase(id);
                    folders[pickFolder].ids = chosen;
                    save();
                    picking = false, focus = 0, rebuild("F:" + std::to_string(pickFolder));
                }
                if (down & ORBIS_PAD_BUTTON_CIRCLE) picking = false, dirty = 2;
                down = 0;
            }
            if (patching) {
                int n = patches.size();
                if ((down & ORBIS_PAD_BUTTON_UP) && patchRow > 0) patchRow--, dirty = 2;
                if ((down & ORBIS_PAD_BUTTON_DOWN) && patchRow + 1 < n) patchRow++, dirty = 2;
                if ((down & ORBIS_PAD_BUTTON_CROSS) && n) {
                    Patch &x = patches[patchRow];
                    if (writeOn(x.file, !x.on)) {
                        x.on = !x.on, patchError = "";
                        bool on = x.on;
                        for (auto &other : patches) // entries that share one file change together
                            if (other.file == x.file) other.on = on;
                    } else patchError = tr("Could not save the setting", "Не удалось сохранить настройку");
                    dirty = 2;
                }
                if (down & ORBIS_PAD_BUTTON_CIRCLE) patching = false, dirty = 2;
                down = 0;
            }
            if (page == 8) { // icon shapes
                const IconPage::Action act = icons.input(down);
                if (act == IconPage::LEAVE) page = 0;
                else if (act == IconPage::APPLY_ORBITA || act == IconPage::APPLY_ALL) {
                    ui::iconStyle = icons.preview;
                    if (act == IconPage::APPLY_ALL) {
                        icons.system = icons.preview;
                        std::vector<std::string> metas = {ICON_META APP_ID}; // Orbita's own tile too
                        for (auto &g : all)
                            if (g.icon) metas.push_back(g.meta);
                        iconJob.start(icons.system, metas);
                    } else icons.status = tr("Applied in Orbita", "Применено в Orbita");
                    if (!icons.save()) icons.status = tr("Could not save the setting", "Не удалось сохранить настройку");
                } else if (act == IconPage::RESET) {
                    ui::iconStyle = icons.preview = -1;
                    icons.save();
                    iconJob.start(-1, {}); // the PS4 menu is noted as usual when every file is back
                }
                if (down) dirty = 2;
                down = 0;
            }
            if (page == 5) { // theme pictures and custom themes
                if (down & (ORBIS_PAD_BUTTON_L1 | ORBIS_PAD_BUTTON_R1)) {
                    const int to = down & ORBIS_PAD_BUTTON_R1 ? 1 : 0;
                    if (to != gallery.section) gallery.section = to, dirty = 2;
                }
                if (gallery.section) { // cards: the usual look and the custom themes
                    const int was = gallery.custom;
                    if ((down & ORBIS_PAD_BUTTON_LEFT) && gallery.custom > 0) gallery.custom--;
                    if ((down & ORBIS_PAD_BUTTON_RIGHT) && gallery.custom < webtheme::THEMES) gallery.custom++;
                    if (was != gallery.custom) dirty = 2;
                    if ((down & ORBIS_PAD_BUTTON_CROSS) && wall.state == 0) { // no background is being made right now
                        if (webtheme::set(gallery.custom)) {
                            loaded = "", wall.forget();
                            ui::compose(base, 0);
                            if (gallery.custom) page = 0, focus = 0, gallery.close();
                        } else notify(tr("The theme cannot be loaded", "Не удалось загрузить тему"));
                        dirty = 2;
                    }
                    down &= ORBIS_PAD_BUTTON_CIRCLE;
                }
                int at = gallery.row;
                if (down & ORBIS_PAD_BUTTON_LEFT) gallery.move(-1);
                if (down & ORBIS_PAD_BUTTON_RIGHT) gallery.move(1);
                if (down & ORBIS_PAD_BUTTON_UP) gallery.move(-4);
                if (down & ORBIS_PAD_BUTTON_DOWN) gallery.move(4);
                if (at != gallery.row) dirty = 2;
                if ((down & ORBIS_PAD_BUTTON_CROSS) && themeJob.state == 0) {
                    webtheme::set(0); // a picture replaces a custom theme
                    themeJob.start(gallery.files[gallery.row]);
                    dirty = 2;
                }
                if (down & ORBIS_PAD_BUTTON_CIRCLE) page = 0, gallery.close(), dirty = 2;
                down = 0;
            }
            if (page == 6 && item < 0 && !patching && (down & ORBIS_PAD_BUTTON_OPTIONS)) { // menu of one title
                if (const ui::Game *g = lib.selected(all, apps)) {
                    target = g->id, rows.clear(), item = 0, dirty = 2, powerMenu = false, status = "";
                    auto add = [&](const char *label, Act a) { rows.push_back({label, a}); };
                    if (!apps.count(target)) add("\xe2\x98\x85 GoldHEN Patch Menu \xe2\x98\x85", PATCHES); // games only
                    if (sceLncUtilGetAppId(target.c_str()) > 0 || systemApps().count(target))
                        add(tr("Close app", "Закрыть приложение"), CLOSE_APP);
                    add(tr("Information", "Сведения"), INFO);
                    add(tr("Rename", "Переименовать"), RENAME);
                    if (std::find(favorites.begin(), favorites.end(), target) != favorites.end())
                        add(tr("Remove from favourites", "Убрать из избранного"), UNFAVORITE);
                    else add(tr("Add to favourites", "Добавить в избранное"), FAVORITE);
                    add(tr("Delete", "Удалить"), DELETE);
                    add(tr("Cancel", "Отмена"), CANCEL);
                }
                down = 0;
            }
            if (page == 6 && item < 0) { // library; an open menu takes the buttons
                bool close = false;
                std::string id = down ? lib.input(down, all, apps, close) : "";
                if (close) page = 0;
                if (!id.empty()) status = "", start(id, true), lib.cell = lib.top = 0;
                if (down) dirty = 2;
                down = 0;
            }
            if (page == 3) { // every game with trophies
                int n = totals.sets.size();
                if ((down & ORBIS_PAD_BUTTON_UP) && libRow > 0) libRow--, dirty = 2;
                if ((down & ORBIS_PAD_BUTTON_DOWN) && libRow + 1 < n) libRow++, dirty = 2;
                if (libRow >= n) libRow = n ? n - 1 : 0;
                if (libRow < libTop) libTop = libRow;
                if (libRow >= libTop + 7) libTop = libRow - 6;
                if ((down & ORBIS_PAD_BUTTON_CROSS) && n) {
                    const TrophySet &set = totals.sets[libRow];
                    libDetails.trophies = set.trophies;
                    libGame = {set.game.empty() ? set.np : set.game, set.name, "", 0};
                    for (auto &g : all)
                        if (g.id == set.game) libGame.icon = g.icon;
                    page = 4, scroll = 0, dirty = 2;
                }
                if (down & ORBIS_PAD_BUTTON_CIRCLE) page = 0, dirty = 2;
                down = 0;
            }
            if (page == 7) { // update: scroll the release text, download, leave
                if ((down & ORBIS_PAD_BUTTON_UP) && notesScroll > 0) notesScroll--, dirty = 2;
                if (down & ORBIS_PAD_BUTTON_DOWN) notesScroll++, dirty = 2; // limited when drawing
                if ((down & ORBIS_PAD_BUTTON_CROSS) && release.newer && !release.url.empty() && download.state != 1 && download.state != 2) {
                    notesScroll = 0, dirty = 2;
                    download.start(release.url, release.sha, release.latest);
                }
                if ((down & ORBIS_PAD_BUTTON_SQUARE) && download.state == 1) download.cancel = true, dirty = 2;
                if (down & ORBIS_PAD_BUTTON_CIRCLE) page = 0, dirty = 2;
                down = 0;
            }
            if (page && page != 6) { // information or trophies of one game
                int count = page == 4 ? libDetails.trophies.size()
                            : page == 2 && cache.count(detailsId) ? cache[detailsId].trophies.size() : 0;
                if ((down & ORBIS_PAD_BUTTON_UP) && scroll > 0) scroll--, dirty = 2;
                if ((down & ORBIS_PAD_BUTTON_DOWN) && scroll + 6 < count) scroll++, dirty = 2;
                if (down & ORBIS_PAD_BUTTON_CIRCLE) page = page == 4 ? 3 : detailsFrom, dirty = 2;
                down = 0;
            }
            if (item >= 0) { // menu
                int n = rows.size();
                if ((down & ORBIS_PAD_BUTTON_UP) && item > 0) item--, dirty = 2;
                if ((down & ORBIS_PAD_BUTTON_DOWN) && item + 1 < n) item++, dirty = 2;
                if (down & ORBIS_PAD_BUTTON_CIRCLE) item = -1, dirty = 2;
                if (down & ORBIS_PAD_BUTTON_CROSS) {
                    Act pick = rows[item].second;
                    sfx::play(sfx::PROMPT_ENTER); // at once: some actions open the keyboard
                    item = -1, dirty = 2;
                    int t = -1, dir = -1; // the tile and folder the menu belongs to
                    for (int i = 0; i < (int)games.size(); i++)
                        if (games[i].id == target) t = i;
                    if (isFolder(target)) dir = atoi(target.c_str() + 2);
                    const ui::Game *chosenGame = t >= 0 ? &games[t] : 0; // in the library it may have no tile
                    for (auto &g : all)
                        if (!chosenGame && g.id == target) chosenGame = &g;
                    if (pick == UPDATE) { // ask again, so edits of the release text show up
                        page = 7, notesScroll = 0, updateAt = 0;
                    } else if (pick == REST) power(POWER_REST);
                    else if (pick == OFF) {
                        rows = {{tr("No, cancel", "Нет, отмена"), CANCEL},
                                {tr("Yes, turn off the console", "Да, выключить консоль"), OFF_YES}};
                        item = 0;
                    } else if (pick == RESTART) {
                        rows = {{tr("No, cancel", "Нет, отмена"), CANCEL},
                                {tr("Yes, restart the console", "Да, перезагрузить консоль"), RESTART_YES}};
                        item = 0;
                    }
                    else if (pick == OFF_YES) power(POWER_OFF);
                    else if (pick == RESTART_YES) power(POWER_RESTART);
                    else if (pick == PS4_SETTINGS) openSettings(user);
                    else if (pick == THEMES) gallery.open(), page = 5;
                    else if (pick == ICONS) icons.open(all, folders), page = 8;
                    else if (pick == APP_SETTINGS || pick == LIMIT) {
                        if (pick == LIMIT) {
                            if (limited) unlink(HOME_LIMIT);
                            else writeText(HOME_LIMIT, "on\n");
                            limited = access(HOME_LIMIT, F_OK) == 0;
                            rebuild(games.empty() ? "" : std::string(games[sel].id));
                        }
                        rows = {{limited ? tr("Limit home screen to 12: On", "Ограничить до 12 на главном: вкл")
                                         : tr("Limit home screen to 12: Off", "Ограничить до 12 на главном: выкл"), LIMIT},
                                {tr("Icons", "Иконки"), ICONS},
                                {tr("Close", "Закрыть"), CANCEL}};
                        item = 0;
                    }
                    else if (pick == IMPORT_FOLDERS) {
                        std::set<std::string> installed;
                        for (auto &g : all) installed.insert(g.id);
                        std::vector<Folder> ps4;
                        if (!readPs4Folders(user, installed, ps4))
                            status = tr("Could not read the PS4 folders", "Не удалось прочитать папки PS4");
                        else if (ps4.empty())
                            status = tr("No PS4 folders with installed titles", "Нет папок PS4 с установленными играми");
                        else {
                            int n = mergeFolders(folders, ps4);
                            opened = -1, focus = 0, rebuild("");
                            status = std::string(tr("Folders imported: ", "Перенесено папок: ")) + std::to_string(n);
                            save(); // replaces the message if writing fails
                        }
                    }
                    else if (pick == SOUND) {
                        sfx::setEnabled(!sfx::enabled);
                        rows[1].first = sfx::enabled ? tr("Sounds: On", "Звуки: вкл") : tr("Sounds: Off", "Звуки: выкл");
                        item = 1;
                        sfx::play(sfx::PROMPT_ENTER);
                    }
                    else if (pick == AUTOSTART) {
                        autostart = !autostart;
                        if (autostart) unlink(AUTOSTART_OFF), setUpAutostart();
                        else writeText(AUTOSTART_OFF, "off\n");
                        autostart = access(AUTOSTART_OFF, F_OK) != 0;
                        rows[2].first = autostart ? tr("Open after boot: On", "Открывать после загрузки: вкл")
                                                  : tr("Open after boot: Off", "Открывать после загрузки: выкл");
                        item = 2;
                    }
                    else if (pick == REDIRECT && pin.state == 1)
                        status = tr("Please wait a moment", "Подождите немного");
                    else if (pick == REDIRECT) {
                        bool wanted = !redirect;
                        const char *result = setRedirect(wanted);
                        redirect = access(FLAG, F_OK) == 0;
                        if (redirect != wanted) notify(result);
                        rows[0].first = redirect ? tr("Pin main menu: On", "Зафиксировать главное меню: вкл")
                                                 : tr("Pin main menu: Off", "Зафиксировать главное меню: выкл");
                        item = 0;
                    } else if (pick == NEW_FOLDER) {
                        std::string name = cleanName(keyboard(pads.active, tr("Folder name", "Название папки"), present));
                        prev = ~0u; // ignore buttons still held from the keyboard
                        clockSeen = ::time(0); // typing is not rest mode
                        if (!name.empty()) {
                            folders.push_back({name, {}});
                            save();
                            opened = -1, rebuild("F:" + std::to_string(folders.size() - 1));
                            startPicker(folders.size() - 1);
                        }
                    } else if (pick == FAVORITE) {
                        int middle;
                        if ((int)favoriteRow(favorites, all, middle).size() >= FAV_MAX)
                            status = tr("Favourites are full (7 of 7): remove one first",
                                        "Избранное заполнено (7 из 7): сначала уберите что-нибудь");
                        else {
                            favorites.push_back(target), status = tr("Added to favourites", "Добавлено в избранное");
                            saveFav();
                        }
                    } else if (pick == UNFAVORITE) {
                        favorites.erase(std::remove(favorites.begin(), favorites.end(), target), favorites.end());
                        status = tr("Removed from favourites", "Убрано из избранного");
                        saveFav(), favoriteMiddle();
                    } else if (chosenGame && pick == PATCHES) {
                        patchGame = *chosenGame;
                        patchVersion = sfoGet(patchGame.meta + "/param.sfo", "APP_VER");
                        patches = loadPatches(patchGame.id, patchVersion);
                        patching = true, patchRow = 0, patchError = "";
                    } else if (pick == PICK) startPicker(opened >= 0 ? opened : dir);
                    else if (pick == RENAME_FOLDER && dir >= 0) {
                        std::string name = cleanName(keyboard(pads.active, tr("Folder name", "Название папки"), present));
                        prev = ~0u, clockSeen = ::time(0);
                        if (!name.empty()) folders[dir].name = name, save(), rebuild(target);
                    } else if (pick == DELETE_FOLDER && dir >= 0) {
                        rows = {{tr("No, keep it", "Нет, оставить"), CANCEL},
                                {tr("Yes, delete the folder", "Да, удалить папку"), DELETE_FOLDER_YES}};
                        item = 0;
                    } else if (pick == DELETE_FOLDER_YES && dir >= 0) {
                        folders.erase(folders.begin() + dir);
                        save();
                        rebuild("");
                        status = tr("Folder deleted, its contents are back on the home screen",
                                    "Папка удалена, её содержимое вернулось на главный экран");
                    } else if (pick == CLOSE_APP) closeApp(target), checked = 0, scanning = false;
                    else if (chosenGame && pick == INFO) detailsFrom = page, detailsId = target, page = 1, scroll = 0;
                    else if (pick == TAKE_OUT && opened >= 0) folders[opened].ids.erase(target), save(), rebuild("");
                    else if (chosenGame && pick == RENAME) {
                        std::string name = cleanName(keyboard(pads.active, tr("New name", "Новое название"), present));
                        FILE *f = name.empty() ? 0 : fopen(NAMES, "a");
                        if (f) {
                            fprintf(f, "%s=%s\n", target.c_str(), name.c_str()), fclose(f);
                            for (auto &g : all)
                                if (g.id == target) g.name = name;
                            rebuild(page == 6 && !games.empty() ? std::string(games[sel].id) : target);
                        }
                        prev = ~0u, clockSeen = ::time(0);
                    } else if (chosenGame && pick == DELETE) {
                        rows = {{tr("No, keep it", "Нет, оставить"), CANCEL},
                                {tr("Yes, delete ", "Да, удалить ") + ui::clip(chosenGame->name, 32), DELETE_YES}};
                        item = 0;
                    } else if (chosenGame && pick == DELETE_YES) {
                        if (uninstall(target)) {
                            for (int i = 0; i < (int)all.size(); i++)
                                if (all[i].id == target) {
                                    free(all[i].icon);
                                    all.erase(all.begin() + i);
                                    break;
                                }
                            apps.erase(target);
                            for (auto &fd : folders) fd.ids.erase(target);
                            favorites.erase(std::remove(favorites.begin(), favorites.end(), target), favorites.end());
                            saveFav();
                            save();
                            rebuild("");
                            status = tr("Deleted", "Удалено");
                        } else status = tr("Delete failed", "Не удалось удалить");
                    }
                }
                down = 0;
            }
            bool left = down & ORBIS_PAD_BUTTON_LEFT, right = down & ORBIS_PAD_BUTTON_RIGHT;
            bool up = down & ORBIS_PAD_BUTTON_UP, dn = down & ORBIS_PAD_BUTTON_DOWN;
            bool cross = down & ORBIS_PAD_BUTTON_CROSS;
            int was = focus;
            if (focus == 12) { // favourites: Options and X act on the one in the middle
                const ui::Game *fav = favorite();
                if (down & (ORBIS_PAD_BUTTON_UP | ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_TRIANGLE))
                    focus = favBack, dirty = 2;
                else if (fav && left) favSel--, dirty = 2;
                else if (fav && right) favSel++, dirty = 2;
                else if (fav && cross) start(fav->id), dirty = 2;
                else if (fav && (down & ORBIS_PAD_BUTTON_OPTIONS)) {
                    target = fav->id, rows.clear(), item = 0, dirty = 2, powerMenu = false;
                    if (sceLncUtilGetAppId(target.c_str()) > 0 || systemApps().count(target))
                        rows.push_back({tr("Close app", "Закрыть приложение"), CLOSE_APP});
                    rows.push_back({tr("Remove from favourites", "Убрать из избранного"), UNFAVORITE});
                    rows.push_back({tr("Cancel", "Отмена"), CANCEL});
                }
                down = 0, cross = left = right = up = dn = false;
            } else if ((down & ORBIS_PAD_BUTTON_TRIANGLE) && focus != 11 && item < 0) {
                favBack = focus, focus = 12, status = "", dirty = 2;
                favoriteMiddle();
                down = 0, cross = left = right = up = dn = false;
            }
            if (focus == 11) { // widgets: only "up" or circle leave; Options is off
                if (down & ORBIS_PAD_BUTTON_CIRCLE) up = true;
                if ((down & ORBIS_PAD_BUTTON_CROSS) && totalsReady) page = 3, libRow = libTop = 0, dirty = 2;
                down = 0, cross = left = right = dn = false;
            }
            bool onFolder = !games.empty() && counts[sel] >= 0;
            if (opened >= 0 && (down & ORBIS_PAD_BUTTON_CIRCLE) && item < 0) { // leave the folder
                std::string id = "F:" + std::to_string(opened);
                opened = -1, focus = 0, status = "", rebuild(id);
                down = 0, left = right = up = dn = cross = false;
            }
            if (focus >= 2 && focus <= 6) { // top bar
                if (left && focus > (opened >= 0 ? 4 : 2)) focus--;
                if (right && focus < 6) focus++;
                if (dn) focus = 0;
                if ((focus == 2 || focus == 3) && focus - 2 != tab) {
                    tab ^= 1;
                    ui::compose(base, 0);
                    rebuild("");
                }
            } else if (focus == 0) { // row of tiles
                if (left && sel > 0) sel--, dirty = 2;
                if (right && sel + 1 < (int)games.size()) sel++, dirty = 2;
                if (up) focus = opened >= 0 ? 4 : 2 + tab;
                else if (dn && !games.empty()) focus = 8;
            } else if (focus == 8 || focus == 1) { // Play and "..."
                if (left) focus = 8;
                if (right) focus = 1;
                if (up) focus = 0;
                if (dn) {
                    if (onFolder) back = focus, focus = 11; // folders have no cards
                    else focus = 9;
                }
            } else if (focus == 11) { // widgets
                if (up) focus = back;
            } else { // cards
                if (dn) back = focus, focus = 11;
                if (left) focus = 9;
                if (right) focus = 10;
                if (up) focus = 8;
            }
            if (focus != was) dirty = 2;
            if (focus == 11 && was != 11 && totalsLoader.state == 0) totalsLoader.request(user, all); // fresh numbers
            if (cross && focus == 4) { // a HEN may have been loaded since the start
                const char *now = activeHen();
                if (strcmp(now, hen)) hen = now, free((void *)ui::logo), ui::logo = henLogo(hen), dirty = 2;
            }
            if (cross && focus == 4 && !strcmp(hen, "nexHEN")) // page name from nexHEN's source
                openSettings(user, "pssettings:play?mode=settings&function=nexhen_toolbox");
            else if (cross && focus == 4) openSettings(user, "pssettings:play?mode=settings&function=goldhen_menu"); // GoldHEN is the first item there
            else if (cross && focus == 5) // this app's own settings
                rows = {{redirect ? tr("Pin main menu: On", "Зафиксировать главное меню: вкл")
                          : tr("Pin main menu: Off", "Зафиксировать главное меню: выкл"), REDIRECT},
                        {sfx::enabled ? tr("Sounds: On", "Звуки: вкл") : tr("Sounds: Off", "Звуки: выкл"), SOUND},
                        {autostart ? tr("Open after boot: On", "Открывать после загрузки: вкл")
                          : tr("Open after boot: Off", "Открывать после загрузки: выкл"), AUTOSTART},
                        {tr("Theme", "Тема"), THEMES},
                        {tr("App settings", "Настройки приложений"), APP_SETTINGS},
                        {tr("Import PS4 folders", "Перенести папки с PS4"), IMPORT_FOLDERS},
                        {tr("PS4 settings", "Настройки PS4"), PS4_SETTINGS},
                        {std::string(tr("Orbita ", "Орбита ")) + APP_VERSION + (updateInfo.empty() ? "" : ": " + updateInfo), UPDATE},
                        {tr("Close", "Закрыть"), CANCEL}},
                item = 0, powerMenu = true, dirty = 2;
            else if (cross && focus == 6)
                rows = {{tr("Rest mode", "Режим покоя"), REST}, {tr("Turn off", "Выключить"), OFF},
                        {tr("Restart", "Перезагрузить"), RESTART}, {tr("Cancel", "Отмена"), CANCEL}},
                item = 3, powerMenu = true, dirty = 2;
            else if (cross && (focus == 9 || focus == 10) && !games.empty() && counts[sel] < 0)
                detailsFrom = 0, detailsId = games[sel].id, page = focus == 9 ? 1 : 2, scroll = 0, dirty = 2;
            else if ((down & ORBIS_PAD_BUTTON_OPTIONS) || (cross && focus == 1 && !games.empty())) {
                rows.clear(), item = 0, dirty = 2, powerMenu = false;
                menuAtDots = cross && focus == 1;
                target = games.empty() || games[sel].id == LIB_ID ? "" : games[sel].id;
                auto add = [&](const char *label, Act a) { rows.push_back({label, a}); };
                if (!target.empty() && !isFolder(target) && !apps.count(target))
                    add("\xe2\x98\x85 GoldHEN Patch Menu \xe2\x98\x85", PATCHES); // games only
                if (opened >= 0) add(tr("Choose games and apps", "Выбрать игры и приложения"), PICK);
                if (isFolder(target)) {
                    add(tr("Choose games and apps", "Выбрать игры и приложения"), PICK);
                    add(tr("Create folder", "Создать папку"), NEW_FOLDER);
                    add(tr("Rename folder", "Переименовать папку"), RENAME_FOLDER);
                    add(tr("Delete folder", "Удалить папку"), DELETE_FOLDER);
                } else {
                    if (!target.empty()) {
                        if (sceLncUtilGetAppId(target.c_str()) > 0 || systemApps().count(target))
                            add(tr("Close app", "Закрыть приложение"), CLOSE_APP); // only while it is open
                        add(tr("Information", "Сведения"), INFO);
                        add(tr("Rename", "Переименовать"), RENAME);
                    }
                    if (!target.empty()) {
                        if (std::find(favorites.begin(), favorites.end(), target) != favorites.end())
                            add(tr("Remove from favourites", "Убрать из избранного"), UNFAVORITE);
                        else add(tr("Add to favourites", "Добавить в избранное"), FAVORITE);
                    }
                    if (opened >= 0 && !target.empty()) add(tr("Remove from folder", "Убрать из папки"), TAKE_OUT);
                    if (opened < 0) add(tr("Create folder", "Создать папку"), NEW_FOLDER);
                    if (!target.empty()) add(tr("Delete", "Удалить"), DELETE);
                }
                add(tr("Cancel", "Отмена"), CANCEL);
            } else if (cross && (focus == 0 || focus == 8) && !games.empty() && counts[sel] >= 0 && games[sel].id == LIB_ID) {
                lib.open(tab), page = 6, status = "", dirty = 2;
            } else if (cross && (focus == 0 || focus == 8) && !games.empty() && counts[sel] >= 0) { // open a folder
                opened = atoi(games[sel].id.c_str() + 2), focus = 0, status = "";
                ui::compose(base, 0);
                rebuild("");
            } else if (cross && (focus == 0 || focus == 8) && !games.empty()) {
                start(std::string(games[sel].id));
                dirty = 2;
            }
            const int screen = picking || patching ? 1 : page == 4 ? 2 : page ? 1 : 0;
            const bool ok = pressed & ORBIS_PAD_BUTTON_CROSS;
            if (wasItem >= 0) { // a popup menu was open; choosing has already sounded
                if (pressed & ORBIS_PAD_BUTTON_CIRCLE) sfx::play(sfx::PROMPT_BACK);
                else if (item >= 0 && item != wasItem && !ok) sfx::play(sfx::NAV);
            } else if (item >= 0) sfx::play(sfx::PROMPT);
            else if (icons.menu != wasIconMenu)
                sfx::play(pressed & ORBIS_PAD_BUTTON_CIRCLE ? sfx::PROMPT_BACK : ok ? sfx::PROMPT_ENTER : sfx::PROMPT);
            else if (screen != wasScreen) sfx::play(screen > wasScreen || ok ? sfx::ENTER : sfx::BACK);
            else if (opened != wasFolder) sfx::play(opened >= 0 ? sfx::ENTER : sfx::BACK);
            else if ((focus == 11) != (wasFocus == 11)) sfx::play(focus == 11 ? sfx::WIDGETS_ON : sfx::WIDGETS_OFF);
            else if ((focus == 12) != (wasFocus == 12)) sfx::play(focus == 12 ? sfx::WIDGETS_ON : sfx::WIDGETS_OFF);
            else if (ok && focus == 12) sfx::play(sfx::ENTER);
            else if (ok && (picking || patching || focus == 4 || ((focus == 0 || focus == 8) && !games.empty()))) sfx::play(sfx::ENTER);
            else if (where() != wasAt) sfx::play(sfx::NAV);
        }
        if (pos != sel || speed != 0) {
            const float w = 18; // stiffness of a critically damped spring
            for (float left = dt > 0 ? dt : 0.016f; left > 0; left -= 0.004f) {
                float h = left < 0.004f ? left : 0.004f;
                speed += (w * w * (sel - pos) - 2 * w * speed) * h;
                pos += speed * h;
            }
            if (fabsf(sel - pos) < 0.006f && fabsf(speed) < 0.1f) pos = sel, speed = 0;
            dirty = 2, moved = time;
        }
        bool resting = pos == sel && time - moved > 180000; // heavy work waits until scrolling stops
        if (wall.state == 2) {
            wall.store();
            if (!games.empty() && wall.id == games[sel].id) memcpy(base, wall.out, sizeof(base)), loaded = wall.id, dirty = 2;
            wall.state = 0;
        }
        if (themeJob.state == 2 && wall.state == 0) { // nothing is reading the old theme now
            if (themeJob.apply()) {
                if (page == 5) page = 0, focus = 0, gallery.close();
                loaded = "", wall.forget();
                ui::compose(base, 0);
            } else notify(tr("This picture cannot be opened", "Не удалось открыть картинку"));
            dirty = 2;
        }
        // a custom theme shows its own picture: reading the game's one would only slow the row down
        if (resting && !ui::web.on && themeJob.state == 0 && !games.empty() && loaded != games[sel].id) {
            if (const uint32_t *kept = wall.find(games[sel].id))
                memcpy(base, kept, sizeof(base)), loaded = games[sel].id, dirty = 2;
            else if (wall.state == 0) wall.request(games[sel]);
        }
        if (root && resting && !scanning && time - checked > 1500000) { // which apps are open?
            open = systemApps(), found.clear(), checking = 0, scanning = true;
            for (auto &s : open) found.insert(s.first);
        }
        if (scanning && resting && checking < all.size()) { // one title per frame, so nothing stalls
            if (sceLncUtilGetAppId(all[checking].id.c_str()) > 0) found.insert(all[checking].id);
            checking++;
        }
        if (scanning && resting && checking >= all.size()) {
            scanning = false, checked = time;
            if (found != running) {
                std::string started;
                // just after a restart the last title started may still be open: it stays first
                const bool keepOrder = firstCheck && found.count(lastRecent());
                for (auto &id : found)
                    if (!keepOrder && !running.count(id)) { // newly opened (also from the PS4 menu): move to the front
                        remember(id);
                        started = id;
                    }
                if (!started.empty() && item < 0 && !picking && !patching) {
                    std::string keep = games.empty() ? "" : games[sel].id;
                    sortRecent(all);
                    rebuild(started);
                    if (games.empty() || games[sel].id != started) rebuild(keep);
                }
                running = found, dirty = 2, firstCheck = false;
                trophyGen++, cache.clear(), cardId.clear(), shownId = ""; // trophies may have changed
            }
        }
        static uint64_t looked = 0; // anything installed since the last look?
        // less often when nobody is at the controller
        const uint64_t every = time - touched > 60000000 ? 30000000 : 5000000;
        if (root && resting && installs.state == 0 && time - looked > every) {
            looked = time;
            installs.start(all);
        }
        if (installs.state == 2 && resting && item < 0 && !picking && !patching && !page) {
            installs.state = 0;
            std::vector<ui::Game> fresh;
            std::set<std::string> have;
            for (auto &g : all) have.insert(g.id);
            for (auto &g : installs.out)
                if (!have.count(g.id)) fresh.push_back(g);
                else free(g.icon);
            if (!fresh.empty()) {
                const std::string keep = games.empty() ? "" : games[sel].id;
                applyNames(fresh);
                for (auto &g : fresh) {
                    if (installs.apps.count(g.id)) apps.insert(g.id);
                    all.push_back(g);
                }
                std::vector<std::string> added;
                noteNew(all, externalPresent(), &added);
                for (auto &name : sysnotes::works ? std::vector<std::string>() : added) notes::add(notes::INSTALLED, name, tr("Installed, ready to play", "Установлено, можно играть"));
                if (notes::open) dirty = 2;
                sortRecent(all);
                rebuild(keep), scanning = false, checked = 0;
            }
        }
        if (!games.empty()) { // hide the lower block while scrolling, then fade it in
            const std::string &id = games[sel].id;
            if (id != shownId || pos != sel) {
                if (fade) dirty = 2;
                fade = 0, shownId = id;
            } else if (fade < 255) { // by time, like the rest of the animation
                const int step = (int)(dt * 1440) > 0 ? (int)(dt * 1440) : 1;
                fade = fade + step > 255 ? 255 : fade + step, dirty = 2;
            }
        }
        if (root && UPDATE_REPO[0] && update.state == 0 && time >= updateAt) {
            updateAt = time + 6ull * 3600 * 1000000;
            update.start();
        }
        release.checking = update.state == 1;
        if (download.state != downloadWas || download.percent != percentWas) {
            if (download.state == 2 && downloadWas != 2)
                notify(tr("Orbita update downloaded. Install it from GoldHEN Package Installer",
                          "Обновление Орбиты скачано. Установите через Package Installer в GoldHEN"));
            downloadWas = download.state, percentWas = download.percent, dirty = 2;
        }
        if (update.state == 2) {
            release.checking = false, release.failed = "";
            release.latest = update.latest, release.notes = update.notes, release.url = update.url, release.sha = update.sha;
            release.newer = update.newer();
            if (update.latest.empty()) {
                char code[32];
                snprintf(code, sizeof(code), "0x%X / %X", (unsigned)update.error, (unsigned)update.verify);
                updateInfo = std::string(tr("update check failed ", "обновления не проверены ")) + code;
                release.failed = code;
            } else if (update.newer()) {
                const std::string note = std::string(tr("Version ", "Версия ")) + update.latest;
                if (!notes::has(notes::UPDATE, note)) notes::add(notes::UPDATE, tr("Orbita update available", "Есть обновление Orbita"), note);
                updateInfo = tr("new version ", "доступна версия ") + update.latest;
                status = std::string(tr("Update available: version ", "Доступно обновление: версия ")) + update.latest +
                         tr("  (Settings, then Orbita)", "  (Настройки, затем Орбита)");
                if (offered != update.latest && !release.url.empty()) offered = update.latest, offer = true, offerScroll = 0;
            } else updateInfo = tr("latest version", "последняя версия");
            if (!release.newer || page == 7) offer = false; // already looking at it
            update.state = 0, dirty = 2;
        }
        if (iconJob.state != 0) { // progress of the icon files
            if (iconJob.state == 2) {
                const bool restored = iconJob.shape < 0;
                if (restored && !iconJob.failed) icons.system = -1, icons.save();
                icons.status = iconJob.failed
                    ? std::string(tr("Could not change some titles: ", "Не удалось изменить: ")) + std::to_string(iconJob.failed) + " / " + std::to_string(iconJob.total)
                    : restored ? std::string(tr("Usual icons restored", "Обычные иконки возвращены"))
                               : std::string(tr("Done. Restart the console if the PS4 menu has not changed", "Готово. Если меню PS4 не изменилось, перезагрузите консоль"));
                notify(icons.status.c_str());
                status = icons.status;
                iconJob.state = 0;
            }
            dirty = 2;
        }
        if (totalsLoader.state == 2) {
            totals = totalsLoader.out, totalsReady = true, totalsLoader.state = 0, dirty = 2;
            if (totals.all > 0) {
                std::vector<std::pair<std::string, std::string>> earned, fresh;
                std::map<std::string, std::string> game;
                for (auto &set : totals.sets)
                    for (auto &t : set.trophies)
                        if (t.unlocked) earned.push_back({set.np + "|" + t.name, t.name}), game[set.np + "|" + t.name] = set.name;
                notes::newTrophies(earned, "/user/data/ifps5_trophies_seen.txt", fresh);
                for (size_t i = 0; !sysnotes::works && i < fresh.size() && i < 10; i++)
                    notes::add(notes::TROPHY, fresh[i].second, std::string(tr("Trophy earned · ", "Трофей получен · ")) + game[fresh[i].first]);
            }
        }
        // look for new trophies at start and after games were opened or closed
        static int trophiesSeen = 0;
        if (root && resting && totalsLoader.state == 0 && trophiesSeen != trophyGen)
            trophiesSeen = trophyGen, totalsLoader.request(user, all);
        {   // a controller that is running low, once until it is charged again
            static bool told[2] = {false, false};
            for (int i = 0; i < 2 && i < batt::pads; i++) {
                const int v = batt::packed[i];
                if (!v) continue;
                const int level = v / 2 - 1;
                if ((v & 1) || level > 25) told[i] = false;
                else if (level <= 20 && !told[i] && root) {
                    told[i] = true;
                    notes::add(notes::BATTERY, std::string(tr("Controller ", "Геймпад ")) + std::to_string(i + 1) + tr(" is low", " разряжается"),
                               tr("Connect the cable", "Подключите кабель"));
                    dirty = 2;
                }
            }
        }
        if (dash != (focus == 11)) { // 0.3 s up or down
            dash += (focus == 11 ? dt : -dt) / 0.3f;
            dash = dash > 1 ? 1 : dash < 0 ? 0 : dash;
            dirty = 2;
        }
        if (favUp != (focus == 12)) { // 0.3 s up or down, like the widgets
            favUp += (focus == 12 ? dt : -dt) / 0.3f;
            favUp = favUp > 1 ? 1 : favUp < 0 ? 0 : favUp;
            dirty = 2;
        }
        if (favPos != favSel || favSpeed != 0) { // the wheel turns on the same spring as the tiles
            const float w = 18;
            for (float left = dt > 0 ? dt : 0.016f; left > 0; left -= 0.004f) {
                float h = left < 0.004f ? left : 0.004f;
                favSpeed += (w * w * (favSel - favPos) - 2 * w * favSpeed) * h;
                favPos += favSpeed * h;
            }
            if (fabsf(favSel - favPos) < 0.006f && fabsf(favSpeed) < 0.1f) favPos = favSel, favSpeed = 0;
            dirty = 2;
        }
        if (loader.state == 2) {
            if (loader.gen == trophyGen) cache[loader.game.id] = loader.out, cardId.clear();
            loader.state = 0, dirty = 2;
        }
        if (loader.state == 0 && (page == 1 || page == 2) && !cache.count(detailsId)) { // the open page first
            for (auto &g : all)
                if (g.id == detailsId) { loader.request(g, user); break; }
        }
        if (loader.state == 0 && resting && !games.empty() && counts[sel] < 0 && !cache.count(games[sel].id))
            loader.request(games[sel], user);
        if (page == 5 && gallery.pump()) dirty = 2;
        {   // the panel follows the downloads; the PS4's notifications are read again every ten seconds
            static unsigned seen = 0;
            static uint64_t read = 0;
            static bool card = false;
            downloads::watching = notes::open;
            if (notes::open && seen != downloads::changes) seen = downloads::changes, dirty = 2;
            if (root && resting && time - read > 10000000 && !pthread_mutex_trylock(&trophyLock)) {
                read = time;
                const int had = notes::unread();
                sysnotes::refresh(user);
                pthread_mutex_unlock(&trophyLock);
                if (notes::open || had != notes::unread()) dirty = 2;
            }
            if (card != notes::bannerOn()) card = !card, dirty = 2;
        }
        if (!dirty) { sceKernelUsleep(16000); continue; }
        dirty--;
        if (games.empty() || !cache.count(games[sel].id)) card1.clear(), card2.clear(), percent = -1, cardId.clear();
        else if (cardId != games[sel].id) // only when the title or its data changes
            cardId = games[sel].id, cardText(cache[cardId], card1, card2, percent);
        // play time comes from a file: read once a second at most
        long long playSeconds = 0;
        const bool title = !games.empty() && counts[sel] < 0;
        if (title) {
            static std::string playedId;
            static long long value = 0;
            static time_t playedAt = 0;
            if (playedId != games[sel].id || ::time(0) != playedAt)
                playedId = games[sel].id, playedAt = ::time(0), value = readNumber(playPath(playedId).c_str());
            playSeconds = value;
        }
        if (picking)
            drawPicker(fb, face, base, folders[pickFolder].name, all, apps, folders, pickFolder, chosen, pickRow, pickTop);
        else if (patching) drawPatches(fb, face, base, patchGame, patchVersion, patches, patchRow, patchError);
        else if (page == 5) drawGallery(fb, face, base, gallery);
        else if (page == 8) icons.draw(fb, face, base);
        else if (page == 6) lib.draw(fb, face, base, all, apps, running, status);
        else if (page == 7)
            drawUpdate(fb, face, base, release, download.state, download.percent, download.error, download.version, notesScroll, download.cancel);
        else if (page == 3) drawLibrary(fb, face, base, totals, all, libRow, libTop);
        else if (page == 4) drawDetails(fb, face, base, libGame, libDetails, scroll, 2);
        else if (page) {
            ui::Game shownGame = {detailsId, "", "", 0};
            for (auto &g : all)
                if (g.id == detailsId) shownGame = g;
            drawDetails(fb, face, base, shownGame, cache.count(detailsId) ? cache[detailsId] : noDetails, scroll, page,
                        !cache.count(detailsId));
        }
        else {
            std::string played; // for the pill on the home screen; games only
            if (title && !apps.count(games[sel].id))
                played = playSeconds >= 3600 ? std::to_string(playSeconds / 3600) + tr("h", " ч")
                                             : std::to_string(playSeconds / 60) + tr("m", " мин");
            ui::draw(fb, face, games, counts, opened >= 0 ? folders[opened].name : "", sel, pos, base, status, focus, tab,
                     running, hen, fade, card1, card2, percent, dash > favUp ? dash : favUp, played);
            if (ui::web.on) { // over the home screen: its own silk; over widgets: silk at the edges only
                if (dash > 0 || favUp > 0 || games.empty())
                    ui::lay(fb, ui::web.edges, 0, 0, ui::W, ui::H, 255);
                else {
                    ui::layRows(fb, ui::web.home, 0, 420, 255);
                    ui::layRows(fb, ui::web.home, 420, ui::H, fade);
                }
            }
            batt::drawTop(fb, face, batt::blink(sceKernelGetProcessTime()));
            if (dash > 0) {
                drawDash(fb, face, totals, totalsReady, padCount, dash);
                drawPlayTime(fb, face, title ? games[sel].name : "",
                             playSeconds, redirect, dash);
            }
            if (favUp > 0) {
                int middle;
                drawFavorites(fb, face, favoriteRow(favorites, all, middle), favPos, running, favUp);
            }
        }
        if (ui::web.on && (page || picking || patching)) ui::lay(fb, ui::web.edges, 0, 0, ui::W, ui::H, 255); // every other screen
        if (item >= 0) {
            std::vector<std::string> labels;
            for (auto &row : rows) labels.push_back(row.first);
            int below = (focus == 12 ? 750 : 880) - (80 + 70 * (int)rows.size()); // above the arc, beside "..." or the tile
            if (below < 20) below = 20;
            if (page == 6)
                ui::panel(fb, face, base, labels, item, 720 + lib.cell % 6 * 220, 180);
            else ui::panel(fb, face, base, labels, item, powerMenu ? 1300 : focus == 12 ? 700 : 500, powerMenu ? 130 : menuAtDots || focus == 12 ? below : 160);
        }
        if (offer && !page && item < 0 && !picking && !patching) drawOffer(fb, face, release, offerScroll);
        if (!page && !picking && !patching && dash <= 0 && favUp <= 0) notes::drawUnread(fb);
        if (notes::open) {
            std::vector<Task> running = downloads::tasks();
            for (auto &t : running)
                for (auto &g : all)
                    if (g.id == t.title) t.name = g.name;
            notes::draw(fb, face, running, all, sysnotes::problem);
        } else if (notes::bannerOn() && !page && item < 0) notes::drawBanner(fb, face, all);
        if (iconJob.state != 0) drawIconJob(fb, face, base, iconJob);
        uint32_t *screen = (uint32_t *)scene->frameBuffers[scene->activeFrameBufferIdx];
        if (((uintptr_t)screen & 15) == 0) { // past the cache: the video memory is only written
            const __m128i alpha = _mm_set1_epi32((int)0x80000000);
            for (int i = 0; i < ui::W * ui::H; i += 4)
                _mm_stream_si128((__m128i *)(screen + i), _mm_or_si128(_mm_load_si128((const __m128i *)(fb + i)), alpha));
            _mm_sfence();
        } else
            for (int i = 0; i < ui::W * ui::H; i++) screen[i] = fb[i] | 0x80000000;
        scene->SubmitFlip(frame);
        scene->FrameWait(frame);
        scene->FrameBufferSwap();
        frame++;
    }
}
