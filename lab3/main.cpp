#include <iostream>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <vector>
#include <string>
#include <iomanip>
#include <sstream>
#include <openssl/evp.h>
#include <cstring>
#include <cerrno>
#include <unistd.h>

using namespace std;
namespace fs = filesystem;

string compute_sha256(const fs::path& filepath) {
    ifstream file(filepath, ios::binary);
    if (!file.is_open()) {
        cerr << "Не удалось открыть файл: " << filepath << endl;
        return "";
    }

    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    if (!ctx) return "";

    if (EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr) != 1) {
        EVP_MD_CTX_free(ctx);
        return "";
    }

    char buffer[8192];
    while (file.read(buffer, sizeof(buffer)) || file.gcount() > 0) {
        if (EVP_DigestUpdate(ctx, buffer, static_cast<size_t>(file.gcount())) != 1) {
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

    ostringstream ss;
    for (unsigned int i = 0; i < length; ++i) {
        ss << hex << setw(2) << setfill('0') << static_cast<int>(hash[i]);
    }
    return ss.str();
}

void deduplicate_directory(const fs::path& target_dir) {
    if (!fs::exists(target_dir) || !fs::is_directory(target_dir)) {
        cerr << "Указанный путь не существует или не является директорией." << endl;
        return;
    }

    unordered_map<uintmax_t, vector<fs::path>> files_by_size;

    cout << "Сканирование директории: " << target_dir << endl;
    
    for (const auto& entry : fs::recursive_directory_iterator(target_dir, fs::directory_options::skip_permission_denied)) {
        error_code ec;
        if (entry.is_regular_file(ec) && !entry.is_symlink(ec)) {
            uintmax_t size = entry.file_size(ec);
            if (!ec) {
                files_by_size[size].push_back(entry.path());
            }
        }
    }

    size_t replaced_count = 0;

    for (const auto& [size, candidate_files] : files_by_size) {
        if (candidate_files.size() < 2) {
            continue;
        }

        unordered_map<string, fs::path> seen_hashes;

        for (const auto& filepath : candidate_files) {
            string hash = compute_sha256(filepath);
            if (hash.empty()) continue;

            auto it = seen_hashes.find(hash);
            if (it == seen_hashes.end()) {
                seen_hashes[hash] = filepath;
            } else {
                const fs::path& original_path = it->second;

                error_code ec;
                if (fs::equivalent(original_path, filepath, ec)) {
                    cout << "Уже является жесткой ссылкой: " << filepath << endl;
                    continue;
                }

                                // Атомарная замена: link(tmp) + rename(tmp, target)
                string tmp = filepath.string() + ".tmp.dedup." + to_string(::getpid());
                if (::link(original_path.c_str(), tmp.c_str()) != 0) {
                    cerr << "Не удалось создать ссылку (" << filepath << "): "
                         << strerror(errno) << endl;
                    continue;
                }
                if (::rename(tmp.c_str(), filepath.c_str()) != 0) {
                    cerr << "Не удалось заменить файл (" << filepath << "): "
                         << strerror(errno) << endl;
                    ::unlink(tmp.c_str());
                    continue;
                }
                cout << "Заменено: " << filepath << " -> " << original_path << endl;
                replaced_count++;
            }
        }
    }

    cout << "\nЗаменено дубликатов на жесткие ссылки: " << replaced_count << endl;
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        cout << "Использование: " << argv[0] << " <путь_к_директории>" << endl;
        return 1;
    }

    fs::path target_dir = argv[1];
    deduplicate_directory(target_dir);

    return 0;
}