#include "sentineldns/configuration.hpp"
#include <cctype>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
namespace sentineldns {

namespace {
std::string trim(std::string_view s) {
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
  return std::string(s);
}
std::string strip_comment(std::string_view s) {
  auto pos = s.find('#');
  return pos == std::string_view::npos ? std::string(s) : std::string(s.substr(0, pos));
}
std::string unquote(std::string_view s) {
  if (s.size() >= 2 && s.front() == '"' && s.back() == '"') return std::string(s.substr(1, s.size() - 2));
  return std::string(s);
}

std::unordered_map<std::string, std::string> parse_yaml(const std::filesystem::path& path) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("cannot open " + path.string());
  std::unordered_map<std::string, std::string> cfg;
  std::string parent;
  std::string line;
  while (std::getline(in, line)) {
    auto stripped = trim(strip_comment(trim(line)));
    if (stripped.empty()) continue;
    auto indent = line.find_first_not_of(' ');
    if (indent == std::string::npos) continue;
    auto colon = stripped.find(':');
    if (colon == std::string::npos) continue;
    auto key = trim(stripped.substr(0, colon));
    auto value = trim(stripped.substr(colon + 1));
    if (indent == 0) {
      if (value.empty()) { parent = key; continue; }
      parent.clear();
      cfg[key] = unquote(value);
    } else if (!parent.empty()) {
      cfg[parent + '.' + key] = unquote(value);
    }
  }
  return cfg;
}

std::unordered_map<std::string, std::string> parse_toml(const std::filesystem::path& path) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("cannot open " + path.string());
  std::unordered_map<std::string, std::string> cfg;
  std::string parent;
  std::string line;
  while (std::getline(in, line)) {
    auto stripped = trim(strip_comment(trim(line)));
    if (stripped.empty()) continue;
    if (stripped.front() == '[' && stripped.back() == ']') {
      parent = trim(stripped.substr(1, stripped.size() - 2));
      continue;
    }
    auto eq = stripped.find('=');
    if (eq == std::string::npos) continue;
    auto key = trim(stripped.substr(0, eq));
    auto value = unquote(trim(stripped.substr(eq + 1)));
    if (!parent.empty()) cfg[parent + '.' + key] = value;
    else cfg[key] = value;
  }
  return cfg;
}

unsigned short parse_port(const std::string& value, const std::string& field) {
  unsigned long v = std::stoul(value);
  if (v == 0 || v > 65535) throw std::runtime_error(field + " out of range");
  return static_cast<unsigned short>(v);
}
} // namespace

FileConfigurationSource::FileConfigurationSource(std::filesystem::path path) : path_(std::move(path)) {}

CoreConfiguration FileConfigurationSource::load() const {
  const auto ext = path_.extension().string();
  std::unordered_map<std::string, std::string> raw;
  if (ext == ".yaml" || ext == ".yml") raw = parse_yaml(path_);
  else if (ext == ".toml") raw = parse_toml(path_);
  else throw std::runtime_error("unsupported config format: " + ext);

  CoreConfiguration cfg;
  if (auto it = raw.find("schema_version"); it != raw.end()) cfg.schema_version = std::stoi(it->second);
  if (cfg.schema_version != 1) throw std::runtime_error("unsupported schema_version " + std::to_string(cfg.schema_version));
  if (auto it = raw.find("server.listen_address"); it != raw.end()) cfg.listen_address = it->second;
  if (auto it = raw.find("server.listen_port"); it != raw.end()) cfg.listen_port = parse_port(it->second, "listen_port");
  if (auto it = raw.find("upstream_dns.address"); it != raw.end()) cfg.upstream_dns = it->second;
  if (auto it = raw.find("upstream_dns.port"); it != raw.end()) cfg.upstream_port = parse_port(it->second, "upstream_port");
  if (auto it = raw.find("cache.enabled"); it != raw.end()) cfg.cache.enabled = (it->second == "true");
  if (auto it = raw.find("cache.max_entries"); it != raw.end()) cfg.cache.max_entries = static_cast<std::size_t>(std::stoull(it->second));
  if (auto it = raw.find("policy.rules_file"); it != raw.end()) cfg.policy.rules_file = it->second;
  if (auto it = raw.find("telemetry.enabled"); it != raw.end()) cfg.telemetry.enabled = (it->second == "true");
  if (auto it = raw.find("telemetry.retention_days"); it != raw.end()) cfg.telemetry.retention_days = std::stoi(it->second);
  if (auto it = raw.find("agent.enabled"); it != raw.end()) cfg.agent.enabled = (it->second == "true");
  if (auto it = raw.find("agent.api_base_url"); it != raw.end()) cfg.agent.api_base_url = it->second;
  if (auto it = raw.find("logging.level"); it != raw.end()) cfg.logging.level = it->second;

  if (cfg.listen_address.empty()) throw std::runtime_error("listen_address is required");
  if (cfg.upstream_dns.empty()) throw std::runtime_error("upstream_dns.address is required");
  return cfg;
}
} // namespace sentineldns