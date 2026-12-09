#pragma once
#include <string>
#include <vector>

#include "DayData.h"

namespace day {

enum class Status { Ok, NotConfigured, Network, Unauthorized, Rejected, BadReply };

// Talks to the day API over plain http on the LAN. The server holds the Linear
// and Google credentials; the device only needs its URL (and optional token),
// read from /.crosspoint/day.json: {"url": "http://host:8080", "token": "..."}.
class Client {
 public:
  // Reads the config file. False when it is missing or has no url.
  bool loadConfig();
  static bool configExists();

  Status fetch(Day& out);
  // The last day fetched or saved, kept on the SD card so the summary can still
  // be shown when the server can't be reached.
  bool loadCache(Day& out);
  void saveCache(const Day& day);
  // Labels exactly these todos (work and other) as today's picks.
  Status putPicks(const std::vector<std::string>& keys);
  // Makes today's blocks exactly these.
  Status putBlocks(const std::vector<Block>& blocks);

  // The server's reason for the last refusal, if it gave one.
  const std::string& lastError() const { return lastError_; }

 private:
  Status finish(bool ok, int status, const std::string& body);

  std::string url_;
  std::string token_;
  std::string lastError_;
};

}  // namespace day
