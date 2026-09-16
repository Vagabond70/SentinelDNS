#pragma once
#include <cstddef>
#include <filesystem>
#include <string>
namespace sentineldns {
struct CacheConfig { bool enabled = true; std::size_t max_entries = 10000; };
struct PolicyConfig { std::string rules_file; };
struct TelemetryConfig { bool enabled = true; int retention_days = 7; };
struct AgentConfig { bool enabled = false; std::string api_base_url = "http://127.0.0.1:8080"; };
struct LoggingConfig { std::string level = "info"; };
struct CoreConfiguration {
  int schema_version = 1;
  std::string listen_address;
  unsigned short listen_port = 5353;
  std::string upstream_dns;
  unsigned short upstream_port = 53;
  CacheConfig cache;
  PolicyConfig policy;
  TelemetryConfig telemetry;
  AgentConfig agent;
  LoggingConfig logging;
};
class IConfigurationSource { public: virtual ~IConfigurationSource() = default; virtual CoreConfiguration load() const = 0; };
// Loads configuration from a YAML (.yaml/.yml) or TOML (.toml) file. Only a
// small subset is supported: scalar key-value pairs with one level of nesting
// in YAML, or [section] blocks in TOML. Unknown keys are ignored. Required
// fields are schema_version (must be 1), listen_address, listen_port, and
// upstream_dns.address; if any is missing or the file is malformed the load
// throws std::runtime_error. Filesystem errors propagate unchanged.
class FileConfigurationSource final : public IConfigurationSource {
 public:
  explicit FileConfigurationSource(std::filesystem::path path);
  CoreConfiguration load() const override;
 private:
  std::filesystem::path path_;
};
} // namespace sentineldns