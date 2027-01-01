//
//  scSplice.h
//  ofxOceanodeSuperCollider
//
//  The "Splice" source of scSampleBrowser: the user's own Splice library, as
//  the Splice desktop app keeps it on this machine. Header-only.
//
//  Splice has no public API. What it does keep locally:
//    ~/Library/Application Support/com.splice.Splice/users/default/<user>/
//        sounds.db      SQLite: one row per sound in the library (bought, so
//                       maybe not on disk): filename, local_path, bpm,
//                       audio_key, chord_type, sample_type, tags, pack...
//        settings.json  splice_folder: where the app downloads to
//  It is read read-only with macOS's own sqlite3 command (no library to link
//  into every app), on a worker, again whenever the database changes: a
//  sound downloaded in Splice (its app or its plugin) shows up here within a
//  few seconds, marked NEW and listed first.
//
//  A sound whose local_path is gone (moved by hand, or never downloaded) is
//  looked for by file name under the Splice folder and the extra folders
//  the user adds here; one found nowhere is listed greyed out.
//
//  The schema is Splice's and undocumented: any failure leaves an empty list
//  and a status line saying why, never a crash.
//
//  Used (drag, Enter, double-click) → copied to <Samples>/Splice/<file name>,
//  so patches and the timeline never point into the Splice folder (which the
//  user may move or empty); a timeline save then embeds it in the preset.
//  User data (extra folders) is per machine:
//    ~/Library/Application Support/Oceanode/splice_browser.json
//

#pragma once

#include "ofMain.h"
#include "imgui.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <unordered_map>
#include <vector>

namespace scSplice {

struct Sound {
    long long   id = 0;
    std::string fileName;    // as Splice names it
    std::string path;        // on this machine; empty when not found
    std::string pack, tags, type, key;   // type: "loop" / "oneshot"
    float       bpm = 0;
    int         durationMs = 0;
    std::string purchasedAt;
    bool        isNew = false;   // appeared since this panel first read the library
};

namespace detail {
namespace fs = std::filesystem;

inline std::string home() { const char* h = getenv("HOME"); return h ? h : ""; }

inline std::string shellQuote(const std::string& s) {
    std::string out = "'";
    for(char c : s) out += (c == '\'') ? std::string("'\\''") : std::string(1, c);
    return out + "'";
}

// The Splice user folder whose sounds.db changed last (one per account).
inline std::string userFolder() {
    std::error_code ec;
    const fs::path root = fs::path(home()) / "Library/Application Support/com.splice.Splice/users/default";
    std::string best;
    fs::file_time_type bestTime{};
    for(auto it = fs::directory_iterator(root, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        const fs::path db = it->path() / "sounds.db";
        if(!fs::exists(db, ec)) continue;
        const auto t = fs::last_write_time(db, ec);
        if(best.empty() || t > bestTime) { best = it->path().string(); bestTime = t; }
    }
    return best;
}

// A signature of the database files: changes when Splice writes to it.
inline std::string dbSignature(const std::string& folder) {
    std::string sig;
    for(const char* name : {"sounds.db", "sounds.db-wal"}) {
        struct stat st{};
        if(stat((folder + "/" + name).c_str(), &st) == 0)
            sig += std::to_string(st.st_size) + ":" + std::to_string(st.st_mtimespec.tv_sec) + "." +
                   std::to_string(st.st_mtimespec.tv_nsec) + ";";
    }
    return sig;
}

inline std::string runCapture(const std::string& command, int& status) {
    std::string out;
    FILE* pipe = popen(command.c_str(), "r");
    if(!pipe) { status = -1; return out; }
    char buf[8192];
    size_t n;
    while((n = fread(buf, 1, sizeof(buf), pipe)) > 0) out.append(buf, n);
    status = pclose(pipe);
    return out;
}

inline std::string keyName(const std::string& key, const std::string& chord) {
    if(key.empty()) return "";
    std::string k = key;
    k[0] = (char)std::toupper((unsigned char)k[0]);
    if(chord == "minor") k += "m";
    return k;
}

inline std::string prefsPath() {
    return (fs::path(home()) / "Library/Application Support/Oceanode/splice_browser.json").string();
}

// Reads Splice's database (any thread, blocking: sqlite3 and, with
// `rescanFiles`, a walk of the Splice folder and `extraFolders` into
// `fileIndex`, file name -> path). `rows`: newest bought first; `message`:
// a status line; `downloads`: where Splice downloads to.
inline void readLibrary(const std::string& dir, const std::vector<std::string>& extraFolders,
                        std::unordered_map<std::string, std::string>& fileIndex, bool rescanFiles,
                        std::vector<Sound>& rows, std::string& message, std::string& downloads) {
    // Where Splice downloads to (its own setting), else its default.
    downloads = (fs::path(home()) / "Splice").string();
    {
        const ofJson settings = ofLoadJson(dir + "/settings.json");
        if(settings.is_object() && settings.contains("splice_folder") && settings["splice_folder"].is_string() &&
           !settings["splice_folder"].get<std::string>().empty())
            downloads = settings["splice_folder"].get<std::string>();
    }
    // Read-only, and through the WAL: a download Splice has not
    // checkpointed yet is in sounds.db-wal.
    const std::string uri = "file:" + dir + "/sounds.db?mode=ro";
    const std::string sql =
        "select s.id, s.filename, s.local_path, s.bpm, s.audio_key, s.chord_type, s.sample_type, s.tags, "
        "s.duration, s.purchased_at, p.name as pack from samples s left join packs p on p.uuid = s.pack_uuid "
        "order by s.purchased_at desc, s.id desc";
    int code = 0;
    const std::string out = runCapture("/usr/bin/sqlite3 -readonly -json " + shellQuote(uri) + " " +
                                       shellQuote(sql) + " 2>&1", code);
    ofJson json;
    bool ok = code == 0;
    if(ok) {
        try { json = out.empty() ? ofJson::array() : ofJson::parse(out); }
        catch(...) { ok = false; }
    }
    // File names to paths: the Splice folder and the user's extra folders.
    if(rescanFiles) {
        std::unordered_map<std::string, std::string> index;
        std::vector<std::string> roots = extraFolders;
        roots.insert(roots.begin(), downloads);
        for(const auto& root : roots) {
            std::error_code ec;
            for(auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec);
                !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if(!it->is_regular_file(ec)) continue;
                index.emplace(it->path().filename().string(), it->path().string());
            }
        }
        fileIndex = std::move(index);
    }
    if(ok && json.is_array()) {
        auto str = [](const ofJson& j, const char* k) {
            return j.contains(k) && j[k].is_string() ? j[k].get<std::string>() : std::string();
        };
        int onDisk = 0;
        for(const auto& r : json) {
            Sound s;
            s.id = r.contains("id") && r["id"].is_number() ? r["id"].get<long long>() : 0;
            s.fileName = str(r, "filename");
            s.pack = str(r, "pack");
            s.tags = str(r, "tags");
            s.type = str(r, "sample_type");
            s.key = keyName(str(r, "audio_key"), str(r, "chord_type"));
            s.bpm = r.contains("bpm") && r["bpm"].is_number() ? r["bpm"].get<float>() : 0;
            s.durationMs = r.contains("duration") && r["duration"].is_number() ? r["duration"].get<int>() : 0;
            s.purchasedAt = str(r, "purchased_at");
            std::error_code ec;
            const std::string local = str(r, "local_path");
            if(!local.empty() && fs::exists(local, ec)) s.path = local;
            else {
                const auto found = fileIndex.find(s.fileName);
                if(found != fileIndex.end() && fs::exists(found->second, ec)) s.path = found->second;
            }
            if(!s.path.empty()) ++onDisk;
            rows.push_back(std::move(s));
        }
        message = ofToString(rows.size()) + " sounds in your Splice library, " + ofToString(onDisk) + " on this disk";
    } else {
        message = "Could not read Splice's library (" + (out.empty() ? std::string("sqlite3 failed") : out.substr(0, 160)) + ")";
    }
}

} // namespace detail

// The folders the user added in the panel (Folders...), where moved sounds are looked for.
inline std::vector<std::string> loadExtraFolders() {
    std::vector<std::string> folders;
    const ofJson j = ofLoadJson(detail::prefsPath());
    if(j.is_object() && j.contains("folders") && j["folders"].is_array())
        for(const auto& f : j["folders"]) if(f.is_string()) folders.push_back(f.get<std::string>());
    return folders;
}

// Whether a sound fits a search: every word in its name, tags, pack, key or
// bpm (any case); typeFilter 0 any, 1 loops, 2 one-shots.
inline bool matches(const Sound& s, const std::vector<std::string>& words, int typeFilter) {
    if(typeFilter == 1 && s.type != "loop") return false;
    if(typeFilter == 2 && s.type != "oneshot") return false;
    const std::string hay = ofToLower(s.fileName + " " + s.tags + " " + s.pack + " " + s.key + " " +
                                      (s.bpm > 0 ? ofToString(s.bpm) : std::string()));
    for(const auto& w : words) if(hay.find(w) == std::string::npos) return false;
    return true;
}

// The sound's copy in <samplesDir>/Splice (made if missing), so patches and
// presets never point into the Splice folder; the original's path when the
// copy cannot be made.
// Where that copy is or will be, and whether it still has to be made
// (`needsCopy`). No file is written here: quick enough for the UI thread.
inline std::string keepTarget(const std::string& path, const std::string& samplesDir, bool& needsCopy) {
    namespace fs = std::filesystem;
    std::error_code ec;
    needsCopy = false;
    const fs::path dir = fs::path(samplesDir) / "Splice";
    fs::path dest = dir / fs::path(path).filename();
    if(fs::exists(dest, ec)) {
        if(fs::file_size(dest, ec) == fs::file_size(path, ec)) return dest.string();
        // Another sound of the same name is kept there already (a preset may
        // play it): this one gets a name of its own, the same at every ask.
        char tag[12];
        snprintf(tag, sizeof(tag), "-%08x", (unsigned)(std::hash<std::string>{}(path) & 0xffffffffu));
        dest = dir / (dest.stem().string() + tag + dest.extension().string());
        if(fs::exists(dest, ec) && fs::file_size(dest, ec) == fs::file_size(path, ec)) return dest.string();
    }
    needsCopy = true;
    return dest.string();
}
// The copy itself (keepTarget's `dest`); false when it could not be made.
inline bool copyKept(const std::string& path, const std::string& dest) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(fs::path(dest).parent_path(), ec);
    fs::copy_file(path, dest, fs::copy_options::overwrite_existing, ec);
    if(ec) ofLogWarning("scSplice") << "could not copy " << path << " to " << dest << ": " << ec.message();
    return !ec;
}
inline std::string keepCopy(const std::string& path, const std::string& samplesDir) {
    bool needsCopy = false;
    const std::string dest = keepTarget(path, samplesDir, needsCopy);
    return !needsCopy || copyKept(path, dest) ? dest : path;
}

// The library as read from Splice's database, refreshed on a worker.
class Library {
public:
    ~Library() { if(worker.joinable()) worker.join(); }

    // Main thread, every frame the panel is drawn: starts a read when the
    // database changed (checked every two seconds) and takes a finished one.
    void poll(const std::vector<std::string>& extraFolders) {
        if(finished.exchange(false)) {
            if(worker.joinable()) worker.join();
            std::lock_guard<std::mutex> lock(mutex);
            std::set<long long> before;
            for(const auto& s : sounds) before.insert(s.id);
            for(auto& s : incoming) {
                // New since the first read, or already marked so.
                const bool known = before.count(s.id) > 0;
                s.isNew = haveRead && (!known || newIds.count(s.id) > 0);
                if(s.isNew) newIds.insert(s.id);
            }
            sounds = std::move(incoming);
            incoming.clear();
            status = incomingStatus;
            haveRead = haveRead || !sounds.empty();
            ++generation;
        }
        const float now = ofGetElapsedTimef();
        if(reading || (now - lastCheck < 2.0f && !rescanRequested)) return;
        lastCheck = now;
        if(folder.empty()) folder = detail::userFolder();
        if(folder.empty()) {
            status = "Splice is not installed here (no library in ~/Library/Application Support/com.splice.Splice).";
            return;
        }
        const std::string sig = detail::dbSignature(folder);
        if(sig == signature && !rescanRequested) return;
        signature = sig;
        const bool rescan = rescanRequested || fileIndex.empty();
        rescanRequested = false;
        reading = true;
        if(worker.joinable()) worker.join();
        worker = std::thread([this, dir = folder, extraFolders, rescan] { read(dir, extraFolders, rescan); });
    }

    void rescan() { rescanRequested = true; }
    bool isReading() const { return reading; }
    int  getGeneration() const { return generation; }
    const std::vector<Sound>& getSounds() const { return sounds; }
    const std::string& getStatus() const { return status; }
    const std::string& getSpliceFolder() const { return spliceFolder; }

private:
    void read(const std::string& dir, const std::vector<std::string>& extraFolders, bool rescanFiles) {
        std::vector<Sound> rows;
        std::string message, downloads;
        detail::readLibrary(dir, extraFolders, fileIndex, rescanFiles, rows, message, downloads);
        {
            std::lock_guard<std::mutex> lock(mutex);
            incoming = std::move(rows);
            incomingStatus = message;
            spliceFolder = downloads;
        }
        // (In this order: poll() joins on `finished`, and starts no new
        // read while `reading`.)
        finished = true;
        reading = false;
    }

    std::thread worker;
    std::mutex mutex;
    std::atomic<bool> reading{false}, finished{false};
    std::vector<Sound> sounds, incoming;
    std::string status = "Reading your Splice library...", incomingStatus, spliceFolder;
    std::string folder, signature;
    std::unordered_map<std::string, std::string> fileIndex;   // worker only
    std::set<long long> newIds;
    bool haveRead = false, rescanRequested = false;
    float lastCheck = -100.0f;
    int generation = 0;
};

class Panel {
public:
    struct Host {
        std::function<void(const std::string&)> preview;      // play a local file
        std::function<void()>                   stopPreview;
        std::function<void(const std::string&)> activate;     // may be empty
        std::string                             payloadType;
        std::vector<std::string>                extensions;   // listed file types (".wav"...)
    };

    // `samplesDir`: the folder that gets the Splice/ subfolder
    void draw(const Host& host, const std::string& samplesDir) {
        if(!prefsLoaded) loadPrefs();
        library.poll(extraFolders);

        // ── Top: Splice itself, and where else to look ───────────────────────
        if(ImGui::Button("Open Splice")) ofSystem("open -a Splice");
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Browse and download in the Splice app: what you download shows up\n"
                              "here within a few seconds, marked NEW, at the top of the list.");
        ImGui::SameLine();
        if(ImGui::Button("Folders...")) ImGui::OpenPopup("##spliceFolders");
        if(ImGui::IsItemHovered())
            ImGui::SetTooltip("Folders where you moved Splice sounds: a sound missing from the\n"
                              "Splice folder is looked for there by its file name.");
        drawFoldersPopup();
        ImGui::SameLine();
        ImGui::BeginDisabled(library.isReading());
        if(ImGui::Button(library.isReading() ? "Reading..." : "Rescan")) library.rescan();
        ImGui::EndDisabled();
        ImGui::TextDisabled("%s", library.getStatus().c_str());

        // ── Filters ──────────────────────────────────────────────────────────
        const float typeW = ImGui::CalcTextSize("One-shots").x + ImGui::GetFrameHeight() + ImGui::GetStyle().FramePadding.x * 2;
        ImGui::SetNextItemWidth(std::max(40.0f, ImGui::GetContentRegionAvail().x - typeW - ImGui::GetStyle().ItemSpacing.x));
        bool changed = ImGui::InputTextWithHint("##spliceQuery", "name, tag, pack, key, bpm", query, sizeof(query));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(typeW);
        static const char* types[] = {"All", "Loops", "One-shots"};
        changed |= ImGui::Combo("##spliceType", &typeFilter, types, 3);
        changed |= ImGui::Checkbox("On this disk only", &onDiskOnly);
        if(changed || shownGeneration != library.getGeneration()) filter(host.extensions);
        ImGui::Separator();

        // ── The list ─────────────────────────────────────────────────────────
        const auto& sounds = library.getSounds();
        std::string activatePath;
        if(ImGui::BeginTable("##spliceList", 4, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
                             ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 4.0f);
            ImGui::TableSetupColumn("BPM", ImGuiTableColumnFlags_WidthStretch, 0.6f);
            ImGui::TableSetupColumn("Key", ImGuiTableColumnFlags_WidthStretch, 0.5f);
            ImGui::TableSetupColumn("Pack", ImGuiTableColumnFlags_WidthStretch, 2.0f);
            ImGui::TableHeadersRow();
            // Keyboard: Up/Down audition, Enter uses.
            if((ImGui::IsWindowFocused() || ImGui::IsWindowHovered()) && !ImGui::GetIO().WantTextInput) {
                const int n = (int)shown.size();
                int moved = -1;
                if(ImGui::IsKeyPressed(ImGuiKey_DownArrow) && n > 0) moved = std::min(selected + 1, n - 1);
                if(ImGui::IsKeyPressed(ImGuiKey_UpArrow) && n > 0) moved = std::max(selected - 1, 0);
                if(moved >= 0) {
                    selected = moved;
                    scrollToSelected = true;
                    const auto& s = sounds[shown[selected]];
                    if(!s.path.empty() && host.preview) host.preview(s.path);
                }
                if(ImGui::IsKeyPressed(ImGuiKey_Enter) && selected >= 0 && selected < n && host.activate) {
                    const auto& s = sounds[shown[selected]];
                    if(!s.path.empty()) activatePath = keepToUse(s, samplesDir);
                }
            }
            ImGuiListClipper clipper;
            clipper.Begin((int)shown.size());
            if(scrollToSelected && selected >= 0) clipper.IncludeItemByIndex(selected);
            while(clipper.Step()) {
                for(int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                    const auto& s = sounds[shown[row]];
                    ImGui::PushID(row);
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    const bool available = !s.path.empty();
                    if(!available) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                    const std::string label = (s.isNew ? "NEW  " : "") + s.fileName;
                    if(ImGui::Selectable(label.c_str(), row == selected,
                                         ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
                        selected = row;
                        if(available && host.preview) host.preview(s.path);
                        if(available && host.activate && ImGui::IsMouseDoubleClicked(0)) activatePath = keepToUse(s, samplesDir);
                    }
                    if(scrollToSelected && row == selected) { ImGui::SetScrollHereY(0.5f); scrollToSelected = false; }
                    if(available && ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
                        // The copy in Samples/Splice is what is dropped (made once, small files).
                        if(dragKept.first != s.id) dragKept = {s.id, keep(s, samplesDir)};
                        ImGui::SetDragDropPayload(host.payloadType.c_str(), dragKept.second.c_str(), dragKept.second.size() + 1);
                        ImGui::TextUnformatted(("  " + s.fileName).c_str());
                        ImGui::EndDragDropSource();
                    }
                    if(ImGui::IsItemHovered() && !ImGui::IsMouseDragging(0)) {
                        std::string tip = s.fileName + "\n" + (s.type == "oneshot" ? "one-shot" : s.type) +
                                          (s.durationMs > 0 ? ", " + ofToString(s.durationMs / 1000.0f, 2) + " s" : "");
                        if(!s.tags.empty()) tip += "\n" + s.tags;
                        tip += "\n" + (available ? s.path : std::string("Not on this disk: download it in Splice, or add the folder you moved it to (Folders...)."));
                        ImGui::SetTooltip("%s", tip.c_str());
                    }
                    if(!available) ImGui::PopStyleColor();
                    ImGui::TableNextColumn();
                    if(s.bpm > 0) ImGui::TextDisabled("%g", s.bpm);
                    ImGui::TableNextColumn();
                    ImGui::TextDisabled("%s", s.key.c_str());
                    ImGui::TableNextColumn();
                    ImGui::TextDisabled("%s", s.pack.c_str());
                    ImGui::PopID();
                }
            }
            ImGui::EndTable();
        }
        if(activatePath.empty()) activatePath = usePending();
        if(!activatePath.empty() && host.activate) host.activate(activatePath);
    }

private:
    // The sound's copy in <samplesDir>/Splice (made if missing); the
    // original's path when the copy cannot be made.
    // (The copy is made on a worker: a large loop on a slow disk must not stop the window.)
    // For a drag: the copy's path at once; the file is there before the drop.
    std::string keep(const Sound& s, const std::string& samplesDir) {
        bool needsCopy = false;
        const std::string dest = keepTarget(s.path, samplesDir, needsCopy);
        if(needsCopy) dragCopies.push_back(std::async(std::launch::async, copyKept, s.path, dest));
        dragCopies.erase(std::remove_if(dragCopies.begin(), dragCopies.end(), [](std::future<bool>& f) {
            return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }), dragCopies.end());
        return dest;
    }
    // For Enter / a double click: "" while it is being copied (usePending gives it then).
    std::string keepToUse(const Sound& s, const std::string& samplesDir) {
        bool needsCopy = false;
        const std::string dest = keepTarget(s.path, samplesDir, needsCopy);
        if(!needsCopy) return dest;
        if(pendingUse.waiting) return "";   // one at a time
        pendingUse = PendingUse{s.path, dest, std::async(std::launch::async, copyKept, s.path, dest), true};
        return "";
    }
    // The sound whose copy has just ended (its original's path when the copy could not be made), else "".
    std::string usePending() {
        if(!pendingUse.waiting || pendingUse.copied.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return "";
        pendingUse.waiting = false;
        return pendingUse.copied.get() ? pendingUse.dest : pendingUse.original;
    }

    void filter(const std::vector<std::string>& extensions) {
        shownGeneration = library.getGeneration();
        const auto& sounds = library.getSounds();
        const auto words = ofSplitString(ofToLower(query), " ", true, true);
        shown.clear();
        for(int i = 0; i < (int)sounds.size(); ++i) {
            const auto& s = sounds[i];
            if(onDiskOnly && s.path.empty()) continue;
            if(!extensions.empty()) {
                const std::string ext = ofToLower(std::filesystem::path(s.fileName).extension().string());
                if(std::find(extensions.begin(), extensions.end(), ext) == extensions.end()) continue;
            }
            if(matches(s, words, typeFilter)) shown.push_back(i);
        }
        // NEW first, then the library's order (latest bought first).
        std::stable_sort(shown.begin(), shown.end(), [&](int a, int b) { return sounds[a].isNew && !sounds[b].isNew; });
        selected = -1;
    }

    void drawFoldersPopup() {
        if(!ImGui::BeginPopup("##spliceFolders")) return;
        ImGui::TextDisabled("Splice downloads to: %s", library.getSpliceFolder().c_str());
        ImGui::Separator();
        int remove = -1;
        for(int i = 0; i < (int)extraFolders.size(); ++i) {
            ImGui::PushID(i);
            if(ImGui::SmallButton("x")) remove = i;
            ImGui::SameLine();
            ImGui::TextUnformatted(extraFolders[i].c_str());
            ImGui::PopID();
        }
        if(remove >= 0) { extraFolders.erase(extraFolders.begin() + remove); savePrefs(); library.rescan(); }
        if(ImGui::Button("Add folder...")) {
            auto res = ofSystemLoadDialog("Folder with Splice sounds", true);
            if(res.bSuccess) { extraFolders.push_back(res.getPath()); savePrefs(); library.rescan(); }
        }
        ImGui::EndPopup();
    }

    void loadPrefs() {
        prefsLoaded = true;
        extraFolders = loadExtraFolders();
    }
    void savePrefs() {
        ofJson j;
        j["folders"] = extraFolders;
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(detail::prefsPath()).parent_path(), ec);
        ofSavePrettyJson(detail::prefsPath(), j);
    }

    // One library for every browser: the database is read once, not once per window.
    static Library& sharedLibrary() { static Library one; return one; }
    Library& library = sharedLibrary();
    // A sound being copied into Samples/Splice for Enter / a double click: used once the copy is there
    struct PendingUse { std::string original, dest; std::future<bool> copied; bool waiting = false; } pendingUse;
    std::vector<std::future<bool>> dragCopies;   // copies started by a drag (kept until they end)
    std::vector<std::string> extraFolders;
    bool prefsLoaded = false;
    char query[128] = {};
    int typeFilter = 0;
    bool onDiskOnly = true;
    std::vector<int> shown;
    int shownGeneration = -1;
    int selected = -1;
    bool scrollToSelected = false;
    std::pair<long long, std::string> dragKept{-1, ""};
};

} // namespace scSplice
