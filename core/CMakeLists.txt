add_library(sentineldns_core
  src/cache.cpp
  src/configuration.cpp
  src/dns_server.cpp
  src/dns_wire.cpp
  src/ipc_server.cpp
  src/policy_engine.cpp
  src/resolver.cpp
  src/threat_engine.cpp
  src/telemetry.cpp
  src/udp_listener.cpp)
target_include_directories(sentineldns_core PUBLIC include)
target_compile_features(sentineldns_core PUBLIC cxx_std_20)
target_compile_options(sentineldns_core PRIVATE -Wall -Wextra -Wpedantic)

if(WIN32)
  target_link_libraries(sentineldns_core PUBLIC ws2_32)
endif()

add_executable(sentineldns-core src/main.cpp)
target_link_libraries(sentineldns-core PRIVATE sentineldns_core)

if(SENTINELDNS_BUILD_TESTS)
  enable_testing()
  add_executable(core_scaffold_tests tests/scaffold_test.cpp)
  target_link_libraries(core_scaffold_tests PRIVATE sentineldns_core)
  add_test(NAME core_scaffold_tests COMMAND core_scaffold_tests)
  add_executable(core_cache_tests tests/cache_test.cpp)
  target_link_libraries(core_cache_tests PRIVATE sentineldns_core)
  add_test(NAME core_cache_tests COMMAND core_cache_tests)
  add_executable(core_policy_tests tests/policy_test.cpp)
  target_link_libraries(core_policy_tests PRIVATE sentineldns_core)
  add_test(NAME core_policy_tests COMMAND core_policy_tests)
  add_executable(core_configuration_tests tests/configuration_test.cpp)
  target_link_libraries(core_configuration_tests PRIVATE sentineldns_core)
  add_test(NAME core_configuration_tests COMMAND core_configuration_tests)
  add_executable(core_dns_wire_tests tests/dns_wire_test.cpp)
  target_link_libraries(core_dns_wire_tests PRIVATE sentineldns_core)
  add_test(NAME core_dns_wire_tests COMMAND core_dns_wire_tests)
  add_executable(core_udp_listener_tests tests/udp_listener_test.cpp)
  target_link_libraries(core_udp_listener_tests PRIVATE sentineldns_core)
  add_test(NAME core_udp_listener_tests COMMAND core_udp_listener_tests)
  add_executable(core_ipc_server_tests tests/ipc_server_test.cpp)
  target_link_libraries(core_ipc_server_tests PRIVATE sentineldns_core)
  add_test(NAME core_ipc_server_tests COMMAND core_ipc_server_tests)
  add_executable(core_resolver_tests tests/resolver_test.cpp)
  target_link_libraries(core_resolver_tests PRIVATE sentineldns_core)
  add_test(NAME core_resolver_tests COMMAND core_resolver_tests)
  add_executable(core_telemetry_tests tests/telemetry_test.cpp)
  target_link_libraries(core_telemetry_tests PRIVATE sentineldns_core)
  add_test(NAME core_telemetry_tests COMMAND core_telemetry_tests)
  add_executable(core_threat_tests tests/threat_test.cpp)
  target_link_libraries(core_threat_tests PRIVATE sentineldns_core)
  add_test(NAME core_threat_tests COMMAND core_threat_tests)
endif()
