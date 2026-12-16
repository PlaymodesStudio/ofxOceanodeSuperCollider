#pragma once
//
//  scBoxControls.h
//  ofxOceanodeSuperCollider
//
//  A Box's control registry: every editor control by its key, and which of them
//  are published to the node. Publishing adds the control itself to the node
//  (under a "Published" separator, a combo as a dropdown), so the window and
//  the node edit the same parameter. Unpublishing refuses while a cable uses
//  it. The window's widgets mark a published control and open its right-click
//  menu (typed value, publish / unpublish, timeline and MIDI, Modulate).
//
//      controls.setup(this, &timeline, &dropdowns, "##fm", [this](const std::string& k){ mod.modulateMenu(k); });
//      controls.add(cutoff);                      // in the Box's reg()
//      for(const auto& c : controls) j[c.key] = c.save();
//      controls.savePublished(j, "fmBoxPublished");   controls.loadPublished(j, "fmBoxPublished");
//
//  Header-only, so the app projects need no new file.
//

#include "ofxOceanodeNodeModel.h"
#include "../../../ui/scDropdowns.h"
#include "../../../ui/scTimelineMenu.h"
#include "../../../ui/scTypedValue.h"
#include "imgui.h"

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

class scBoxControls {
public:
    struct Control {
        std::string key;
        ofAbstractParameter* param = nullptr;
        std::function<std::shared_ptr<ofxOceanodeAbstractParameter>()> add;   // onto the node
        std::function<ofJson()> save;
        std::function<void(const ofJson&)> load;
        bool discrete = false;   // an int or a bool: switches in a morph, never blends
    };

    std::map<std::string, std::shared_ptr<ofxOceanodeAbstractParameter>> published;
    std::vector<std::string> publishedKeys;   // in publishing order (saved with the patch)

    // extraMenuItems: what the Box adds to every control's menu (its Modulate items)
    void setup(ofxOceanodeNodeModel* owner, scTimelineMenu* timelineMenu, scDropdowns* names,
               std::string popupId, std::function<void(const std::string&)> extraMenuItems = nullptr) {
        node = owner; timeline = timelineMenu; dropdowns = names;
        menuId = std::move(popupId); extra = std::move(extraMenuItems);
    }

    template<class T> Control& add(ofParameter<T>& p) {
        Control c;
        c.key = p.getEscapedName(); c.param = &p;
        c.discrete = std::is_same_v<T, bool> || std::is_same_v<T, int>;
        c.add = [this, &p]() { return node->addParameter(p); };
        c.save = [&p]() { return ofJson(p.get()); };
        c.load = [&p](const ofJson& j) { try { p.set(j.get<T>()); } catch(const std::exception&) {} };
        list.push_back(std::move(c));
        return list.back();
    }

    // the list, as the Boxes walk it
    std::vector<Control>::iterator begin() { return list.begin(); }
    std::vector<Control>::iterator end() { return list.end(); }
    std::vector<Control>::const_iterator begin() const { return list.begin(); }
    std::vector<Control>::const_iterator end() const { return list.end(); }
    Control& back() { return list.back(); }
    size_t size() const { return list.size(); }

    Control* find(const std::string& key) {
        auto it = std::find_if(list.begin(), list.end(), [&](const Control& c){ return c.key == key; });
        return it == list.end() ? nullptr : &*it;
    }

    // a cable uses it (in or out): it stays published
    bool connected(const std::string& key) const {
        if(connectedOverride) if(auto answer = connectedOverride(key)) return *answer;
        auto it = published.find(key);
        return it != published.end() && (it->second->hasInConnection() || it->second->hasOutConnections());
    }
    // a cable drives it: a snapshot or morph leaves it alone
    bool driven(const std::string& key) const {
        auto it = published.find(key);
        return it != published.end() && it->second->hasInConnection();
    }

    void publish(const std::string& key) {
        if(published.count(key) || node->getParameterGroup().contains(key)) return;
        Control* c = find(key); if(!c) return;
        if(!separator){ node->addSeparator("Published", ofColor(200)); separator = true; }
        published[key] = c->add();
        dropdowns->apply(key, published[key]);
        publishedKeys.push_back(key);
        node->parameterGroupChanged.notify(node);
    }
    void unpublish(const std::string& key) {
        auto it = published.find(key); if(it == published.end() || connected(key)) return;
        node->removeParameter(it->second->getName());
        published.erase(it);
        publishedKeys.erase(std::remove(publishedKeys.begin(), publishedKeys.end(), key), publishedKeys.end());
        if(published.empty() && separator){ node->removeSeparator("Published"); separator = false; }
        node->parameterGroupChanged.notify(node);
    }

    // after the control's widget: its timeline mark, and an underline when published
    void mark(const std::string& key) const {
        timeline->mark(key);
        if(published.count(key) && !timeline->isHidden(key)) {
            auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x, b.y), b, IM_COL32(106, 212, 196, 255), 2);
        }
    }
    // after the control's widget: its right-click menu
    void menu(const std::string& key) {
        if(!ImGui::BeginPopupContextItem((menuId + key).c_str())) return;
        menuItems(key);
        ImGui::EndPopup();
    }
    void menuItems(const std::string& key) {
        if(Control* c = find(key)) scTyped::jsonField(key, c->save, c->load);
        if(timeline->isHidden(key)){ if(ImGui::MenuItem("Publish to Node GUI")) timeline->reveal(key); }
        else if(published.count(key)){
            if(connected(key)) ImGui::TextDisabled("Disconnect it to unpublish");
            else if(ImGui::MenuItem("Unpublish from Node")) timeline->unpublish(key);
        } else if(!node->getParameterGroup().contains(key) && ImGui::MenuItem("Publish to Node GUI")) publish(key);
        timeline->menuItems(key);
        if(extra) extra(key);
    }

    void savePublished(ofJson& j, const std::string& name) const { j[name] = publishedKeys; }
    // the patch's published controls: the others unpublished, these published
    void loadPublished(const ofJson& j, const std::string& name) {
        std::vector<std::string> wanted;
        if(j.contains(name) && j[name].is_array())
            for(const auto& k : j[name]) if(k.is_string()) wanted.push_back(k.get<std::string>());
        const auto old = publishedKeys;
        for(const auto& k : old) if(std::find(wanted.begin(), wanted.end(), k) == wanted.end()) unpublish(k);
        for(const auto& k : wanted) publish(k);
    }

    std::vector<Control> list;
    // a control whose connection the Box knows itself (AnimaBox's Scale); no answer: the published parameter's cables
    std::function<std::optional<bool>(const std::string&)> connectedOverride;

private:
    ofxOceanodeNodeModel* node = nullptr;
    scTimelineMenu* timeline = nullptr;
    scDropdowns* dropdowns = nullptr;
    std::string menuId;
    std::function<void(const std::string&)> extra;
    bool separator = false;
};
