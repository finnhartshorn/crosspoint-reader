#include "DayClient.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>
#include <PersistableStore.h>

#include <algorithm>

#include "network/HttpDownloader.h"

namespace day {
namespace {

constexpr const char* CONFIG_PATH = "/.crosspoint/day.json";
constexpr const char* CACHE_PATH = "/.crosspoint/day-cache.json";
// A day is a few KB of JSON: dozens of todos plus a handful of events. The cap
// stops a wrong server from filling the heap.
constexpr size_t MAX_REPLY_BYTES = 32 * 1024;

// A day from the API's JSON, or from the cache, which has the same shape.
Day readDay(JsonVariantConst doc) {
  Day day;
  day.date = doc["date"] | "";
  for (JsonObjectConst t : doc["todos"].as<JsonArrayConst>()) {
    Todo todo;
    todo.key = t["key"] | "";
    todo.title = t["title"] | "";
    todo.project = t["project"] | "";
    todo.due = t["due"] | "";
    todo.work = t["work"] | false;
    todo.picked = t["picked"] | false;
    if (!todo.key.empty()) day.todos.push_back(std::move(todo));
  }
  for (JsonObjectConst e : doc["events"].as<JsonArrayConst>()) {
    Span span;
    span.start = e["start"] | 0;
    span.end = e["end"] | 0;
    span.title = e["title"] | "";
    span.allDay = e["all_day"] | false;
    day.events.push_back(std::move(span));
  }
  for (JsonObjectConst b : doc["blocks"].as<JsonArrayConst>()) {
    Block block;
    block.start = b["start"] | 0;
    block.end = b["end"] | 0;
    block.title = b["title"] | "";
    block.key = b["key"] | "";
    day.blocks.push_back(std::move(block));
  }
  return day;
}

}  // namespace

bool Client::configExists() { return Storage.exists(CONFIG_PATH); }

bool Client::loadConfig() {
  JsonDocument doc;
  if (!PersistableStoreBase::readDocFromFile(CONFIG_PATH, doc)) return false;
  url_ = doc["url"] | "";
  token_ = doc["token"] | "";
  while (!url_.empty() && url_.back() == '/') url_.pop_back();
  return !url_.empty();
}

Status Client::finish(const bool ok, const int status, const std::string& body) {
  lastError_.clear();
  if (ok) return Status::Ok;
  if (status == 0) return Status::Network;
  if (status == 401) return Status::Unauthorized;
  // The server explains a refusal in plain text; show it as is.
  lastError_ = body.substr(0, 120);
  while (!lastError_.empty() && (lastError_.back() == '\n' || lastError_.back() == '\r')) lastError_.pop_back();
  return Status::Rejected;
}

Status Client::fetch(Day& out) {
  if (url_.empty()) return Status::NotConfigured;
  std::string body;
  bool tooBig = false;
  HttpDownloader::FetchOptions options;
  options.bearer = token_;
  int status = 0;
  options.statusOut = &status;
  const bool ok = HttpDownloader::fetchUrl(
      url_ + "/api/day",
      [&](const uint8_t* data, const size_t len) {
        if (body.size() + len > MAX_REPLY_BYTES) {
          tooBig = true;
          return false;
        }
        body.append(reinterpret_cast<const char*>(data), len);
        return true;
      },
      options);
  if (!ok || tooBig) return tooBig ? Status::BadReply : finish(false, status, body);

  // Keep only what the screens use; the filter keeps the parsed tree small.
  JsonDocument filter;
  filter["date"] = true;
  JsonObject todo = filter["todos"][0].to<JsonObject>();
  for (const char* k : {"key", "title", "project", "work", "due", "picked"}) todo[k] = true;
  JsonObject span = filter["events"][0].to<JsonObject>();
  for (const char* k : {"start", "end", "title", "all_day"}) span[k] = true;
  JsonObject block = filter["blocks"][0].to<JsonObject>();
  for (const char* k : {"start", "end", "title", "key"}) block[k] = true;

  JsonDocument doc;
  if (deserializeJson(doc, body, DeserializationOption::Filter(filter))) return Status::BadReply;
  out = readDay(doc);
  return Status::Ok;
}

bool Client::loadCache(Day& out) {
  JsonDocument doc;
  if (!PersistableStoreBase::readDocFromFile(CACHE_PATH, doc)) return false;
  out = readDay(doc);
  return !out.date.empty();
}

void Client::saveCache(const Day& day) {
  JsonDocument doc;
  doc["date"] = day.date;
  JsonArray todos = doc["todos"].to<JsonArray>();
  for (const auto& t : day.todos) {
    JsonObject o = todos.add<JsonObject>();
    o["key"] = t.key;
    o["title"] = t.title;
    o["project"] = t.project;
    o["due"] = t.due;
    o["work"] = t.work;
    o["picked"] = t.picked;
  }
  JsonArray events = doc["events"].to<JsonArray>();
  for (const auto& e : day.events) {
    JsonObject o = events.add<JsonObject>();
    o["start"] = e.start;
    o["end"] = e.end;
    o["title"] = e.title;
    o["all_day"] = e.allDay;
  }
  JsonArray blocks = doc["blocks"].to<JsonArray>();
  for (const auto& b : day.blocks) {
    JsonObject o = blocks.add<JsonObject>();
    o["start"] = b.start;
    o["end"] = b.end;
    o["title"] = b.title;
    o["key"] = b.key;
  }
  // A failed write only costs the offline fallback; the day itself is fine.
  PersistableStoreBase::writeDocToFile(CACHE_PATH, doc);
}

Status Client::putPicks(const std::vector<std::string>& keys) {
  if (url_.empty()) return Status::NotConfigured;
  JsonDocument doc;
  JsonArray picked = doc["picked"].to<JsonArray>();
  for (const auto& key : keys) picked.add(key);
  std::string body;
  serializeJson(doc, body);
  std::string reply;
  int status = 0;
  const bool ok = HttpDownloader::sendJson("PUT", url_ + "/api/picks", body, token_, reply, &status);
  return finish(ok, status, reply);
}

Status Client::putBlocks(const std::vector<Block>& blocks) {
  if (url_.empty()) return Status::NotConfigured;
  JsonDocument doc;
  JsonArray list = doc["blocks"].to<JsonArray>();
  for (const auto& block : blocks) {
    JsonObject b = list.add<JsonObject>();
    b["start"] = block.start;
    b["end"] = block.end;
    b["title"] = block.title;
    if (!block.key.empty()) b["key"] = block.key;
  }
  std::string body;
  serializeJson(doc, body);
  std::string reply;
  int status = 0;
  const bool ok = HttpDownloader::sendJson("PUT", url_ + "/api/blocks", body, token_, reply, &status);
  return finish(ok, status, reply);
}

}  // namespace day
