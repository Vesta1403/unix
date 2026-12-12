#include <hiredis/hiredis.h>
#include <chrono>
#include <cctype>
#include <fstream>
#include <sstream>
#include <string>

using namespace std;

int main() {
    redisContext* c = redisConnect("redis", 6379);
    while (true) {
        redisReply* r = (redisReply*)redisCommand(c, "BRPOP text_tasks 5");
        if (!r || r->type != REDIS_REPLY_ARRAY) { freeReplyObject(r); continue; }
        string payload = r->element[1]->str;
        freeReplyObject(r);

        auto sep = payload.find('|');
        string task_id  = payload.substr(0, sep);
        string filename = payload.substr(sep + 1);

        auto t0 = chrono::high_resolution_clock::now();
        ifstream f("/files/" + filename, ios::binary);
        string stats;
        if (!f) {
            stats = "{\"error\":\"file not found\"}";
        } else {
            long words = 0, chars = 0; bool in_word = false; char ch;
            while (f.get(ch)) {
                chars++;
                if (isspace((unsigned char)ch)) in_word = false;
                else if (!in_word) { words++; in_word = true; }
            }
            double ms = chrono::duration<double, milli>(chrono::high_resolution_clock::now() - t0).count();
            ostringstream os;
            os << "{\"words\":" << words << ",\"chars\":" << chars << ",\"elapsed_ms\":" << ms << "}";
            stats = os.str();
        }
        redisReply* s = (redisReply*)redisCommand(c, "SET result:%s %s", task_id.c_str(), stats.c_str());
        freeReplyObject(s);
    }
}