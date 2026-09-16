#include "sentineldns/configuration.hpp"
#include <cassert>
#include <fstream>
#include <string>
#include <system_error>

namespace {
using namespace sentineldns;

std::filesystem::path test_dir() {
  static const auto dir = std::filesystem::temp_directory_path() / "sentineldns_config_test";
  std::filesystem::create_directories(dir);
  return dir;
}

std::filesystem::path write(const std::string& name, const std::string& content) {
  auto path = test_dir() / name;
  std::ofstream out(path);
  out << content;
  return path;
}

void valid_yaml_loads_all_fields() {
  const std::string content = R"(
schema_version: 1
server:
  listen_address: 192.168.1.1
  listen_port: 53
upstream_dns:
  address: 8.8.8.8
  port: 5353
cache:
  enabled: false
  max_entries: 500
policy:
  rules_file: rules.yaml
telemetry:
  enabled: false
  retention_days: 3
agent:
  enabled: true
  api_base_url: http://localhost:9090
logging:
  level: debug
)";
  FileConfigurationSource src(write("all_fields.yaml", content));
  const auto cfg = src.load();
  assert(cfg.schema_version == 1);
  assert(cfg.listen_address == "192.168.1.1");
  assert(cfg.listen_port == 53);
  assert(cfg.upstream_dns == "8.8.8.8");
  assert(cfg.upstream_port == 5353);
  assert(cfg.cache.enabled == false);
  assert(cfg.cache.max_entries == 500);
  assert(cfg.policy.rules_file == "rules.yaml");
  assert(cfg.telemetry.enabled == false);
  assert(cfg.telemetry.retention_days == 3);
  assert(cfg.agent.enabled == true);
  assert(cfg.agent.api_base_url == "http://localhost:9090");
  assert(cfg.logging.level == "debug");
}

void valid_yaml_defaults() {
  const std::string content = R"(
schema_version: 1
server:
  listen_address: 127.0.0.1
  listen_port: 5353
upstream_dns:
  address: 1.1.1.1
)";
  FileConfigurationSource src(write("defaults.yaml", content));
  const auto cfg = src.load();
  assert(cfg.schema_version == 1);
  assert(cfg.listen_address == "127.0.0.1");
  assert(cfg.listen_port == 5353);
  assert(cfg.upstream_dns == "1.1.1.1");
  assert(cfg.upstream_port == 53);
  assert(cfg.cache.enabled == true);
  assert(cfg.cache.max_entries == 10000);
  assert(cfg.policy.rules_file.empty());
  assert(cfg.telemetry.enabled == true);
  assert(cfg.telemetry.retention_days == 7);
  assert(cfg.agent.enabled == false);
  assert(cfg.agent.api_base_url == "http://127.0.0.1:8080");
  assert(cfg.logging.level == "info");
}

void valid_toml_loads_all_fields() {
  const std::string content = R"(
schema_version = 1
[server]
listen_address = "10.0.0.1"
listen_port = 5353
[upstream_dns]
address = "9.9.9.9"
port = 53
[cache]
enabled = false
max_entries = 256
[policy]
rules_file = "policies.toml"
[telemetry]
enabled = false
retention_days = 2
[agent]
enabled = true
api_base_url = "http://localhost:8080"
[logging]
level = "warn"
)";
  FileConfigurationSource src(write("all.toml", content));
  const auto cfg = src.load();
  assert(cfg.listen_address == "10.0.0.1");
  assert(cfg.upstream_dns == "9.9.9.9");
  assert(cfg.upstream_port == 53);
  assert(cfg.cache.max_entries == 256);
  assert(cfg.policy.rules_file == "policies.toml");
  assert(cfg.logging.level == "warn");
}

void valid_toml_defaults() {
  const std::string content = R"(
schema_version = 1
[server]
listen_address = "127.0.0.1"
listen_port = 5353
[upstream_dns]
address = "1.1.1.1"
)";
  FileConfigurationSource src(write("defaults.toml", content));
  const auto cfg = src.load();
  assert(cfg.upstream_port == 53);
  assert(cfg.cache.enabled == true);
}

void missing_listen_address_throws() {
  const std::string content = R"(
schema_version: 1
server:
  listen_port: 5353
upstream_dns:
  address: 1.1.1.1
)";
  FileConfigurationSource src(write("no_listen.yaml", content));
  bool threw = false;
  try { src.load(); } catch (const std::runtime_error& e) { threw = (std::string(e.what()).find("listen_address") != std::string::npos); }
  assert(threw);
}

void missing_upstream_dns_throws() {
  const std::string content = R"(
schema_version: 1
server:
  listen_address: 127.0.0.1
  listen_port: 5353
)";
  FileConfigurationSource src(write("no_upstream.yaml", content));
  bool threw = false;
  try { src.load(); } catch (const std::runtime_error& e) { threw = (std::string(e.what()).find("upstream_dns") != std::string::npos); }
  assert(threw);
}

void unsupported_schema_version_throws() {
  const std::string content = R"(
schema_version: 2
server:
  listen_address: 127.0.0.1
  listen_port: 5353
upstream_dns:
  address: 1.1.1.1
)";
  FileConfigurationSource src(write("v2.yaml", content));
  bool threw = false;
  try { src.load(); } catch (const std::runtime_error& e) { threw = (std::string(e.what()).find("schema_version") != std::string::npos); }
  assert(threw);
}

void malformed_yaml_missing_required() {
  const std::string content = R"(
schema_version: 1
# server block missing
some_garbage line without colon
upstream_dns:
  address: 1.1.1.1
)";
  FileConfigurationSource src(write("malformed.yaml", content));
  bool threw = false;
  try { src.load(); } catch (const std::runtime_error& e) { threw = (std::string(e.what()).find("listen_address") != std::string::npos); }
  assert(threw);
}

void nonexistent_file_throws() {
  FileConfigurationSource src(test_dir() / "does_not_exist.yaml");
  bool threw = false;
  try { src.load(); } catch (...) { threw = true; }
  assert(threw);
}

void unsupported_extension_throws() {
  auto path = write("config.txt", "schema_version: 1\n");
  FileConfigurationSource src(path);
  bool threw = false;
  try { src.load(); } catch (const std::runtime_error& e) { threw = (std::string(e.what()).find("unsupported") != std::string::npos); }
  assert(threw);
}

void invalid_port_throws() {
  const std::string content = R"(
schema_version: 1
server:
  listen_address: 127.0.0.1
  listen_port: not_a_number
upstream_dns:
  address: 1.1.1.1
)";
  FileConfigurationSource src(write("bad_port.yaml", content));
  bool threw = false;
  try { src.load(); } catch (...) { threw = true; }
  assert(threw);
}

void comments_are_ignored() {
  const std::string content = R"(
# top comment
schema_version: 1 # version comment
server:
  # server comment
  listen_address: 10.0.0.1
  listen_port: 53
upstream_dns:
  address: 1.2.3.4
)";
  FileConfigurationSource src(write("comments.yaml", content));
  const auto cfg = src.load();
  assert(cfg.listen_address == "10.0.0.1");
  assert(cfg.upstream_dns == "1.2.3.4");
}
}

int main() {
  valid_yaml_loads_all_fields();
  valid_yaml_defaults();
  valid_toml_loads_all_fields();
  valid_toml_defaults();
  missing_listen_address_throws();
  missing_upstream_dns_throws();
  unsupported_schema_version_throws();
  malformed_yaml_missing_required();
  nonexistent_file_throws();
  unsupported_extension_throws();
  invalid_port_throws();
  comments_are_ignored();
}