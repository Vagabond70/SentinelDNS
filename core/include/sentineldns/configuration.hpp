#pragma once
#include <string>
namespace sentineldns {
struct CoreConfiguration { int schema_version = 1; std::string listen_address = "127.0.0.1"; unsigned short listen_port = 5353; std::string upstream_dns; };
class IConfigurationSource { public: virtual ~IConfigurationSource() = default; virtual CoreConfiguration load() const = 0; };
} // namespace sentineldns
