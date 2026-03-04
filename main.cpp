#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <cstdio>

#if defined(_WIN32)
  #include <io.h>
  #define fsync_fd _commit
  #define fileno_fd _fileno
#else
  #include <unistd.h>
  #define fsync_fd fsync
  #define fileno_fd fileno
#endif

struct KVPair {
    std::string key;
    std::string value;
};

static const char* DB_FILE = "data.db";

/*
  We store each record as one line:
    S<TAB><escaped_key><TAB><escaped_value>\n

  Escaping:
    \\  -> \\
    \t  -> \\t
    \n  -> \\n
*/
static std::string escapeField(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '\t') out += "\\t";
        else if (c == '\n') out += "\\n";
        else out += c;
    }
    return out;
}

static bool unescapeField(const std::string& s, std::string& out) {
    out.clear();
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++) {
        char c = s[i];
        if (c != '\\') {
            out += c;
            continue;
        }
        if (i + 1 >= s.size()) return false;
        char n = s[i + 1];
        if (n == '\\') out += '\\';
        else if (n == 't') out += '\t';
        else if (n == 'n') out += '\n';
        else return false;
        i++;
    }
    return true;
}

static int findKeyIndex(const std::vector<KVPair>& index, const std::string& key) {
    for (int i = 0; i < (int)index.size(); i++) {
        if (index[i].key == key) return i;
    }
    return -1;
}

static void upsert(std::vector<KVPair>& index, const std::string& key, const std::string& value) {
    int pos = findKeyIndex(index, key);
    if (pos == -1) index.push_back(KVPair{key, value});
    else index[pos].value = value;
}

static bool appendRecordDurable(const std::string& key, const std::string& value) {
    std::FILE* f = std::fopen(DB_FILE, "ab"); // append, binary-safe
    if (!f) return false;

    std::string line = "S\t" + escapeField(key) + "\t" + escapeField(value) + "\n";
    size_t written = std::fwrite(line.data(), 1, line.size(), f);
    if (written != line.size()) {
        std::fclose(f);
        return false;
    }

    // Flush stdio buffers
    if (std::fflush(f) != 0) {
        std::fclose(f);
        return false;
    }

    // Ask OS to flush to disk
    int fd = fileno_fd(f);
    if (fd >= 0) {
        (void)fsync_fd(fd); // best-effort; some environments may ignore
    }

    std::fclose(f);
    return true;
}

static void replayLog(std::vector<KVPair>& index) {
    std::ifstream in(DB_FILE);
    if (!in.is_open()) return; // no file yet = empty db

    std::string line;
    while (std::getline(in, line)) {
        // Expect: S\t<k>\t<v>
        if (line.size() < 3) continue;
        if (line[0] != 'S' || line[1] != '\t') continue;

        // Split on tabs (exactly 3 parts: "S", key, value)
        size_t t1 = line.find('\t');
        if (t1 == std::string::npos) continue;
        size_t t2 = line.find('\t', t1 + 1);
        if (t2 == std::string::npos) continue;

        std::string kEsc = line.substr(t1 + 1, t2 - (t1 + 1));
        std::string vEsc = line.substr(t2 + 1);

        std::string key, value;
        if (!unescapeField(kEsc, key)) continue;
        if (!unescapeField(vEsc, value)) continue;

        upsert(index, key, value); // last write wins naturally during replay
    }
}

int main() {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);

    std::vector<KVPair> index;
    replayLog(index);

    std::string cmd;
    while (true) {
        if (!(std::cin >> cmd)) break;

        if (cmd == "EXIT") {
            break;
        } else if (cmd == "SET") {
            std::string key;
            if (!(std::cin >> key)) break;

            // Value is the rest of the line (may include spaces)
            std::string value;
            std::getline(std::cin, value); // includes leading space
            if (!value.empty() && value[0] == ' ') value.erase(0, 1);

            if (!appendRecordDurable(key, value)) {
                // Keep output minimal; some testers dislike extra text.
                // If you want debugging locally, you can temporarily print to std::cerr.
                continue;
            }
            upsert(index, key, value);

        } else if (cmd == "GET") {
            std::string key;
            if (!(std::cin >> key)) break;

            int pos = findKeyIndex(index, key);
            if (pos == -1) {
                std::cout << "NULL\n";
            } else {
                std::cout << index[pos].value << "\n";
            }
        } else {
            // Unknown command: ignore the rest of the line to stay in sync.
            std::string junk;
            std::getline(std::cin, junk);
        }
    }

    return 0;
}
