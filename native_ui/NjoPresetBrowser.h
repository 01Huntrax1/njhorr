// One preset browser for every kind of preset (Inspirator, Sequencer, Melodic, Tables, LFO, the synth presets): a popup over the editor with a search field, groups /
// folders, tags, favourites, recently used, audition (a click loads the preset, CANCEL puts the old state back), previous / next / random, rename, delete, move to a
// folder, save as.  A kind plugs in with a `Source` (what it has, how to load / save / rename / delete); favourites, recents and tags are kept per source in
// <root>/PresetBrowser.json.  The logic (State, filter) has no GUI and is tested by native_ui/test/pbrowser_test.cpp.
#pragma once
#include <juce_core/juce_core.h>
#include <algorithm>
#include <functional>
#include <map>
#include <vector>

namespace njo::pbrowse
{
    struct Item { juce::String id, name, group; bool user = false; bool dir = false; };   // dir: a folder row of the explorer view (id "dir:<path>")

    struct Source
    {
        juce::String key, title;                                   // key: the state file section ("insp", "seq", ...)
        juce::File root;                                           // where PresetBrowser.json lives
        std::function<std::vector<Item>()> list;
        std::function<bool (const Item&)> apply;                   // load it
        std::function<std::function<void()>()> snapshot;           // the current state: returns a function that puts it back (audition / cancel); may be empty
        std::function<void (const juce::String& name, const juce::String& group)> saveAs;   // empty: no saving
        std::function<bool (const Item&, const juce::String& newName)> rename;               // user items only; empty: not possible
        std::function<bool (const Item&)> remove;                  // user items only
        std::function<bool (const Item&, const juce::String& group)> move;                   // user items only: into a folder ("" = root)
        std::function<void()> reveal;
        juce::String moreLabel; std::function<void()> more;      // an extra button (the synth presets: the classic menu with the folder management)                              // open the folder in the file manager
        juce::String defaultName = "My preset";
        bool tree = false;                                          // explorer style: a folder tree on the left, the folders and files of the folder on the right, a path bar
        std::function<std::vector<juce::String>()> folders;         // tree: all folders (relative paths with '/'), also the empty ones
        std::function<std::vector<float> (const Item&, int buckets)> peaks;   // optional waveform preview: 2*buckets values (min, max per bucket, -1..1); empty vector = nothing to show
    };

    // favourites, recents and tags of all sources
    struct State
    {
        std::map<juce::String, juce::StringArray> fav, recent;                       // source key -> item ids (recent: newest first)
        std::map<juce::String, std::map<juce::String, juce::StringArray>> tags;     // source key -> item id -> tags
        static juce::File fileOf (const juce::File& root) { return root.getChildFile ("PresetBrowser.json"); }
        void load (const juce::File& root)
        {
            fav.clear(); recent.clear(); tags.clear();
            auto v = juce::JSON::parse (fileOf (root)); if (! v.isObject()) return;
            auto readList = [] (const juce::var& a) { juce::StringArray r; if (auto* arr = a.getArray()) for (auto& x : *arr) r.add (x.toString()); return r; };
            if (auto* o = v["fav"].getDynamicObject()) for (auto& p : o->getProperties()) fav[p.name.toString()] = readList (p.value);
            if (auto* o = v["recent"].getDynamicObject()) for (auto& p : o->getProperties()) recent[p.name.toString()] = readList (p.value);
            if (auto* o = v["tags"].getDynamicObject()) for (auto& p : o->getProperties())
                if (auto* t = p.value.getDynamicObject()) for (auto& q : t->getProperties()) tags[p.name.toString()][q.name.toString()] = readList (q.value);
        }
        void save (const juce::File& root) const
        {
            auto* o = new juce::DynamicObject(); auto list = [] (const juce::StringArray& s) { juce::Array<juce::var> a; for (auto& x : s) a.add (x); return juce::var (a); };
            auto* f = new juce::DynamicObject(); for (auto& p : fav) f->setProperty (p.first, list (p.second)); o->setProperty ("fav", juce::var (f));
            auto* r = new juce::DynamicObject(); for (auto& p : recent) r->setProperty (p.first, list (p.second)); o->setProperty ("recent", juce::var (r));
            auto* t = new juce::DynamicObject();
            for (auto& p : tags) { auto* q = new juce::DynamicObject(); for (auto& e : p.second) if (! e.second.isEmpty()) q->setProperty (e.first, list (e.second)); t->setProperty (p.first, juce::var (q)); }
            o->setProperty ("tags", juce::var (t));
            root.createDirectory(); fileOf (root).replaceWithText (juce::JSON::toString (juce::var (o)));
        }
        bool isFav (const juce::String& k, const juce::String& id) const { auto it = fav.find (k); return it != fav.end() && it->second.contains (id); }
        void toggleFav (const juce::String& k, const juce::String& id) { auto& a = fav[k]; if (a.contains (id)) a.removeString (id); else a.add (id); }
        void use (const juce::String& k, const juce::String& id) { auto& a = recent[k]; a.removeString (id); a.insert (0, id); while (a.size() > 30) a.remove (a.size() - 1); }
        juce::StringArray tagsOf (const juce::String& k, const juce::String& id) const { auto i = tags.find (k); if (i == tags.end()) return {}; auto j = i->second.find (id); return j == i->second.end() ? juce::StringArray() : j->second; }
        void setTags (const juce::String& k, const juce::String& id, const juce::String& text)
        {
            juce::StringArray t; for (auto& s : juce::StringArray::fromTokens (text.replaceCharacters (",;#", "   "), " ", {})) { auto x = s.trim().toLowerCase(); if (x.isNotEmpty() && ! t.contains (x)) t.add (x); }
            tags[k][id] = t;
        }
        void forget (const juce::String& k, const juce::String& id) { if (fav.count (k)) fav[k].removeString (id); if (recent.count (k)) recent[k].removeString (id); if (tags.count (k)) tags[k].erase (id); }
        void renamed (const juce::String& k, const juce::String& from, const juce::String& to)
        {
            for (auto* a : { &fav[k], &recent[k] }) { int i = a->indexOf (from); if (i >= 0) a->set (i, to); }
            auto& t = tags[k]; auto it = t.find (from); if (it != t.end()) { t[to] = it->second; t.erase (from); }
        }
        juce::StringArray allTags (const juce::String& k) const { juce::StringArray r; auto i = tags.find (k); if (i != tags.end()) for (auto& e : i->second) for (auto& s : e.second) r.addIfNotAlreadyThere (s); r.sort (true); return r; }
    };

    // the views of the left list
    struct View { enum Kind { All, Favorites, Recent, Group, Tag, Folder } kind = All; juce::String arg; };

    // the items a view and a search text show; every word of the query must be found in the name, the group or a tag ("#tag" = exactly that tag)
    inline std::vector<Item> filter (const std::vector<Item>& all, const State& st, const juce::String& key, const View& v, const juce::String& query)
    {
        std::vector<Item> out;
        auto words = juce::StringArray::fromTokens (query.trim().toLowerCase(), " ", {});
        for (auto& it : all)
        {
            if (v.kind == View::Favorites && ! st.isFav (key, it.id)) continue;
            if (v.kind == View::Recent) { auto r = st.recent.find (key); if (r == st.recent.end() || ! r->second.contains (it.id)) continue; }
            if (v.kind == View::Group && it.group != v.arg) continue;
            if (v.kind == View::Folder)   // the files of the folder; a search looks into the whole folder below it
            {
                const bool inside = v.arg.isEmpty() || it.group == v.arg || it.group.startsWith (v.arg + "/");
                if (query.trim().isEmpty() ? it.group != v.arg : ! inside) continue;
            }
            const auto tg = st.tagsOf (key, it.id);
            if (v.kind == View::Tag && ! tg.contains (v.arg)) continue;
            bool ok = true;
            for (auto& w : words)
            {
                if (w.isEmpty()) continue;
                if (w.startsWithChar ('#')) { if (! tg.contains (w.substring (1))) { ok = false; break; } continue; }
                if (! (it.name.toLowerCase().contains (w) || it.group.toLowerCase().contains (w) || tg.joinIntoString (" ").contains (w))) { ok = false; break; }
            }
            if (ok) out.push_back (it);
        }
        if (v.kind == View::Recent)
        {
            auto& r = st.recent.at (key);
            std::stable_sort (out.begin(), out.end(), [&] (const Item& a, const Item& b) { return r.indexOf (a.id) < r.indexOf (b.id); });
        }
        return out;
    }
}

namespace njo::pbrowse
{
    inline juce::String leafOf (const juce::String& path) { return path.contains ("/") ? path.fromLastOccurrenceOf ("/", false, false) : path; }
    inline juce::String parentOf (const juce::String& path) { return path.contains ("/") ? path.upToLastOccurrenceOf ("/", false, false) : juce::String(); }

    // every folder (with the parents of the folders of the items and the folders the source lists), sorted
    inline juce::StringArray allFolders (const std::vector<Item>& items, const std::vector<juce::String>& extra)
    {
        juce::StringArray f;
        auto addPath = [&f] (juce::String p) { while (p.isNotEmpty()) { f.addIfNotAlreadyThere (p); p = parentOf (p); } };
        for (auto& it : items) if (! it.dir) addPath (it.group);
        for (auto& e : extra) addPath (e);
        f.sort (true); return f;
    }

    // the folder rows of a folder (explorer view): its direct sub folders, sorted
    inline std::vector<Item> subFolders (const juce::StringArray& folders, const juce::String& path)
    {
        std::vector<Item> out;
        for (auto& f : folders) if (parentOf (f) == path) out.push_back ({ "dir:" + f, leafOf (f), path, false, true });
        return out;
    }
}
