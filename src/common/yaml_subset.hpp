#pragma once

// Minimal YAML subset used by the simulator's configuration files: nested
// maps of "key: scalar" lines, '#' comments, two-space style indentation, no
// lists and no flow syntax. Shared by Config::overlay_yaml and the embedded
// bridge's fault-scenario files.

#include <cctype>
#include <initializer_list>
#include <istream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace ucie::yaml {

struct Node {
  bool is_map = true;
  std::string scalar;
  std::map<std::string, Node> map;
};

inline int indent_of(const std::string& line) {
  int n = 0;
  while (n < static_cast<int>(line.size()) && line[n] == ' ') ++n;
  return n;
}

inline std::string trim(std::string s) {
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
  if (s.size() >= 2 && s.front() == '"' && s.back() == '"') s = s.substr(1, s.size() - 2);
  return s;
}

inline Node parse_yaml_subset(std::istream& in) {
  struct Frame {
    int indent;
    Node* node;
  };
  Node root;
  std::vector<Frame> stack{{ -1, &root }};
  std::string line;
  while (std::getline(in, line)) {
    auto hash = line.find('#');
    if (hash != std::string::npos) line = line.substr(0, hash);
    if (trim(line).empty()) continue;
    const int ind = indent_of(line);
    auto body = trim(line);
    auto colon = body.find(':');
    if (colon == std::string::npos) {
      throw std::runtime_error("config line is not a key: " + body);
    }
    auto key = trim(body.substr(0, colon));
    auto rest = trim(body.substr(colon + 1));
    while (stack.size() > 1 && ind <= stack.back().indent) stack.pop_back();
    Node child;
    child.is_map = rest.empty();
    child.scalar = rest;
    auto& slot = stack.back().node->map[key];
    slot = std::move(child);
    if (rest.empty()) stack.push_back(Frame{ind, &slot});
  }
  return root;
}

inline const Node* descend(const Node& root, std::initializer_list<const char*> path) {
  const Node* n = &root;
  for (const char* key : path) {
    auto it = n->map.find(key);
    if (it == n->map.end()) return nullptr;
    n = &it->second;
  }
  return n;
}

inline int as_int(const Node& n, int fallback) {
  if (n.is_map || n.scalar.empty()) return fallback;
  return std::stoi(n.scalar);
}

inline double as_double(const Node& n, double fallback) {
  if (n.is_map || n.scalar.empty()) return fallback;
  return std::stod(n.scalar);
}

inline bool as_bool(const Node& n, bool fallback) {
  if (n.is_map || n.scalar.empty()) return fallback;
  if (n.scalar == "true" || n.scalar == "yes") return true;
  if (n.scalar == "false" || n.scalar == "no") return false;
  return fallback;
}

}  // namespace ucie::yaml
