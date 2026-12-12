#include "httplib.h"
#include <hiredis/hiredis.h>
#include <random>
#include <string>

using namespace std;

static redisContext* conn() { return redisConnect("redis", 6379); }

static string gen_id() {
    static mt19937 rng(random_device{}());
    string s;
    for (int i = 0; i < 8; i++) s += "0123456789abcdef"[rng() % 16];
    return s;
}

int main() {
    httplib::Server svr;

    svr.Post("/analyze", [](const httplib::Request& req, httplib::Response& res) {
        string filename;
        size_t p = req.body.find("\"file\"");
        if (p != string::npos) {
            p = req.body.find('"', req.body.find(':', p));
            size_t e = req.body.find('"', p + 1);
            if (e != string::npos) filename = req.body.substr(p + 1, e - p - 1);
        }
        if (filename.empty()) { res.status = 400; return; }

        string task_id = gen_id();
        string payload = task_id + "|" + filename;

        redisContext* c = conn();
        redisReply* r = (redisReply*)redisCommand(c, "LPUSH text_tasks %s", payload.c_str());
        freeReplyObject(r); redisFree(c);

        res.set_content("{\"task_id\":\"" + task_id + "\",\"status\":\"pending\"}", "application/json");
    });

    svr.Get(R"(/result/([0-9a-f]+))", [](const httplib::Request& req, httplib::Response& res) {
        string task_id = req.matches[1];
        redisContext* c = conn();
        redisReply* r = (redisReply*)redisCommand(c, "GET result:%s", task_id.c_str());
        if (r && r->type == REDIS_REPLY_STRING)
            res.set_content("{\"task_id\":\"" + task_id + "\",\"status\":\"done\",\"stats\":" + string(r->str) + "}", "application/json");
        else
            res.set_content("{\"task_id\":\"" + task_id + "\",\"status\":\"pending\"}", "application/json");
        freeReplyObject(r); redisFree(c);
    });

    svr.listen("0.0.0.0", 8000);
}