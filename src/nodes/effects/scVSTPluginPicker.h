//
//  scVSTPluginPicker.h
//  ofxOceanodeSuperCollider
//
//  The window SC VST opens to choose its plugin, in place of one long
//  alphabetical dropdown: a search field, favourites and recents on top, then
//  the plugins as instruments / effects / spatial, folded by maker or by tag.
//
//  What a plugin is comes from VSTPlugin's scan cache (scVSTPluginCatalog.h),
//  re-read whenever that file changes. Favourites, recents, the user's own
//  tags and the preferred build (VST2 or VST3) are shared by every SC VST
//  node of every app on this machine: plugins are installed per machine.
//
//  Usage (see scVST):
//      picker.setPlugins(pluginPaths);                    // the files on disk
//      if(ImGui::Button(picker.label(path, key).c_str())) picker.toggle();
//      picker.draw("VST Plugins##id", path, key, host);   // once per frame
//
//  Header-only, so the projects need no new file.
//

#pragma once

#include "scVSTPluginCatalog.h"

#include "ofMain.h"
#include "imgui.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

class scVSTPluginPicker {
public:
    struct Host {
        // Load this build; key is empty unless the file holds several plugins
        std::function<void(const std::string& path, const std::string& key)> load;
        // Ask the server to probe the plugins it does not know yet, and to
        // give that up; both may be empty (no server running)
        std::function<void()> scan;
        std::function<void()> stopScan;
    };

    void setPlugins(const std::vector<std::string>& paths) { diskPaths = paths; builtGeneration = -1; }

    void toggle() { open = !open; if(open) justOpened = true; }
    bool isOpen() const { return open; }

    // The current plugin's name, for the button on the node
    std::string label(const std::string& path, const std::string& key) {
        if(path.empty()) return "Choose plugin";
        if(path != labelPath || key != labelKey || labelGeneration != shared().generation || builtGeneration < 0) {
            ensureRows();
            const scVSTCatalog::Row* row = scVSTCatalog::findRow(rows, path, key);
            labelText = row ? row->name : scVSTCatalog::baseName(path);
            labelPath = path;
            labelKey = key;
            labelGeneration = shared().generation;
        }
        return labelText;
    }

    void draw(const char* title, const std::string& currentPath, const std::string& currentKey, const Host& host) {
        if(!open) return;
        ensureRows();
        Library& lib = library();

        ImGui::SetNextWindowSize(ImVec2(440, 560), ImGuiCond_FirstUseEver);
        bool keepOpen = true;
        if(ImGui::Begin(title, &keepOpen, ImGuiWindowFlags_NoCollapse)) {
            const scVSTCatalog::Row* currentRow = scVSTCatalog::findRow(rows, currentPath, currentKey);
            pending = nullptr;

            // ── Search ──
            if(justOpened) { ImGui::SetKeyboardFocusHere(); justOpened = false; }
            ImGui::SetNextItemWidth(-1);
            const bool enter = ImGui::InputTextWithHint("##search", "Search name, maker or tag", query, sizeof(query),
                                                        ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
            const bool searching = query[0] != 0;
            if(std::string(query) != lastQuery) { lastQuery = query; cursor = 0; }

            // ── What to show ──
            static const char* filterNames[] = {"All", "Instruments", "Effects", "Spatial", "Favourites"};
            for(int f = 0; f < 5; ++f) {
                if(f) ImGui::SameLine();
                const bool on = filter == f;
                if(on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
                if(ImGui::SmallButton(filterNames[f])) filter = f;
                if(on) ImGui::PopStyleColor();
            }
            ImGui::SameLine();
            ImGui::TextDisabled("|");
            ImGui::SameLine();
            if(ImGui::SmallButton(lib.byTag ? "By tag" : "By maker")) { lib.byTag = !lib.byTag; lib.save(); }
            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Fold the lists by maker or by tag");
            ImGui::Separator();

            // ── List ──
            const float footer = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
            ImGui::BeginChild("##plugins", ImVec2(0, -footer), false);
            if(searching) drawSearch(lib, currentRow, enter);
            else drawBrowse(lib, currentRow);
            ImGui::EndChild();

            // ── Footer ──
            ImGui::Separator();
            drawFooter(host);

            if(ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape)
               && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) keepOpen = false;

            if(pending) {
                pick(*pending, pendingFormat, lib, host);
                keepOpen = false;
            }
        }
        ImGui::End();
        if(!keepOpen) { open = false; query[0] = 0; lastQuery.clear(); }
    }

private:
    using Row = scVSTCatalog::Row;
    using Kind = scVSTCatalog::Kind;

    // A kind's plugins as the browse view folds them (see browseLists)
    struct Group {
        std::string label;
        std::vector<const Row*> rows;
    };
    struct KindList {
        Kind kind{};
        std::string header, looseLabel;
        std::vector<Group> groups;          // in name order
        std::vector<const Row*> loose;      // name order when there are groups
    };
    struct BrowseCache {
        bool valid = false, byTag = false;
        int filter = -1, rowsBuilt = -1;
        uint64_t libRevision = 0;
        std::vector<const Row*> favourites, recents;
        std::vector<KindList> kinds;
    };

    // ── What the user keeps: favourites, recents, tags, preferred builds ────

    struct Library {
        std::set<std::string> favourites;
        std::vector<std::string> recents;                        // newest first
        std::map<std::string, std::vector<std::string>> tags;    // replaces a row's own
        std::map<std::string, std::string> formats;              // "VST2" / "VST3"
        bool byTag = false;
        bool loaded = false;
        // Counts the saves: every change is saved, so the lists built from
        // the library are rebuilt when this moves
        mutable uint64_t revision = 0;

        static std::string file() {
#ifdef TARGET_OSX
            return (std::filesystem::path(ofFilePath::getUserHomeDir()) / "Library/Application Support/Oceanode/vst_picker.json").string();
#else
            return ofToDataPath("config/vstPicker.json", true);
#endif
        }
        void load() {
            loaded = true;
            std::error_code ec;
            if(!std::filesystem::exists(file(), ec)) return;
            try {
                std::ifstream in(file());
                const ofJson j = ofJson::parse(in);
                for(const auto& f : j.value("favourites", ofJson::array())) favourites.insert(f.get<std::string>());
                for(const auto& r : j.value("recents", ofJson::array())) recents.push_back(r.get<std::string>());
                const ofJson t = j.value("tags", ofJson::object());
                for(auto it = t.begin(); it != t.end(); ++it) tags[it.key()] = it.value().get<std::vector<std::string>>();
                const ofJson f = j.value("formats", ofJson::object());
                for(auto it = f.begin(); it != f.end(); ++it) formats[it.key()] = it.value().get<std::string>();
                byTag = j.value("byTag", false);
            } catch(const std::exception& e) {
                ofLogWarning("scVSTPluginPicker") << "Could not read " << file() << ": " << e.what();
            }
        }
        void save() const {
            ++revision;
            try {
                ofJson j;
                j["favourites"] = favourites;
                j["recents"] = recents;
                j["tags"] = tags;
                j["formats"] = formats;
                j["byTag"] = byTag;
                const std::filesystem::path path(file());
                std::error_code ec;
                std::filesystem::create_directories(path.parent_path(), ec);
                // Whole file or nothing: another app may be reading it
                const std::filesystem::path temporary = path.string() + ".tmp";
                { std::ofstream out(temporary); out << j.dump(2); if(!out) return; }
                std::filesystem::rename(temporary, path, ec);
            } catch(const std::exception& e) {
                ofLogWarning("scVSTPluginPicker") << "Could not save " << file() << ": " << e.what();
            }
        }
        void touchRecent(const std::string& id) {
            recents.erase(std::remove(recents.begin(), recents.end(), id), recents.end());
            recents.insert(recents.begin(), id);
            if(recents.size() > 12) recents.resize(12);
        }
    };

    static Library& library() {
        static Library lib;
        if(!lib.loaded) lib.load();
        return lib;
    }

    // ── VSTPlugin's scan cache, parsed once for every node ──────────────────

    struct Shared {
        scVSTCatalog::Cache cache;
        std::string file;
        std::filesystem::file_time_type mtime{};
        bool present = false;
        int generation = 0;
        uint64_t nextCheck = 0;
        uint64_t scanningUntil = 0;   // a scan was asked for; ends when the file changes
    };
    static Shared& shared() { static Shared s; return s; }

    static std::string cacheFolder() {
        namespace fs = std::filesystem;
#if defined(TARGET_OSX)
        return (fs::path(ofFilePath::getUserHomeDir()) / "Library/Application Support/vstplugin/sc").string();
#elif defined(TARGET_WIN32)
        const char* local = std::getenv("LOCALAPPDATA");
        return local ? (fs::path(local) / "vstplugin" / "sc").string() : "";
#else
        const char* xdg = std::getenv("XDG_DATA_HOME");
        const fs::path base = xdg && *xdg ? fs::path(xdg) : fs::path(ofFilePath::getUserHomeDir()) / ".local/share";
        return (base / "vstplugin" / "sc").string();
#endif
    }

    // cache_<arch>.ini: this build's architecture first, else whichever is there
    static std::string cacheFile() {
        namespace fs = std::filesystem;
        const fs::path folder = cacheFolder();
        std::error_code ec;
        if(folder.empty() || !fs::is_directory(folder, ec)) return "";
#if defined(__aarch64__) || defined(_M_ARM64)
        const char* arch = "aarch64";
#elif defined(__x86_64__) || defined(_M_X64)
        const char* arch = "amd64";
#else
        const char* arch = "";
#endif
        const fs::path own = folder / (std::string("cache_") + arch + ".ini");
        if(*arch && fs::exists(own, ec)) return own.string();
        for(fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
            const std::string name = it->path().filename().string();
            if(name.rfind("cache_", 0) == 0 && it->path().extension() == ".ini") return it->path().string();
        }
        return "";
    }

    // At most once a second: has the scan cache appeared, gone or changed?
    static void refreshShared() {
        Shared& s = shared();
        const uint64_t now = ofGetElapsedTimeMillis();
        if(s.generation > 0 && now < s.nextCheck) return;
        s.nextCheck = now + 1000;
        std::error_code ec;
        const std::string file = cacheFile();
        const bool present = !file.empty() && std::filesystem::exists(file, ec);
        const auto mtime = present ? std::filesystem::last_write_time(file, ec) : std::filesystem::file_time_type{};
        if(s.generation > 0 && present == s.present && file == s.file && mtime == s.mtime) return;
        const bool changed = s.generation > 0;
        s.present = present;
        s.file = file;
        s.mtime = mtime;
        s.cache = scVSTCatalog::Cache();
        if(present) {
            std::ifstream in(file);
            if(in) s.cache = scVSTCatalog::parseCache(in);
        }
        ++s.generation;
        if(changed) s.scanningUntil = 0;
    }

    void ensureRows() {
        refreshShared();
        if(builtGeneration == shared().generation) return;
        rows = scVSTCatalog::buildRows(diskPaths, shared().cache);
        builtGeneration = shared().generation;
        ++rowsBuilt;   // the cached lists point into the old rows
        unscannedCount = 0;
        for(const auto& r : rows) if(r.kind == Kind::Unscanned) ++unscannedCount;
        labelGeneration = -1;
    }

    // ── Rows ────────────────────────────────────────────────────────────────

    const std::vector<std::string>& tagsOf(const Row& row, const Library& lib) const {
        const auto it = lib.tags.find(row.id);
        return it == lib.tags.end() ? row.tags : it->second;
    }

    bool passesFilter(const Row& row, const Library& lib) const {
        switch(filter) {
            case 1: return row.kind == Kind::Instrument;
            case 2: return row.kind == Kind::Effect;
            case 3: return row.kind == Kind::Spatial;
            case 4: return lib.favourites.count(row.id) > 0;
            default: return true;
        }
    }

    void pick(const Row& row, const std::string& format, Library& lib, const Host& host) {
        if(!format.empty()) lib.formats[row.id] = format;
        const auto wanted = lib.formats.find(row.id);
        const scVSTCatalog::Variant* v = row.preferred(wanted == lib.formats.end() ? "" : wanted->second);
        if(!v) return;
        lib.touchRecent(row.id);
        lib.save();
        // Copies: loading may rebuild the rows this variant lives in
        const std::string path = v->path, key = v->key;
        if(host.load) host.load(path, key);
    }

    static std::string formatBadge(const Row& row) {
        bool v2 = false, v3 = false;
        for(const auto& v : row.variants) (v.vst3 ? v3 : v2) = true;
        return v2 && v3 ? "VST2+3" : v3 ? "VST3" : "VST2";
    }

    // One plugin: favourite dot, name, maker and build at the right
    void drawRow(const Row& row, Library& lib, const Row* currentRow, bool highlighted = false) {
        ImGui::PushID(row.id.c_str());
        const bool favourite = lib.favourites.count(row.id) > 0;

        const float size = ImGui::GetTextLineHeight();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        if(ImGui::InvisibleButton("##fav", ImVec2(size, size))) {
            if(favourite) lib.favourites.erase(row.id); else lib.favourites.insert(row.id);
            lib.save();
        }
        const bool overDot = ImGui::IsItemHovered();
        if(overDot) ImGui::SetTooltip(favourite ? "Remove from favourites" : "Add to favourites");
        const ImVec2 centre(at.x + size * 0.5f, at.y + size * 0.5f);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if(favourite) dl->AddCircleFilled(centre, size * 0.26f, IM_COL32(255, 200, 60, 255));
        else dl->AddCircle(centre, size * 0.26f, overDot ? IM_COL32(255, 200, 60, 200) : IM_COL32(140, 140, 140, 110));
        ImGui::SameLine();

        // Where the line starts and ends, before the name takes all of it
        const float lineStart = ImGui::GetCursorPosX();
        const float lineEnd = lineStart + ImGui::GetContentRegionAvail().x;

        const bool dim = row.kind == Kind::Failed;
        if(dim) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        const bool clicked = ImGui::Selectable(row.name.c_str(), &row == currentRow || highlighted,
                                               ImGuiSelectableFlags_AllowOverlap);
        if(dim) ImGui::PopStyleColor();
        if(highlighted && cursorMoved) { ImGui::SetScrollHereY(0.5f); cursorMoved = false; }
        if(clicked) { pending = &row; pendingFormat.clear(); }

        if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) drawTooltip(row, lib);
        drawContextMenu(row, lib);

        // Right-aligned: maker and build, where the name leaves room
        std::string right = row.vendor;
        if(!right.empty()) right += "  ";
        right += formatBadge(row);
        float width = ImGui::CalcTextSize(right.c_str()).x;
        const float nameEnd = lineStart + ImGui::CalcTextSize(row.name.c_str()).x + 12;
        if(nameEnd + width > lineEnd) {   // too long with the maker: the build alone
            right = formatBadge(row);
            width = ImGui::CalcTextSize(right.c_str()).x;
        }
        if(nameEnd + width <= lineEnd) {
            ImGui::SameLine();
            ImGui::SetCursorPosX(lineEnd - width);
            ImGui::TextDisabled("%s", right.c_str());
        }
        ImGui::PopID();
    }

    void drawTooltip(const Row& row, const Library& lib) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted(row.name.c_str());
        if(!row.vendor.empty()) ImGui::TextDisabled("%s", row.vendor.c_str());
        std::string tags;
        for(const auto& t : tagsOf(row, lib)) tags += (tags.empty() ? "" : ", ") + t;
        if(!tags.empty()) ImGui::Text("Tags: %s", tags.c_str());
        if(row.kind == Kind::Unscanned) ImGui::TextDisabled("Not scanned yet: maker and type unknown");
        else if(row.kind == Kind::Failed) {
            ImGui::TextDisabled("VSTPlugin could not open it when it scanned, and refuses it since.");
            ImGui::TextDisabled("Deleting its scan cache (with the app closed) lets it try again:");
            ImGui::TextDisabled("%s", shared().file.c_str());
        }
        else {
            ImGui::Text("%d in, %d out, %d parameters%s", row.inChannels, row.outChannels, row.numParameters,
                        row.editor ? "" : ", no editor window");
        }
        for(const auto& v : row.variants) {
            ImGui::TextDisabled("%s%s", v.path.c_str(), v.failed ? "  (scan failed)" : v.scanned ? "" : "  (not scanned)");
        }
        ImGui::TextDisabled("Right-click: favourite, tags, build");
        ImGui::EndTooltip();
    }

    void drawContextMenu(const Row& row, Library& lib) {
        if(!ImGui::BeginPopupContextItem("##menu")) return;
        const bool favourite = lib.favourites.count(row.id) > 0;
        if(ImGui::MenuItem("Favourite", nullptr, favourite)) {
            if(favourite) lib.favourites.erase(row.id); else lib.favourites.insert(row.id);
            lib.save();
        }
        if(row.variants.size() > 1) {
            ImGui::Separator();
            const auto wanted = lib.formats.find(row.id);
            const scVSTCatalog::Variant* usual = row.preferred(wanted == lib.formats.end() ? "" : wanted->second);
            for(const auto& v : row.variants) {
                const char* name = v.vst3 ? "Load VST3 build" : "Load VST2 build";
                if(ImGui::MenuItem(name, nullptr, &v == usual)) {
                    pending = &row;
                    pendingFormat = v.vst3 ? "VST3" : "VST2";
                }
            }
        }
        ImGui::Separator();
        if(ImGui::BeginMenu("Tags")) {
            std::vector<std::string> mine = tagsOf(row, lib);
            bool changed = false;
            for(const auto& tag : allTags(lib)) {
                const auto at = std::find(mine.begin(), mine.end(), tag);
                bool on = at != mine.end();
                if(ImGui::MenuItem(tag.c_str(), nullptr, &on)) {
                    if(on) mine.push_back(tag); else mine.erase(at);
                    changed = true;
                }
            }
            ImGui::Separator();
            ImGui::SetNextItemWidth(140);
            if(ImGui::InputTextWithHint("##newtag", "New tag", newTag, sizeof(newTag), ImGuiInputTextFlags_EnterReturnsTrue)) {
                const std::string tag = scVSTCatalog::trim(newTag);
                if(!tag.empty() && std::find(mine.begin(), mine.end(), tag) == mine.end()) { mine.push_back(tag); changed = true; }
                newTag[0] = 0;
            }
            if(lib.tags.count(row.id)) {
                ImGui::Separator();
                if(ImGui::MenuItem("Back to automatic tags")) { lib.tags.erase(row.id); lib.save(); changed = false; }
            }
            if(changed) { lib.tags[row.id] = mine; lib.save(); }
            ImGui::EndMenu();
        }
        ImGui::EndPopup();
    }

    // Every tag in use, the plugins' own and the user's
    std::vector<std::string> allTags(const Library& lib) const {
        std::set<std::string> seen;
        for(const auto& r : rows) for(const auto& t : tagsOf(r, lib)) seen.insert(t);
        for(const auto& entry : lib.tags) for(const auto& t : entry.second) seen.insert(t);
        return std::vector<std::string>(seen.begin(), seen.end());
    }

    // ── The two views ───────────────────────────────────────────────────────

    // Typing: one ranked list; arrows move, Enter loads
    void drawSearch(Library& lib, const Row* currentRow, bool enter) {
        // Ranked again only when the query, the filter, the rows or the library change
        if(!searchCache.valid || searchCache.query != query || searchCache.filter != filter
           || searchCache.rowsBuilt != rowsBuilt || searchCache.libRevision != lib.revision) {
            auto& found = searchCache.hits;
            found.clear();
            for(const auto& r : rows) {
                if(!passesFilter(r, lib)) continue;
                const int score = scVSTCatalog::matchScore(r, tagsOf(r, lib), query);
                if(score < 0) continue;
                // What can be loaded with confidence comes first
                const int trust = r.kind == Kind::Failed ? -1000 : 0;
                found.push_back({score + trust + (lib.favourites.count(r.id) ? 20 : 0), &r});
            }
            std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
            searchCache.valid = true;
            searchCache.query = query;
            searchCache.filter = filter;
            searchCache.rowsBuilt = rowsBuilt;
            searchCache.libRevision = lib.revision;
        }
        const auto& hits = searchCache.hits;
        if(hits.empty()) { ImGui::TextDisabled("No plugin matches"); return; }

        // Only while this window has the keyboard: the arrows are the canvas's too
        if(ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
            if(ImGui::IsKeyPressed(ImGuiKey_DownArrow)) { ++cursor; cursorMoved = true; }
            if(ImGui::IsKeyPressed(ImGuiKey_UpArrow)) { --cursor; cursorMoved = true; }
        }
        cursor = std::max(0, std::min(cursor, (int)hits.size() - 1));
        if(enter) { pending = hits[cursor].second; pendingFormat.clear(); }

        for(int i = 0; i < (int)hits.size(); ++i) drawRow(*hits[i].second, lib, currentRow, i == cursor);
    }

    // Not typing: favourites, recents, then the kinds, folded
    void drawBrowse(Library& lib, const Row* currentRow) {
        const BrowseCache& b = browseLists(lib);
        if(filter == 0 || filter == 4) {
            if(filter == 4) {
                if(b.favourites.empty()) ImGui::TextDisabled("No favourites yet: click the dot beside a plugin");
                for(const Row* r : b.favourites) drawRow(*r, lib, currentRow);
                return;
            }
            if(!b.favourites.empty() && ImGui::CollapsingHeader("Favourites", ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::PushID("favourites");
                for(const Row* r : b.favourites) drawRow(*r, lib, currentRow);
                ImGui::PopID();
            }
            if(!b.recents.empty() && ImGui::CollapsingHeader("Recent", ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::PushID("recents");
                for(const Row* r : b.recents) drawRow(*r, lib, currentRow);
                ImGui::PopID();
            }
        }

        for(const KindList& k : b.kinds) {
            // One kind on its own needs no header to fold
            const bool single = filter >= 1 && filter <= 3;
            if(single || ImGui::CollapsingHeader(k.header.c_str())) {
                ImGui::PushID((int)k.kind);
                drawFolded(k, lib, currentRow);
                ImGui::PopID();
            }
        }
    }

    // A kind's plugins, folded by maker or by tag (see browseLists)
    void drawFolded(const KindList& k, Library& lib, const Row* currentRow) {
        if(k.groups.empty()) { for(const Row* r : k.loose) drawRow(*r, lib, currentRow); return; }
        for(const auto& group : k.groups) {
            // Open the fold that holds the plugin in use
            bool holdsCurrent = false;
            for(const Row* r : group.rows) holdsCurrent = holdsCurrent || r == currentRow;
            if(ImGui::TreeNodeEx(group.label.c_str(), holdsCurrent ? ImGuiTreeNodeFlags_DefaultOpen : 0)) {
                for(const Row* r : group.rows) drawRow(*r, lib, currentRow);
                ImGui::TreePop();
            }
        }
        if(!k.loose.empty()) {
            if(ImGui::TreeNodeEx(k.looseLabel.c_str())) {
                for(const Row* r : k.loose) drawRow(*r, lib, currentRow);
                ImGui::TreePop();
            }
        }
    }

    // The browse lists, built again only when the filter, the rows or the
    // library (favourites, recents, tags, by maker / by tag) change. A maker
    // with only a plugin or two is not worth a fold: those are listed after the folders.
    const BrowseCache& browseLists(const Library& lib) {
        BrowseCache& b = browseCache;
        if(b.valid && b.filter == filter && b.rowsBuilt == rowsBuilt && b.libRevision == lib.revision && b.byTag == lib.byTag)
            return b;
        b = BrowseCache();
        b.valid = true;
        b.filter = filter;
        b.rowsBuilt = rowsBuilt;
        b.libRevision = lib.revision;
        b.byTag = lib.byTag;

        if(filter == 0 || filter == 4) {
            for(const auto& r : rows) if(lib.favourites.count(r.id)) b.favourites.push_back(&r);
            if(filter == 4) return b;
            std::map<std::string, const Row*> byId;
            for(const auto& r : rows) byId[r.id] = &r;
            for(const auto& id : lib.recents) {
                const auto it = byId.find(id);
                if(it != byId.end()) b.recents.push_back(it->second);
            }
        }

        static const Kind kinds[] = {Kind::Instrument, Kind::Effect, Kind::Spatial, Kind::Unscanned, Kind::Failed};
        for(const Kind kind : kinds) {
            std::vector<const Row*> list;
            for(const auto& r : rows) if(r.kind == kind && passesFilter(r, lib)) list.push_back(&r);
            if(list.empty()) continue;
            KindList k;
            k.kind = kind;
            k.header = std::string(scVSTCatalog::kindName(kind)) + " (" + std::to_string(list.size()) + ")###kind"
                     + std::to_string((int)kind);
            std::map<std::string, std::vector<const Row*>> groups;
            for(const Row* r : list) {
                if(lib.byTag) {
                    const auto& tags = tagsOf(*r, lib);
                    if(tags.empty()) k.loose.push_back(r);
                    for(const auto& t : tags) groups[t].push_back(r);
                } else if(r->vendor.empty()) k.loose.push_back(r);
                else groups[r->vendor].push_back(r);
            }
            const size_t smallest = lib.byTag ? 1 : 3;
            for(auto it = groups.begin(); it != groups.end();) {
                if(it->second.size() < smallest) {
                    k.loose.insert(k.loose.end(), it->second.begin(), it->second.end());
                    it = groups.erase(it);
                } else ++it;
            }
            if(!groups.empty()) {
                std::sort(k.loose.begin(), k.loose.end(), [](const Row* a, const Row* b) {
                    return scVSTCatalog::lower(a->name) < scVSTCatalog::lower(b->name);
                });
                for(auto& group : groups) {
                    Group g;
                    g.label = group.first + " (" + std::to_string(group.second.size()) + ")###" + group.first;
                    g.rows = std::move(group.second);
                    k.groups.push_back(std::move(g));
                }
                const char* rest = lib.byTag ? "Untagged" : "Other makers";
                k.looseLabel = std::string(rest) + " (" + std::to_string(k.loose.size()) + ")###rest";
            }
            b.kinds.push_back(std::move(k));
        }
        return b;
    }

    void drawFooter(const Host& host) {
        Shared& s = shared();
        const int unscanned = unscannedCount;
        const uint64_t now = ofGetElapsedTimeMillis();
        if(s.scanningUntil > now) {
            ImGui::TextDisabled("Scanning... the list fills in when the server has finished");
            if(host.stopScan) {
                ImGui::SameLine();
                if(ImGui::SmallButton("Stop")) { host.stopScan(); s.scanningUntil = 0; }
            }
            return;
        }
        ImGui::TextDisabled("%d plugins", (int)rows.size());
        if(unscanned == 0) return;
        ImGui::SameLine();
        ImGui::TextDisabled("| %d not scanned", unscanned);
        if(!host.scan) return;
        ImGui::SameLine();
        if(ImGui::SmallButton("Scan them...")) ImGui::OpenPopup("Scan plugins");
        if(ImGui::IsItemHovered()) ImGui::SetTooltip("Learn the maker and type of the plugins not scanned yet");

        // Asked first: a scan can leave a plugin refused
        if(ImGui::BeginPopupModal("Scan plugins", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26);
            ImGui::Text("The server will open each of the %d plugins it has not scanned, one at a time, "
                        "to learn its maker and type. This can take several minutes.", unscanned);
            ImGui::Spacing();
            ImGui::TextUnformatted("A plugin that fails to open, or takes longer than 90 seconds (a licence "
                                   "window, a large library), is black-listed by VSTPlugin: it then shows under "
                                   "\"Failed to scan\" and cannot be loaded until VSTPlugin's scan cache is deleted:");
            ImGui::TextDisabled("%s", s.file.empty() ? cacheFolder().c_str() : s.file.c_str());
            ImGui::PopTextWrapPos();
            ImGui::Spacing();
            if(ImGui::Button("Scan")) {
                host.scan();
                s.scanningUntil = now + 30 * 60 * 1000;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if(ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }

    std::vector<std::string> diskPaths;
    std::vector<Row> rows;
    int builtGeneration = -1;
    int rowsBuilt = 0;         // counts the rebuilds of `rows`
    int unscannedCount = 0;

    // The lists drawn, kept between frames (see drawSearch, browseLists)
    struct SearchCache {
        bool valid = false;
        std::string query;
        int filter = -1, rowsBuilt = -1;
        uint64_t libRevision = 0;
        std::vector<std::pair<int, const Row*>> hits;
    } searchCache;
    BrowseCache browseCache;

    bool open = false;
    bool justOpened = false;
    char query[96] = {0};
    char newTag[48] = {0};
    std::string lastQuery;
    int filter = 0;            // All, Instruments, Effects, Spatial, Favourites
    int cursor = 0;            // the highlighted search hit
    bool cursorMoved = false;

    // What was clicked this frame, loaded once the list is drawn
    const Row* pending = nullptr;
    std::string pendingFormat;

    std::string labelPath, labelKey, labelText;
    int labelGeneration = -1;
};
