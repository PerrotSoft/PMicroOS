// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
#include "shell.h"
#include <stdlib.h>

namespace mof {

static std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
static std::string word(std::string& s) {
  s = trim(s);
  size_t p = s.find(' ');
  std::string w = s.substr(0, p);
  s = p == std::string::npos ? "" : trim(s.substr(p));
  return w;
}

static void command(System& os, std::string line, std::vector<std::string>& log, int depth) {
  Hal& h = os.hal;
  std::string cmd = word(line), data;
  if (cmd == "help") {
    log.push_back("ls cat echo touch rm cp mv");
    log.push_back("sh run beep led free");
    log.push_back("clear reboot");
  } else if (cmd == "ls") {
    for (const std::string& n : h.list())
      if (n.find('~') == std::string::npos) log.push_back(n);
  } else if (cmd == "led") {
    if (!os.led) log.push_back("add LED in Components");
    else os.setLed(word(line) == "on");
  } else if (cmd == "free") {
    char b[24];
    snprintf(b, sizeof b, "RAM %d/%d KB", os.ramUsed(), System::RAM_KB);
    log.push_back(b);
  } else if (cmd == "echo") {
    size_t p = line.find('>');
    if (p == std::string::npos) { log.push_back(line); return; }
    bool append = p + 1 < line.size() && line[p + 1] == '>';
    std::string file = trim(line.substr(p + (append ? 2 : 1)));
    if (append) h.read(file, data);
    data += trim(line.substr(0, p)) + "\n";
    if (file.empty() || !h.write(file, data)) log.push_back("write error");
  } else if (cmd == "touch") {
    std::string f = word(line);
    if (!f.empty() && !h.read(f, data) && !h.write(f, "")) log.push_back("write error");
  } else if (cmd == "cat" || cmd == "rm" || cmd == "sh" || cmd == "cp" || cmd == "mv") {
    std::string f = word(line);
    if (!h.read(f, data)) { log.push_back("no file: " + f); return; }
    if (cmd == "cat") {
      size_t a = 0;
      while (a < data.size() && log.size() < 200) {
        size_t b = data.find('\n', a);
        if (b == std::string::npos) b = data.size();
        log.push_back(data.substr(a, b - a));
        a = b + 1;
      }
    } else if (cmd == "rm") {
      h.remove(f);
    } else if (cmd == "sh") {
      if (depth >= 3) log.push_back("too deep");
      else shellExec(os, data, log, depth + 1);
    } else {
      std::string to = word(line);
      if (to.empty() || to == f) log.push_back("bad target");
      else if (!h.write(to, data)) log.push_back("write error");
      else if (cmd == "mv") h.remove(f);
    }
  } else if (cmd == "run") {
    std::string what = word(line);
    if (!os.run(what) && !os.openPackage(what)) log.push_back("no such app");
  } else if (cmd == "beep") {
    int hz = atoi(word(line).c_str()), ms = atoi(word(line).c_str());
    if (os.audio()) os.audio()->beep(hz >= 50 && hz <= 10000 ? hz : 880, ms > 0 && ms <= 2000 ? ms : 100);
  } else if (cmd == "clear") {
    log.clear();
  } else if (cmd == "reboot") {
    os.reboot(false);
  } else {
    log.push_back("unknown: " + cmd);
  }
}

void shellExec(System& os, const std::string& script, std::vector<std::string>& log, int depth) {
  size_t a = 0;
  while (a < script.size()) {
    size_t b = script.find_first_of(";\n", a);
    if (b == std::string::npos) b = script.size();
    std::string line = trim(script.substr(a, b - a));
    if (!line.empty() && line[0] != '#') command(os, line, log, depth);
    a = b + 1;
  }
  if (log.size() > 60) log.erase(log.begin(), log.end() - 60);
}

}  // namespace mof
