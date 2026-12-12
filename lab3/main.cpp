#include <iostream>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <vector>
#include <string>
#include <cstdio>  
#include <unistd.h>    
#include <openssl/evp.h>

using namespace std;
namespace fs = filesystem;

//  читаем блоками по 8 КБ (не грузим файл в память)
string compute_sha256(const fs::path& filepath) {
    ifstream file(filepath, ios::binary);
    if (!file.is_open()) return "";

    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    if (!ctx) return "";

    if (EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr) != 1) {
        EVP_MD_CTX_free(ctx);
        return "";
    }

    char buffer[8192];
    while (file.read(buffer, sizeof(buffer)) || file.gcount() > 0) {
        if (EVP_DigestUpdate(ctx, buffer, (size_t)file.gcount()) != 1) {
            EVP_MD_CTX_free(ctx);
            return "";
        }
    }

    unsigned char hash[EVP_MAX_MD_SIZE];
    unsigned int length = 0;
    if (EVP_DigestFinal_ex(ctx, hash, &length) != 1) {
        EVP_MD_CTX_free(ctx);
        return "";
    }
    EVP_MD_CTX_free(ctx);

    static const char* hex = "0123456789abcdef";
    string out;
    out.reserve(length * 2);
    for (unsigned int i = 0; i < length; ++i) {
        out += hex[hash[i] >> 4];
        out += hex[hash[i] & 0x0F];
    }
    return out;
}

// Обход каталога, поиск дубликатов, замена на жёсткие ссылки

void deduplicate_directory(const fs::path& target_dir) {
    if (!fs::exists(target_dir) || !fs::is_directory(target_dir)) {
        cerr << "Указанный путь не существует или не является директорией." << endl;
        return;
    }

    // По размеру
    unordered_map<uintmax_t, vector<fs::path>> files_by_size;

    cout << "Сканирование директории: " << target_dir << endl;

    for (const auto& entry : fs::recursive_directory_iterator(
             target_dir, fs::directory_options::skip_permission_denied)) {
        
        if (entry.is_regular_file() && !entry.is_symlink()) {
            files_by_size[entry.file_size()].push_back(entry.path());
        }
    }

    size_t replaced_count = 0;

    for (const auto& [size, candidates] : files_by_size) {
        if (candidates.size() < 2) continue;   // сравнивать не с чем

        // хэш первый 
        unordered_map<string, fs::path> seen_hashes;

        for (const auto& filepath : candidates) {
            string hash = compute_sha256(filepath);
            if (hash.empty()) continue;        // не смогли прочитать

            auto it = seen_hashes.find(hash);
            if (it == seen_hashes.end()) {
                seen_hashes[hash] = filepath;  // первый 
                continue;
            }
            const fs::path& original = it->second;

            // замена: link(tmp) + rename(tmp, filepath)
            string tmp = filepath.string() + ".tmp.dedup";

            if (::link(original.c_str(), tmp.c_str()) != 0) {
                cerr << "link failed: " << filepath << endl;
                continue;
            }
            if (::rename(tmp.c_str(), filepath.c_str()) != 0) {
                ::unlink(tmp.c_str());
                cerr << "rename failed: " << filepath << endl;
                continue;
            }
            ++replaced_count;
        }
    }

    cout << "\nЗаменено дубликатов на жесткие ссылки: "
         << replaced_count << endl;
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        cout << "Использование: " << argv[0] << " <путь_к_директории>\n";
        return 1;
    }
    deduplicate_directory(argv[1]);
    return 0;
}
