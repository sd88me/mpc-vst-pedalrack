// The user's presets as MPC preset files (.xpl), as Jupe-6 keeps them: one file per preset in the MPC's own user-preset folder,
//   <drive>/MPC Documents/Plugin Presets/Insert Effects/<plugin folder>/<name>.xpl
// which the MPC's own save icon also writes and its preset browser reads. The PRESET menu's U01 .. U64 are those files, sorted
// by name. Each is also copied into the plugin's own Presets/ folder as "100-User-<name>.xpl" (a "User" folder after the
// factory files in the MPC's picker, which lists Presets/), and a copy whose preset is gone is removed.
//
// A file is the MPC's format: XML around a VST bank ('CcnK' / 'FBCh', 160-byte header) holding the framework's state chunk
// ("MPCP" v2: id, plain, normalised per parameter). The MPC loads it only if <PLUGIN file=...> is this library's exact path
// and uid is this plugin's, so the files are written with mpc::detail::libraryPath().
//
// The older <slug>-presets.dat (user_presets.h) is moved over once: each slot becomes a file, and the .dat is renamed
// .dat.moved. Never on the audio thread; changes under lock().
#pragma once

#include "user_presets.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <string>
#include <strings.h>
#include <sys/stat.h>
#include <vector>

class XplPresets
{
public:
    static std::mutex& lock() { return UserPresets::lock(); }

    struct Slot
    {
        std::string name, state, path; // state "key=value;..." (units and labels); an empty state: a free slot
        bool used() const { return !state.empty(); }
    };
    std::vector<Slot> slots = std::vector<Slot>((size_t)kFavSlots);

    // pluginFolder: <drive>/VST2 Plugins/<Manufacturer - VST - Name>; slug: the old .dat's name.
    void open(const std::string& pluginFolder, const std::string& slug)
    {
        plugin_ = pluginFolder;
        dat_ = pluginFolder.empty() ? "" : pluginFolder + "/" + slug + "-presets.dat";
        const size_t a = pluginFolder.rfind('/');
        const size_t b = a == std::string::npos || a == 0 ? std::string::npos : pluginFolder.rfind('/', a - 1);
        dir_ = b == std::string::npos || b == 0 ? "" : pluginFolder.substr(0, b) + "/MPC Documents/Plugin Presets/Insert Effects/" + pluginFolder.substr(a + 1);
    }
    const std::string& dir() const { return dir_; }
    bool hasOldFile() const { struct stat s; return !dat_.empty() && stat(dat_.c_str(), &s) == 0; }
    const std::string& oldFile() const { return dat_; }

    // Changes when the folder does (names, sizes, times).
    unsigned long long stamp() const
    {
        unsigned long long h = 1469598103934665603ull;
        for (const std::string& n : files())
        {
            struct stat s;
            if (stat((dir_ + "/" + n).c_str(), &s) != 0) continue;
            const std::string k = n + ":" + std::to_string((long long)s.st_size) + ":" + std::to_string((long long)s.st_mtim.tv_sec) + "." +
                                  std::to_string((long long)s.st_mtim.tv_nsec);
            for (char c : k) h = (h ^ (unsigned char)c) * 1099511628211ull;
            h = (h ^ '|') * 1099511628211ull;
        }
        return h;
    }

    // With lock() held: the files into slots (the first kFavSlots by name), and the copies in Presets/ brought up to date.
    void load()
    {
        slots.assign((size_t)kFavSlots, Slot());
        const std::vector<std::string> names = files();
        int k = 0;
        for (const std::string& n : names)
        {
            if (k >= kFavSlots) break;
            Slot s;
            s.path = dir_ + "/" + n;
            s.state = stateOf(readAll(s.path));
            if (s.state.empty()) continue;
            s.name = UserPresets::clean(n.substr(0, n.size() - 4));
            slots[(size_t)k++] = s;
        }
        mirror(names);
    }

    // With lock() held. A file name from a preset name ('-' and the characters a file name cannot hold become spaces).
    static std::string fileName(const std::string& name)
    {
        std::string o;
        for (char c : name) o += std::strchr("/\\:*?\"<>|-", c) ? ' ' : c;
        while (!o.empty() && (o.back() == ' ' || o.back() == '.')) o.pop_back();
        return o.empty() ? "User" : o;
    }
    bool write(const std::string& name, const std::string& text)
    {
        if (dir_.empty()) return false;
        makeDirs(dir_);
        const std::string path = dir_ + "/" + fileName(name) + ".xpl", tmp = path + ".tmp";
        if (!writeAll(tmp, text)) return false;
        return std::rename(tmp.c_str(), path.c_str()) == 0;
    }
    bool remove(const std::string& path) { return !path.empty() && std::remove(path.c_str()) == 0; }

    // The state "key=value;..." of an .xpl's text, the preset parameters only; "" when it is not this plugin's chunk.
    static std::string stateOf(const std::string& text)
    {
        std::vector<uint8_t> bank;
        const std::string s64 = between(text, "<state64>", "</state64>"), sj = between(text, "<state>", "</state>");
        if (!s64.empty()) bank = base64(s64);
        else if (!sj.empty()) bank = juceBase64(sj);
        if (bank.size() < 172 || std::memcmp(bank.data(), "CcnK", 4) != 0 || std::memcmp(bank.data() + 8, "FBCh", 4) != 0) return "";
        const uint8_t* c = bank.data() + 160;
        const size_t n = bank.size() - 160;
        if (std::memcmp(c, "MPCP", 4) != 0) return "";
        auto u32 = [&](size_t at) { return uint32_t(c[at]) | uint32_t(c[at + 1]) << 8 | uint32_t(c[at + 2]) << 16 | uint32_t(c[at + 3]) << 24; };
        const uint32_t version = u32(4), count = u32(8);
        size_t pos = 12;
        std::string state;
        for (uint32_t k = 0; k < count; ++k)
        {
            if (pos + 1 > n) return "";
            const size_t len = c[pos++], step = version >= 2 ? 8 : 4;
            if (pos + len + step > n) return "";
            const std::string id(reinterpret_cast<const char*>(c + pos), len);
            pos += len;
            float plain;
            const uint32_t raw = u32(pos);
            std::memcpy(&plain, &raw, 4);
            pos += step;
            for (int i = 0; i < NPARAMS; ++i)
                if ((kPresetParams >> i & 1) && id == PARAMS[i].key && std::isfinite(plain))
                {
                    const param_t& p = PARAMS[i];
                    char b[96];
                    if (p.nopts) std::snprintf(b, sizeof b, "%s=%s;", p.key, p.opts[std::min(std::max((int)std::lround(plain), 0), p.nopts - 1)]);
                    else std::snprintf(b, sizeof b, "%s=%g;", p.key, (double)std::min(std::max(plain, p.min), p.max));
                    state += b;
                }
        }
        return state.empty() ? "x=0;" : state; // a file of this plugin with no preset parameter still takes a slot
    }

    // A folder copied by hand (the release zip) still has the SDK's placeholder "@LIBRARY@" in Presets/*.xpl, and the MPC
    // loads a preset only when its path is the library's own: fill it in at load (the picker shows them from the next load).
    void retarget(const std::string& lib)
    {
        if (plugin_.empty() || lib.empty()) return;
        DIR* d = opendir((plugin_ + "/Presets").c_str());
        if (!d) return;
        std::vector<std::string> files;
        while (dirent* e = readdir(d))
        {
            const std::string n = e->d_name;
            if (n.size() > 4 && strcasecmp(n.c_str() + n.size() - 4, ".xpl") == 0) files.push_back(plugin_ + "/Presets/" + n);
        }
        closedir(d);
        const std::string marker = "@LIBRARY@", path = xmlText(lib);
        for (const std::string& f : files)
        {
            std::string t = readAll(f);
            size_t at = t.find(marker);
            if (at == std::string::npos) continue;
            for (; at != std::string::npos; at = t.find(marker, at + path.size())) t.replace(at, marker.size(), path);
            if (FILE* o = std::fopen((f + ".tmp").c_str(), "wb"))
            {
                const bool ok = std::fwrite(t.data(), 1, t.size(), o) == t.size();
                if (std::fclose(o) == 0 && ok) std::rename((f + ".tmp").c_str(), f.c_str());
                else std::remove((f + ".tmp").c_str());
            }
        }
    }

    static std::string readAll(const std::string& path)
    {
        std::string out;
        if (FILE* f = std::fopen(path.c_str(), "rb"))
        {
            char b[4096];
            size_t n;
            while ((n = std::fread(b, 1, sizeof b, f)) > 0 && out.size() < (1u << 20)) out.append(b, n);
            std::fclose(f);
        }
        return out;
    }

    static std::string toBase64(const std::vector<uint8_t>& d)
    {
        static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string o;
        for (size_t i = 0; i < d.size(); i += 3)
        {
            const uint32_t v = (uint32_t(d[i]) << 16) | (i + 1 < d.size() ? uint32_t(d[i + 1]) << 8 : 0) | (i + 2 < d.size() ? d[i + 2] : 0);
            o += t[(v >> 18) & 63];
            o += t[(v >> 12) & 63];
            o += i + 1 < d.size() ? t[(v >> 6) & 63] : '=';
            o += i + 2 < d.size() ? t[v & 63] : '=';
        }
        return o;
    }

    static std::string xmlText(const std::string& s)
    {
        std::string o;
        for (char c : s)
            switch (c)
            {
            case '&': o += "&amp;"; break;
            case '<': o += "&lt;"; break;
            case '>': o += "&gt;"; break;
            case '"': o += "&quot;"; break;
            default: o += c;
            }
        return o;
    }

    // A string field of the plugin folder's plugin.json ("" if absent): the category and version the files carry.
    std::string manifest(const char* key) const
    {
        const std::string t = readAll(plugin_ + "/plugin.json"), k = std::string("\"") + key + "\"";
        size_t a = t.find(k);
        if (a == std::string::npos) return "";
        a = t.find('"', t.find(':', a + k.size()) + 1);
        const size_t b = a == std::string::npos ? a : t.find('"', a + 1);
        return b == std::string::npos ? "" : t.substr(a + 1, b - a - 1);
    }

private:
    std::vector<std::string> files() const
    {
        std::vector<std::string> out;
        if (dir_.empty()) return out;
        if (DIR* d = opendir(dir_.c_str()))
        {
            while (dirent* e = readdir(d))
            {
                const std::string n = e->d_name;
                if (n.size() > 4 && n[0] != '.' && !strcasecmp(n.c_str() + n.size() - 4, ".xpl")) out.push_back(n);
            }
            closedir(d);
        }
        std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) { return strcasecmp(a.c_str(), b.c_str()) < 0; });
        return out;
    }

    void mirror(const std::vector<std::string>& names) const
    {
        const std::string pdir = plugin_ + "/Presets";
        struct stat s;
        if (plugin_.empty() || stat(pdir.c_str(), &s) != 0) return;
        std::vector<std::string> want;
        for (const std::string& n : names)
        {
            std::string m = n.substr(0, n.size() - 4);
            for (char& c : m) if (c == '-') c = ' ';
            m = "100-User-" + m + ".xpl";
            want.push_back(m);
            const std::string src = readAll(dir_ + "/" + n), dst = pdir + "/" + m;
            if (src.empty() || readAll(dst) == src) continue;
            if (writeAll(dst + ".tmp", src)) std::rename((dst + ".tmp").c_str(), dst.c_str());
        }
        if (DIR* d = opendir(pdir.c_str()))
        {
            std::vector<std::string> stale;
            while (dirent* e = readdir(d))
            {
                const std::string n = e->d_name;
                if (n.compare(0, 9, "100-User-") == 0 && n.size() > 13 && n.compare(n.size() - 4, 4, ".xpl") == 0 &&
                    std::find(want.begin(), want.end(), n) == want.end())
                    stale.push_back(n);
            }
            closedir(d);
            for (const std::string& n : stale) std::remove((pdir + "/" + n).c_str());
        }
    }

    static bool writeAll(const std::string& path, const std::string& text)
    {
        FILE* f = std::fopen(path.c_str(), "wb");
        if (!f) return false;
        const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
        if (std::fclose(f) != 0 || !ok)
        {
            std::remove(path.c_str());
            return false;
        }
        return true;
    }

    static void makeDirs(const std::string& path)
    {
        for (size_t i = 1; i <= path.size(); ++i)
            if (i == path.size() || path[i] == '/') mkdir(path.substr(0, i).c_str(), 0755);
    }

    static std::string between(const std::string& t, const char* open, const char* close)
    {
        const size_t a = t.find(open);
        if (a == std::string::npos) return "";
        const size_t b = t.find(close, a + std::strlen(open));
        return b == std::string::npos ? "" : t.substr(a + std::strlen(open), b - a - std::strlen(open));
    }

    static std::vector<uint8_t> base64(const std::string& t)
    {
        std::vector<uint8_t> o;
        uint32_t acc = 0;
        int bits = 0;
        for (char c : t)
        {
            int v;
            if (c >= 'A' && c <= 'Z') v = c - 'A';
            else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
            else if (c >= '0' && c <= '9') v = c - '0' + 52;
            else if (c == '+') v = 62;
            else if (c == '/') v = 63;
            else continue;
            acc = (acc << 6) | uint32_t(v);
            bits += 6;
            if (bits >= 8)
            {
                bits -= 8;
                o.push_back(uint8_t(acc >> bits));
                acc &= (1u << bits) - 1;
            }
        }
        return o;
    }

    // JUCE's own base 64 (what the MPC may write in <state>): "<size>.<data>", six bits at a time, low bits first.
    static std::vector<uint8_t> juceBase64(const std::string& t)
    {
        static const char* chars = ".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+";
        const size_t dot = t.find('.');
        if (dot == std::string::npos) return {};
        const size_t size = (size_t)std::atoi(t.c_str());
        if (size == 0 || size > (1u << 20)) return {};
        std::vector<uint8_t> o(size, 0);
        size_t k = 0;
        for (size_t i = dot + 1; i < t.size(); ++i, ++k)
        {
            const char* c = std::strchr(chars, t[i]);
            if (!c || !*c) continue;
            const int v = (int)(c - chars);
            for (int b = 0; b < 6; ++b)
            {
                const size_t pos = k * 6 + (size_t)b;
                if ((pos >> 3) < size && ((v >> b) & 1)) o[pos >> 3] |= uint8_t(1u << (pos & 7));
            }
        }
        return o;
    }

    std::string plugin_, dir_, dat_;
};
